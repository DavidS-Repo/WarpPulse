#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <vulkan/vulkan.h>
#include <vulkan/vk_layer.h>

#define WARPPULSE_SDK_DYNAMIC
#include "../../warppulse/include/warppulse_sdk.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

#if defined(_WIN32)
#define WP_LAYER_EXPORT extern "C" __declspec(dllexport)
#else
#define WP_LAYER_EXPORT extern "C"
#endif

namespace {

std::mutex g_mutex;
FILE* g_logFile = nullptr;
bool g_logInit = false;
bool g_vacGuardChecked = false;
bool g_blockedByVacGuard = false;
std::string g_layerDir;

WarpPulseSdkApi g_sdk{};
bool g_sdkTried = false;
bool g_sdkLoaded = false;

std::atomic<bool> g_enabled{true};
bool g_envEnabledInit = false;
float g_sens = 1.0f;
bool g_f9WasDown = false;

std::atomic<int64_t> g_rawDx{0};
std::atomic<int64_t> g_rawDy{0};
std::atomic<uint64_t> g_rawEvents{0};
std::atomic<bool> g_rawStarted{false};
HANDLE g_rawThread = nullptr;
DWORD g_rawThreadId = 0;
std::atomic<HWND> g_rawHwnd{nullptr};

std::string GetLayerDir() {
    if (!g_layerDir.empty()) return g_layerDir;
    HMODULE hm = nullptr;
    if (GetModuleHandleExA(
            GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
            reinterpret_cast<LPCSTR>(&GetLayerDir), &hm) && hm) {
        char path[MAX_PATH] = {};
        if (GetModuleFileNameA(hm, path, MAX_PATH) > 0) {
            char* slash = std::strrchr(path, '\\');
            if (!slash) slash = std::strrchr(path, '/');
            if (slash) {
                *(slash + 1) = '\0';
                g_layerDir = path;
            }
        }
    }
    return g_layerDir;
}

void LogLine(const char* fmt, ...) {
    if (!g_logInit) {
        g_logInit = true;
        char envBuf[MAX_PATH] = {};
        std::string logPath;
        if (GetEnvironmentVariableA("WARPPULSE_CS2_LOG", envBuf, MAX_PATH) > 0 && envBuf[0]) {
            logPath = envBuf;
        } else {
            logPath = GetLayerDir() + "warppulse_cs2.log";
        }
        g_logFile = std::fopen(logPath.c_str(), "a");
    }
    if (!g_logFile) return;
    SYSTEMTIME st{};
    GetLocalTime(&st);
    std::fprintf(g_logFile, "[%02u:%02u:%02u.%03u] ",
                 st.wHour, st.wMinute, st.wSecond, st.wMilliseconds);
    va_list args;
    va_start(args, fmt);
    std::vfprintf(g_logFile, fmt, args);
    va_end(args);
    std::fprintf(g_logFile, "\n");
    std::fflush(g_logFile);
}

bool CheckVacGuardLocked() {
    if (g_vacGuardChecked) return !g_blockedByVacGuard;
    g_vacGuardChecked = true;
    char exePath[MAX_PATH] = {};
    if (GetModuleFileNameA(nullptr, exePath, MAX_PATH) > 0) {
        const char* base = std::strrchr(exePath, '\\');
        if (!base) base = std::strrchr(exePath, '/');
        base = base ? (base + 1) : exePath;
        if (_stricmp(base, "cs2.exe") == 0) {
            const wchar_t* cmd = GetCommandLineW();
            if (!cmd || std::wcsstr(cmd, L"-insecure") == nullptr) {
                g_blockedByVacGuard = true;
                LogLine("VAC guard: cs2.exe without -insecure; layer disabled (pass-through).");
                return false;
            }
            LogLine("VAC guard: cs2.exe running with -insecure; layer active.");
        } else {
            LogLine("Layer attached to process: %s", base);
        }
    }
    return true;
}

void InitEnvSettings() {
    if (g_envEnabledInit) return;
    g_envEnabledInit = true;
    char buf[64] = {};
    if (GetEnvironmentVariableA("WARPPULSE_CS2_ENABLED", buf, sizeof(buf)) > 0) {
        if (buf[0] == '0') g_enabled.store(false);
    }
    if (GetEnvironmentVariableA("WARPPULSE_CS2_SENS", buf, sizeof(buf)) > 0) {
        const float v = static_cast<float>(std::atof(buf));
        if (v > 0.0f && v < 100.0f) g_sens = v;
    }
    LogLine("Settings: enabled=%d sens=%.4f", g_enabled.load() ? 1 : 0, g_sens);
}

bool EnsureSdkLoadedLocked() {
    if (g_sdkTried) return g_sdkLoaded;
    g_sdkTried = true;
    const std::string dllPath = GetLayerDir() + "warppulse.dll";
    if (!WarpPulse_LoadSdk(dllPath.c_str(), &g_sdk)) {
        LogLine("ERROR: Failed to load %s", dllPath.c_str());
        return false;
    }
    g_sdkLoaded = true;
    LogLine("Loaded WarpPulse SDK from %s", dllPath.c_str());
    return true;
}

LRESULT CALLBACK RawWndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_CLOSE) {
        DestroyWindow(hwnd);
        PostQuitMessage(0);
        return 0;
    }
    if (msg == WM_INPUT) {
        UINT size = 0;
        if (GetRawInputData(reinterpret_cast<HRAWINPUT>(lp), RID_INPUT,
                            nullptr, &size, sizeof(RAWINPUTHEADER)) == 0 && size > 0 && size <= 128) {
            BYTE buf[128];
            if (GetRawInputData(reinterpret_cast<HRAWINPUT>(lp), RID_INPUT,
                                buf, &size, sizeof(RAWINPUTHEADER)) == size) {
                const auto* raw = reinterpret_cast<const RAWINPUT*>(buf);
                if (raw->header.dwType == RIM_TYPEMOUSE &&
                    (raw->data.mouse.usFlags & MOUSE_MOVE_ABSOLUTE) == 0) {
                    g_rawDx.fetch_add(raw->data.mouse.lLastX, std::memory_order_relaxed);
                    g_rawDy.fetch_add(raw->data.mouse.lLastY, std::memory_order_relaxed);
                    g_rawEvents.fetch_add(1, std::memory_order_relaxed);
                }
            }
        }
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

DWORD WINAPI RawInputThreadProc(LPVOID) {
    WNDCLASSW wc{};
    wc.lpfnWndProc = RawWndProc;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpszClassName = L"WarpPulseRawInputSink";
    RegisterClassW(&wc);
    HWND hwnd = CreateWindowExW(0, wc.lpszClassName, L"", 0, 0, 0, 0, 0,
                                HWND_MESSAGE, nullptr, wc.hInstance, nullptr);
    if (!hwnd) {
        LogLine("WARN: Failed to create raw input sink window.");
        return 0;
    }
    g_rawHwnd.store(hwnd);
    RAWINPUTDEVICE rid{};
    rid.usUsagePage = 0x01;
    rid.usUsage = 0x02;
    rid.dwFlags = RIDEV_INPUTSINK;
    rid.hwndTarget = hwnd;
    if (!RegisterRawInputDevices(&rid, 1, sizeof(rid))) {
        LogLine("WARN: RegisterRawInputDevices failed.");
        return 0;
    }
    LogLine("Raw mouse input sink started.");
    MSG msg{};
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    g_rawHwnd.store(nullptr);
    return 0;
}

void EnsureRawInputThread() {
    bool expected = false;
    if (g_rawStarted.compare_exchange_strong(expected, true)) {
        g_rawThread = CreateThread(nullptr, 0, RawInputThreadProc, nullptr, 0, &g_rawThreadId);
    }
}

void StopRawInputThread() {
    if (!g_rawStarted.load()) return;
    HWND hwnd = g_rawHwnd.load();
    if (hwnd) PostMessageW(hwnd, WM_CLOSE, 0, 0);
    if (g_rawThreadId) PostThreadMessageW(g_rawThreadId, WM_QUIT, 0, 0);
    if (g_rawThread) {
        WaitForSingleObject(g_rawThread, 2000);
        CloseHandle(g_rawThread);
        g_rawThread = nullptr;
    }
    g_rawThreadId = 0;
    g_rawHwnd.store(nullptr);
    g_rawStarted.store(false);
}

void* GetKey(void* obj) {
    return *reinterpret_cast<void**>(obj);
}

bool IsSrgbFormat(VkFormat fmt) {
    return fmt == VK_FORMAT_R8G8B8A8_SRGB ||
           fmt == VK_FORMAT_B8G8R8A8_SRGB ||
           fmt == VK_FORMAT_A8B8G8R8_SRGB_PACK32;
}

VkFormat StripSrgb(VkFormat fmt) {
    switch (fmt) {
        case VK_FORMAT_R8G8B8A8_SRGB:        return VK_FORMAT_R8G8B8A8_UNORM;
        case VK_FORMAT_B8G8R8A8_SRGB:        return VK_FORMAT_B8G8R8A8_UNORM;
        case VK_FORMAT_A8B8G8R8_SRGB_PACK32: return VK_FORMAT_A8B8G8R8_UNORM_PACK32;
        default:                             return fmt;
    }
}

struct InstanceData {
    VkInstance instance = VK_NULL_HANDLE;
    PFN_vkGetInstanceProcAddr gipa = nullptr;
    PFN_vkDestroyInstance DestroyInstance = nullptr;
    PFN_vkGetPhysicalDeviceFeatures2 GetPhysicalDeviceFeatures2 = nullptr;
    PFN_vkGetPhysicalDeviceProperties GetPhysicalDeviceProperties = nullptr;
    PFN_vkGetPhysicalDeviceSurfaceCapabilitiesKHR GetPhysicalDeviceSurfaceCapabilitiesKHR = nullptr;
    PFN_vkEnumerateDeviceExtensionProperties EnumerateDeviceExtensionProperties = nullptr;
};

struct SwapchainData {
    uint32_t width = 0;
    uint32_t height = 0;
    VkFormat format = VK_FORMAT_UNDEFINED;
    bool storageEnabled = false;
    std::vector<VkImage> images;
    std::vector<VkImageView> storageViews;
};

struct DeviceData {
    VkDevice device = VK_NULL_HANDLE;
    VkPhysicalDevice physDev = VK_NULL_HANDLE;
    VkPhysicalDevice loaderPhysDev = VK_NULL_HANDLE;
    VkPhysicalDeviceProperties physProps{};
    InstanceData* inst = nullptr;
    PFN_vkGetDeviceProcAddr gdpa = nullptr;
    PFN_vkDestroyDevice DestroyDevice = nullptr;
    PFN_vkGetDeviceQueue GetDeviceQueue = nullptr;
    PFN_vkGetDeviceQueue2 GetDeviceQueue2 = nullptr;
    PFN_vkCreateSwapchainKHR CreateSwapchainKHR = nullptr;
    PFN_vkDestroySwapchainKHR DestroySwapchainKHR = nullptr;
    PFN_vkGetSwapchainImagesKHR GetSwapchainImagesKHR = nullptr;
    PFN_vkQueuePresentKHR QueuePresentKHR = nullptr;
    PFN_vkCreateImageView CreateImageView = nullptr;
    PFN_vkDestroyImageView DestroyImageView = nullptr;
    PFN_vkDeviceWaitIdle DeviceWaitIdle = nullptr;

    uint32_t defaultQueueFamily = 0;
    bool hasMutableFormat = false;
    bool hasWpFeatures = false;
    bool wpInitFailed = false;
    WarpPulseHandle wpCtx = nullptr;
    VkQueue wpQueue = VK_NULL_HANDLE;
    uint32_t wpQueueFamily = 0;
    uint32_t frameSlot = 0;
    uint64_t frameCount = 0;
    uint64_t windowWarpedFrames = 0;
    uint64_t windowRawEvents = 0;
    float windowMaxYaw = 0.0f;
    float windowMaxPitch = 0.0f;
    std::unordered_map<VkSwapchainKHR, SwapchainData> swapchains;
};

std::unordered_map<void*, InstanceData> g_instances;
std::unordered_map<void*, DeviceData> g_devices;
std::unordered_map<VkQueue, uint32_t> g_queues;

void DestroySwapchainViews(DeviceData& dd, SwapchainData& sc) {
    if (dd.DestroyImageView) {
        for (VkImageView v : sc.storageViews) {
            if (v != VK_NULL_HANDLE) dd.DestroyImageView(dd.device, v, nullptr);
        }
    }
    sc.storageViews.clear();
}

VKAPI_ATTR VkResult VKAPI_CALL WP_CreateInstance(
    const VkInstanceCreateInfo* pCreateInfo,
    const VkAllocationCallbacks* pAllocator,
    VkInstance* pInstance) {
    VkLayerInstanceCreateInfo* chain = reinterpret_cast<VkLayerInstanceCreateInfo*>(
        const_cast<void*>(pCreateInfo->pNext));
    while (chain && !(chain->sType == VK_STRUCTURE_TYPE_LOADER_INSTANCE_CREATE_INFO &&
                      chain->function == VK_LAYER_LINK_INFO)) {
        chain = reinterpret_cast<VkLayerInstanceCreateInfo*>(const_cast<void*>(chain->pNext));
    }
    if (!chain || !chain->u.pLayerInfo) return VK_ERROR_INITIALIZATION_FAILED;
    PFN_vkGetInstanceProcAddr gipa = chain->u.pLayerInfo->pfnNextGetInstanceProcAddr;
    chain->u.pLayerInfo = chain->u.pLayerInfo->pNext;

    auto createInst = reinterpret_cast<PFN_vkCreateInstance>(gipa(nullptr, "vkCreateInstance"));
    if (!createInst) return VK_ERROR_INITIALIZATION_FAILED;
    VkResult res = createInst(pCreateInfo, pAllocator, pInstance);
    if (res != VK_SUCCESS) return res;

    std::lock_guard<std::mutex> lock(g_mutex);
    CheckVacGuardLocked();
    InitEnvSettings();

    InstanceData id{};
    id.instance = *pInstance;
    id.gipa = gipa;
    id.DestroyInstance = reinterpret_cast<PFN_vkDestroyInstance>(gipa(*pInstance, "vkDestroyInstance"));
    id.GetPhysicalDeviceFeatures2 = reinterpret_cast<PFN_vkGetPhysicalDeviceFeatures2>(gipa(*pInstance, "vkGetPhysicalDeviceFeatures2"));
    id.GetPhysicalDeviceProperties = reinterpret_cast<PFN_vkGetPhysicalDeviceProperties>(gipa(*pInstance, "vkGetPhysicalDeviceProperties"));
    id.GetPhysicalDeviceSurfaceCapabilitiesKHR = reinterpret_cast<PFN_vkGetPhysicalDeviceSurfaceCapabilitiesKHR>(gipa(*pInstance, "vkGetPhysicalDeviceSurfaceCapabilitiesKHR"));
    id.EnumerateDeviceExtensionProperties = reinterpret_cast<PFN_vkEnumerateDeviceExtensionProperties>(gipa(*pInstance, "vkEnumerateDeviceExtensionProperties"));
    g_instances[GetKey(*pInstance)] = id;
    return res;
}

VKAPI_ATTR void VKAPI_CALL WP_DestroyInstance(
    VkInstance instance, const VkAllocationCallbacks* pAllocator) {
    PFN_vkDestroyInstance fn = nullptr;
    bool allGone = false;
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        auto it = g_instances.find(GetKey(instance));
        if (it != g_instances.end()) {
            fn = it->second.DestroyInstance;
            g_instances.erase(it);
        }
        allGone = g_instances.empty();
    }
    if (fn) fn(instance, pAllocator);
    if (allGone) {
        StopRawInputThread();
        std::lock_guard<std::mutex> lock(g_mutex);
        if (g_sdkLoaded) {
            WarpPulse_UnloadSdk(&g_sdk);
            g_sdkLoaded = false;
            g_sdkTried = false;
        }
        if (g_logFile) {
            std::fclose(g_logFile);
            g_logFile = nullptr;
            g_logInit = false;
        }
    }
}

VKAPI_ATTR VkResult VKAPI_CALL WP_CreateDevice(
    VkPhysicalDevice physicalDevice,
    const VkDeviceCreateInfo* pCreateInfo,
    const VkAllocationCallbacks* pAllocator,
    VkDevice* pDevice) {
    VkLayerDeviceCreateInfo* chain = reinterpret_cast<VkLayerDeviceCreateInfo*>(
        const_cast<void*>(pCreateInfo->pNext));
    while (chain && !(chain->sType == VK_STRUCTURE_TYPE_LOADER_DEVICE_CREATE_INFO &&
                      chain->function == VK_LAYER_LINK_INFO)) {
        chain = reinterpret_cast<VkLayerDeviceCreateInfo*>(const_cast<void*>(chain->pNext));
    }
    if (!chain || !chain->u.pLayerInfo) return VK_ERROR_INITIALIZATION_FAILED;
    PFN_vkGetInstanceProcAddr gipa = chain->u.pLayerInfo->pfnNextGetInstanceProcAddr;
    PFN_vkGetDeviceProcAddr gdpa = chain->u.pLayerInfo->pfnNextGetDeviceProcAddr;
    chain->u.pLayerInfo = chain->u.pLayerInfo->pNext;

    InstanceData* instPtr = nullptr;
    bool active = false;
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        active = CheckVacGuardLocked();
        auto it = g_instances.find(GetKey(physicalDevice));
        if (it != g_instances.end()) instPtr = &it->second;
    }

    VkDeviceCreateInfo modCi = *pCreateInfo;
    VkPhysicalDeviceFeatures2 localFeat2{};
    VkPhysicalDeviceVulkan12Features localVk12{};
    bool hasWpFeats = false;
    bool hasMutableExt = false;
    std::vector<const char*> enabledExts;
    if (pCreateInfo->ppEnabledExtensionNames && pCreateInfo->enabledExtensionCount > 0) {
        enabledExts.assign(pCreateInfo->ppEnabledExtensionNames,
                           pCreateInfo->ppEnabledExtensionNames + pCreateInfo->enabledExtensionCount);
    }
    for (const char* ext : enabledExts) {
        if (std::strcmp(ext, VK_KHR_SWAPCHAIN_MUTABLE_FORMAT_EXTENSION_NAME) == 0) {
            hasMutableExt = true;
            break;
        }
    }
    if (active && !hasMutableExt && instPtr && instPtr->EnumerateDeviceExtensionProperties) {
        uint32_t extCount = 0;
        if (instPtr->EnumerateDeviceExtensionProperties(physicalDevice, nullptr, &extCount, nullptr) == VK_SUCCESS && extCount > 0) {
            std::vector<VkExtensionProperties> props(extCount);
            if (instPtr->EnumerateDeviceExtensionProperties(physicalDevice, nullptr, &extCount, props.data()) == VK_SUCCESS) {
                for (const auto& ep : props) {
                    if (std::strcmp(ep.extensionName, VK_KHR_SWAPCHAIN_MUTABLE_FORMAT_EXTENSION_NAME) == 0) {
                        enabledExts.push_back(VK_KHR_SWAPCHAIN_MUTABLE_FORMAT_EXTENSION_NAME);
                        modCi.enabledExtensionCount = static_cast<uint32_t>(enabledExts.size());
                        modCi.ppEnabledExtensionNames = enabledExts.data();
                        hasMutableExt = true;
                        break;
                    }
                }
            }
        }
    }

    auto* callerFeat2 = const_cast<VkPhysicalDeviceFeatures2*>(
        static_cast<const VkPhysicalDeviceFeatures2*>(nullptr));
    auto* callerVk12 = const_cast<VkPhysicalDeviceVulkan12Features*>(
        static_cast<const VkPhysicalDeviceVulkan12Features*>(nullptr));
    VkBool32 savedInt64 = VK_FALSE;
    VkBool32 savedWriteNoFmt = VK_FALSE;
    VkBool32 savedAtomics64 = VK_FALSE;

    if (active && instPtr && instPtr->GetPhysicalDeviceFeatures2) {
        VkPhysicalDeviceVulkan12Features sup12{};
        sup12.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES;
        VkPhysicalDeviceFeatures2 sup2{};
        sup2.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2;
        sup2.pNext = &sup12;
        instPtr->GetPhysicalDeviceFeatures2(physicalDevice, &sup2);

        if (sup2.features.shaderInt64 && sup12.shaderBufferInt64Atomics) {
            hasWpFeats = true;
            auto* p = const_cast<VkBaseOutStructure*>(
                reinterpret_cast<const VkBaseOutStructure*>(modCi.pNext));
            while (p) {
                if (p->sType == VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2) {
                    callerFeat2 = reinterpret_cast<VkPhysicalDeviceFeatures2*>(p);
                } else if (p->sType == VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES) {
                    callerVk12 = reinterpret_cast<VkPhysicalDeviceVulkan12Features*>(p);
                }
                p = p->pNext;
            }
            if (callerFeat2) {
                savedInt64 = callerFeat2->features.shaderInt64;
                savedWriteNoFmt = callerFeat2->features.shaderStorageImageWriteWithoutFormat;
                callerFeat2->features.shaderInt64 = VK_TRUE;
                if (sup2.features.shaderStorageImageWriteWithoutFormat) {
                    callerFeat2->features.shaderStorageImageWriteWithoutFormat = VK_TRUE;
                }
            }
            if (callerVk12) {
                savedAtomics64 = callerVk12->shaderBufferInt64Atomics;
                callerVk12->shaderBufferInt64Atomics = VK_TRUE;
            } else {
                localVk12.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES;
                localVk12.pNext = const_cast<void*>(modCi.pNext);
                localVk12.shaderBufferInt64Atomics = VK_TRUE;
                modCi.pNext = &localVk12;
            }
            if (!callerFeat2) {
                if (modCi.pEnabledFeatures) {
                    VkPhysicalDeviceFeatures f = *modCi.pEnabledFeatures;
                    f.shaderInt64 = VK_TRUE;
                    if (sup2.features.shaderStorageImageWriteWithoutFormat) {
                        f.shaderStorageImageWriteWithoutFormat = VK_TRUE;
                    }
                    localFeat2.features = f;
                    modCi.pEnabledFeatures = nullptr;
                } else {
                    localFeat2.features.shaderInt64 = VK_TRUE;
                    if (sup2.features.shaderStorageImageWriteWithoutFormat) {
                        localFeat2.features.shaderStorageImageWriteWithoutFormat = VK_TRUE;
                    }
                }
                localFeat2.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2;
                localFeat2.pNext = const_cast<void*>(modCi.pNext);
                modCi.pNext = &localFeat2;
            }
        }
    }

    auto createDev = reinterpret_cast<PFN_vkCreateDevice>(gipa(instPtr ? instPtr->instance : VK_NULL_HANDLE, "vkCreateDevice"));
    if (!createDev) return VK_ERROR_INITIALIZATION_FAILED;
    VkResult res = createDev(physicalDevice, &modCi, pAllocator, pDevice);

    if (callerFeat2) {
        callerFeat2->features.shaderInt64 = savedInt64;
        callerFeat2->features.shaderStorageImageWriteWithoutFormat = savedWriteNoFmt;
    }
    if (callerVk12) {
        callerVk12->shaderBufferInt64Atomics = savedAtomics64;
    }
    if (res != VK_SUCCESS) return res;

    std::lock_guard<std::mutex> lock(g_mutex);
    DeviceData dd{};
    dd.device = *pDevice;
    dd.physDev = physicalDevice;
    if (instPtr && instPtr->GetPhysicalDeviceProperties) {
        instPtr->GetPhysicalDeviceProperties(physicalDevice, &dd.physProps);
    }
    dd.inst = instPtr;
    dd.gdpa = gdpa;
    dd.DestroyDevice = reinterpret_cast<PFN_vkDestroyDevice>(gdpa(*pDevice, "vkDestroyDevice"));
    dd.GetDeviceQueue = reinterpret_cast<PFN_vkGetDeviceQueue>(gdpa(*pDevice, "vkGetDeviceQueue"));
    dd.GetDeviceQueue2 = reinterpret_cast<PFN_vkGetDeviceQueue2>(gdpa(*pDevice, "vkGetDeviceQueue2"));
    dd.CreateSwapchainKHR = reinterpret_cast<PFN_vkCreateSwapchainKHR>(gdpa(*pDevice, "vkCreateSwapchainKHR"));
    dd.DestroySwapchainKHR = reinterpret_cast<PFN_vkDestroySwapchainKHR>(gdpa(*pDevice, "vkDestroySwapchainKHR"));
    dd.GetSwapchainImagesKHR = reinterpret_cast<PFN_vkGetSwapchainImagesKHR>(gdpa(*pDevice, "vkGetSwapchainImagesKHR"));
    dd.QueuePresentKHR = reinterpret_cast<PFN_vkQueuePresentKHR>(gdpa(*pDevice, "vkQueuePresentKHR"));
    dd.CreateImageView = reinterpret_cast<PFN_vkCreateImageView>(gdpa(*pDevice, "vkCreateImageView"));
    dd.DestroyImageView = reinterpret_cast<PFN_vkDestroyImageView>(gdpa(*pDevice, "vkDestroyImageView"));
    dd.DeviceWaitIdle = reinterpret_cast<PFN_vkDeviceWaitIdle>(gdpa(*pDevice, "vkDeviceWaitIdle"));
    dd.defaultQueueFamily = (pCreateInfo->queueCreateInfoCount > 0)
        ? pCreateInfo->pQueueCreateInfos[0].queueFamilyIndex : 0u;
    dd.hasMutableFormat = hasMutableExt;
    dd.hasWpFeatures = hasWpFeats;
    g_devices[GetKey(*pDevice)] = dd;
    return res;
}

VKAPI_ATTR void VKAPI_CALL WP_DestroyDevice(
    VkDevice device, const VkAllocationCallbacks* pAllocator) {
    PFN_vkDestroyDevice fn = nullptr;
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        auto it = g_devices.find(GetKey(device));
        if (it != g_devices.end()) {
            DeviceData& dd = it->second;
            if (dd.DeviceWaitIdle) dd.DeviceWaitIdle(device);
            if (dd.wpCtx && g_sdkLoaded && g_sdk.DestroyVk) {
                LogLine("Destroying WarpPulse context after %llu frames.",
                        static_cast<unsigned long long>(dd.frameCount));
                g_sdk.DestroyVk(dd.wpCtx);
                dd.wpCtx = nullptr;
            }
            for (auto& kv : dd.swapchains) {
                DestroySwapchainViews(dd, kv.second);
            }
            dd.swapchains.clear();
            fn = dd.DestroyDevice;
            g_devices.erase(it);
        }
    }
    if (fn) fn(device, pAllocator);
}

VKAPI_ATTR void VKAPI_CALL WP_GetDeviceQueue(
    VkDevice device, uint32_t queueFamilyIndex, uint32_t queueIndex, VkQueue* pQueue) {
    PFN_vkGetDeviceQueue fn = nullptr;
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        auto it = g_devices.find(GetKey(device));
        if (it != g_devices.end()) fn = it->second.GetDeviceQueue;
    }
    if (fn) fn(device, queueFamilyIndex, queueIndex, pQueue);
    if (pQueue && *pQueue) {
        std::lock_guard<std::mutex> lock(g_mutex);
        g_queues[*pQueue] = queueFamilyIndex;
    }
}

VKAPI_ATTR void VKAPI_CALL WP_GetDeviceQueue2(
    VkDevice device, const VkDeviceQueueInfo2* pQueueInfo, VkQueue* pQueue) {
    PFN_vkGetDeviceQueue2 fn = nullptr;
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        auto it = g_devices.find(GetKey(device));
        if (it != g_devices.end()) fn = it->second.GetDeviceQueue2;
    }
    if (fn) fn(device, pQueueInfo, pQueue);
    if (pQueue && *pQueue && pQueueInfo) {
        std::lock_guard<std::mutex> lock(g_mutex);
        g_queues[*pQueue] = pQueueInfo->queueFamilyIndex;
    }
}

VKAPI_ATTR VkResult VKAPI_CALL WP_CreateSwapchainKHR(
    VkDevice device,
    const VkSwapchainCreateInfoKHR* pCreateInfo,
    const VkAllocationCallbacks* pAllocator,
    VkSwapchainKHR* pSwapchain) {
    PFN_vkCreateSwapchainKHR fn = nullptr;
    VkSwapchainCreateInfoKHR modCi = *pCreateInfo;
    VkFormat viewFormats[2] = {pCreateInfo->imageFormat, StripSrgb(pCreateInfo->imageFormat)};
    VkImageFormatListCreateInfo fmtList{};
    bool storageEnabled = false;
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        auto it = g_devices.find(GetKey(device));
        if (it != g_devices.end()) {
            DeviceData& dd = it->second;
            fn = dd.CreateSwapchainKHR;
            if (!g_blockedByVacGuard && dd.hasWpFeatures && dd.inst &&
                dd.inst->GetPhysicalDeviceSurfaceCapabilitiesKHR) {
                VkSurfaceCapabilitiesKHR caps{};
                if (dd.inst->GetPhysicalDeviceSurfaceCapabilitiesKHR(
                        dd.physDev, pCreateInfo->surface, &caps) == VK_SUCCESS) {
                    const VkImageUsageFlags wanted =
                        VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
                    modCi.imageUsage |= (caps.supportedUsageFlags & wanted);
                    if ((caps.supportedUsageFlags & VK_IMAGE_USAGE_STORAGE_BIT) &&
                        (!IsSrgbFormat(pCreateInfo->imageFormat) || dd.hasMutableFormat)) {
                        modCi.imageUsage |= VK_IMAGE_USAGE_STORAGE_BIT;
                        storageEnabled = true;
                        if (IsSrgbFormat(pCreateInfo->imageFormat)) {
                            modCi.flags |= VK_SWAPCHAIN_CREATE_MUTABLE_FORMAT_BIT_KHR;
                            bool hasFmtList = false;
                            const auto* p = reinterpret_cast<const VkBaseInStructure*>(modCi.pNext);
                            while (p) {
                                if (p->sType == VK_STRUCTURE_TYPE_IMAGE_FORMAT_LIST_CREATE_INFO) {
                                    hasFmtList = true;
                                    break;
                                }
                                p = p->pNext;
                            }
                            if (!hasFmtList) {
                                fmtList.sType = VK_STRUCTURE_TYPE_IMAGE_FORMAT_LIST_CREATE_INFO;
                                fmtList.pNext = modCi.pNext;
                                fmtList.viewFormatCount = 2;
                                fmtList.pViewFormats = viewFormats;
                                modCi.pNext = &fmtList;
                            }
                        }
                    }
                }
            }
        }
    }
    if (!fn) return VK_ERROR_INITIALIZATION_FAILED;
    VkResult res = fn(device, &modCi, pAllocator, pSwapchain);
    if (res != VK_SUCCESS && storageEnabled) {
        storageEnabled = false;
        modCi.flags = pCreateInfo->flags;
        modCi.pNext = pCreateInfo->pNext;
        modCi.imageUsage = pCreateInfo->imageUsage |
            VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
        res = fn(device, &modCi, pAllocator, pSwapchain);
    }
    if (res == VK_SUCCESS && pSwapchain && *pSwapchain) {
        std::lock_guard<std::mutex> lock(g_mutex);
        auto it = g_devices.find(GetKey(device));
        if (it != g_devices.end()) {
            SwapchainData sc{};
            sc.width = pCreateInfo->imageExtent.width;
            sc.height = pCreateInfo->imageExtent.height;
            sc.format = pCreateInfo->imageFormat;
            sc.storageEnabled = storageEnabled;
            it->second.swapchains[*pSwapchain] = sc;
            LogLine("Swapchain created: %ux%u fmt=%d directStorage=%d",
                    sc.width, sc.height, static_cast<int>(sc.format),
                    storageEnabled ? 1 : 0);
        }
    }
    return res;
}

VKAPI_ATTR VkResult VKAPI_CALL WP_GetSwapchainImagesKHR(
    VkDevice device, VkSwapchainKHR swapchain, uint32_t* pCount, VkImage* pImages) {
    PFN_vkGetSwapchainImagesKHR fn = nullptr;
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        auto it = g_devices.find(GetKey(device));
        if (it != g_devices.end()) fn = it->second.GetSwapchainImagesKHR;
    }
    if (!fn) return VK_ERROR_INITIALIZATION_FAILED;
    VkResult res = fn(device, swapchain, pCount, pImages);
    if (res == VK_SUCCESS && pImages && pCount && *pCount > 0) {
        std::lock_guard<std::mutex> lock(g_mutex);
        auto it = g_devices.find(GetKey(device));
        if (it != g_devices.end()) {
            DeviceData& dd = it->second;
            auto scIt = dd.swapchains.find(swapchain);
            if (scIt != dd.swapchains.end()) {
                SwapchainData& sc = scIt->second;
                DestroySwapchainViews(dd, sc);
                sc.images.assign(pImages, pImages + *pCount);
                if (sc.storageEnabled && dd.CreateImageView) {
                    sc.storageViews.resize(sc.images.size(), VK_NULL_HANDLE);
                    for (size_t i = 0; i < sc.images.size(); ++i) {
                        VkImageViewCreateInfo vi{};
                        vi.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
                        vi.image = sc.images[i];
                        vi.viewType = VK_IMAGE_VIEW_TYPE_2D;
                        vi.format = StripSrgb(sc.format);
                        vi.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
                        if (dd.CreateImageView(device, &vi, nullptr, &sc.storageViews[i]) != VK_SUCCESS) {
                            sc.storageViews[i] = VK_NULL_HANDLE;
                        }
                    }
                }
            }
        }
    }
    return res;
}

VKAPI_ATTR void VKAPI_CALL WP_DestroySwapchainKHR(
    VkDevice device, VkSwapchainKHR swapchain, const VkAllocationCallbacks* pAllocator) {
    PFN_vkDestroySwapchainKHR fn = nullptr;
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        auto it = g_devices.find(GetKey(device));
        if (it != g_devices.end()) {
            DeviceData& dd = it->second;
            if (dd.DeviceWaitIdle && dd.wpCtx) dd.DeviceWaitIdle(device);
            auto scIt = dd.swapchains.find(swapchain);
            if (scIt != dd.swapchains.end()) {
                DestroySwapchainViews(dd, scIt->second);
                dd.swapchains.erase(scIt);
            }
            fn = dd.DestroySwapchainKHR;
        }
    }
    if (fn) fn(device, swapchain, pAllocator);
}

VkPhysicalDevice ResolveLoaderPhysicalDevice(VkInstance inst, const VkPhysicalDeviceProperties& want) {
    HMODULE vkMod = GetModuleHandleA("vulkan-1.dll");
    if (!vkMod || !inst) return VK_NULL_HANDLE;
    auto enumFn = reinterpret_cast<PFN_vkEnumeratePhysicalDevices>(GetProcAddress(vkMod, "vkEnumeratePhysicalDevices"));
    auto propsFn = reinterpret_cast<PFN_vkGetPhysicalDeviceProperties>(GetProcAddress(vkMod, "vkGetPhysicalDeviceProperties"));
    if (!enumFn || !propsFn) return VK_NULL_HANDLE;
    uint32_t count = 0;
    if (enumFn(inst, &count, nullptr) != VK_SUCCESS || count == 0) return VK_NULL_HANDLE;
    std::vector<VkPhysicalDevice> pds(count);
    if (enumFn(inst, &count, pds.data()) != VK_SUCCESS || count == 0) return VK_NULL_HANDLE;
    for (uint32_t i = 0; i < count; ++i) {
        VkPhysicalDeviceProperties p{};
        propsFn(pds[i], &p);
        if (p.vendorID == want.vendorID && p.deviceID == want.deviceID &&
            std::strcmp(p.deviceName, want.deviceName) == 0) {
            return pds[i];
        }
    }
    return pds[0];
}

VKAPI_ATTR VkResult VKAPI_CALL WP_QueuePresentKHR(
    VkQueue queue, const VkPresentInfoKHR* pPresentInfo) {
    PFN_vkQueuePresentKHR fn = nullptr;
    VkPresentInfoKHR modPi = *pPresentInfo;
    std::vector<VkSemaphore> modSems;

    const bool f9Down = (GetAsyncKeyState(VK_F9) & 0x8000) != 0;
    if (f9Down && !g_f9WasDown) {
        const bool next = !g_enabled.load();
        g_enabled.store(next);
        LogLine("WarpPulse toggled %s via F9.", next ? "ON" : "OFF");
    }
    g_f9WasDown = f9Down;

    {
        std::lock_guard<std::mutex> lock(g_mutex);
        auto dIt = g_devices.find(GetKey(queue));
        if (dIt == g_devices.end()) return VK_ERROR_DEVICE_LOST;
        DeviceData& dd = dIt->second;
        fn = dd.QueuePresentKHR;
        uint32_t qFamily = dd.defaultQueueFamily;
        auto qIt = g_queues.find(queue);
        if (qIt != g_queues.end()) qFamily = qIt->second;

        if (!g_blockedByVacGuard && dd.hasWpFeatures && !dd.wpInitFailed &&
            g_enabled.load() && pPresentInfo->swapchainCount > 0) {
            if (!dd.wpCtx && EnsureSdkLoadedLocked()) {
                EnsureRawInputThread();
                if (!dd.loaderPhysDev && dd.inst) {
                    dd.loaderPhysDev = ResolveLoaderPhysicalDevice(dd.inst->instance, dd.physProps);
                }
                WarpPulseVkCreateInfo ci{};
                ci.structSize = sizeof(ci);
                ci.physicalDevice = dd.loaderPhysDev ? dd.loaderPhysDev : dd.physDev;
                ci.device = dd.device;
                ci.queue = queue;
                ci.queueFamilyIndex = qFamily;
                std::string shaderDir = GetLayerDir() + "shaders";
                ci.shaderDir = shaderDir.c_str();
                dd.wpCtx = g_sdk.CreateVk(&ci);
                if (!dd.wpCtx) {
                    dd.wpInitFailed = true;
                    LogLine("ERROR: WarpPulse_CreateVk failed: %s",
                            g_sdk.GetLastError ? g_sdk.GetLastError() : "unknown");
                } else {
                    dd.wpQueue = queue;
                    dd.wpQueueFamily = qFamily;
                    LogLine("WarpPulse_CreateVk initialized (queueFamily=%u).", dd.wpQueueFamily);
                }
            }

            if (dd.wpCtx) {
                VkSwapchainKHR scHandle = pPresentInfo->pSwapchains[0];
                const uint32_t imgIdx = pPresentInfo->pImageIndices[0];
                auto scIt = dd.swapchains.find(scHandle);
                if (scIt != dd.swapchains.end() && imgIdx < scIt->second.images.size()) {
                    const SwapchainData& sc = scIt->second;
                    const int64_t dx = g_rawDx.exchange(0, std::memory_order_relaxed);
                    const int64_t dy = g_rawDy.exchange(0, std::memory_order_relaxed);
                    const uint64_t rawEv = g_rawEvents.exchange(0, std::memory_order_relaxed);
                    dd.windowRawEvents += rawEv;
                    float yawDeg = 0.0f;
                    float pitchDeg = 0.0f;
                    HWND fg = GetForegroundWindow();
                    DWORD fgPid = 0;
                    if (fg) GetWindowThreadProcessId(fg, &fgPid);
                    CURSORINFO ciCursor{};
                    ciCursor.cbSize = sizeof(ciCursor);
                    const bool cursorHidden = GetCursorInfo(&ciCursor) &&
                        ((ciCursor.flags & CURSOR_SHOWING) == 0);
                    RECT clipRect{};
                    bool cursorClipped = false;
                    if (GetClipCursor(&clipRect)) {
                        const int vW = GetSystemMetrics(SM_CXVIRTUALSCREEN);
                        const int vH = GetSystemMetrics(SM_CYVIRTUALSCREEN);
                        const int cW = clipRect.right - clipRect.left;
                        const int cH = clipRect.bottom - clipRect.top;
                        cursorClipped = (vW > 0 && vH > 0 && (cW < vW - 4 || cH < vH - 4));
                    }
                    if (fgPid == GetCurrentProcessId() && (cursorHidden || cursorClipped)) {
                        const float degPerCount = 0.022f * g_sens;
                        yawDeg = std::clamp(static_cast<float>(dx) * degPerCount, -4.0f, 4.0f);
                        pitchDeg = std::clamp(static_cast<float>(dy) * degPerCount, -4.0f, 4.0f);
                    }
                    if (yawDeg != 0.0f || pitchDeg != 0.0f) {
                        dd.windowWarpedFrames++;
                        dd.windowMaxYaw = std::max(dd.windowMaxYaw, std::fabs(yawDeg));
                        dd.windowMaxPitch = std::max(dd.windowMaxPitch, std::fabs(pitchDeg));
                    }

                    WarpPulseVkFrameInfo fi{};
                    fi.structSize = sizeof(fi);
                    fi.swapchainImage = sc.images[imgIdx];
                    fi.swapchainView = (imgIdx < sc.storageViews.size()) ? sc.storageViews[imgIdx] : nullptr;
                    fi.swapchainFormat = static_cast<uint32_t>(sc.format);
                    fi.swapchainLayout = 0;
                    fi.width = sc.width;
                    fi.height = sc.height;
                    fi.quality = WARPPULSE_QUALITY_FAST;
                    fi.deltaYawDeg = yawDeg;
                    fi.deltaPitchDeg = pitchDeg;
                    fi.frameId = static_cast<uint32_t>(dd.frameCount);

                    void* sem = nullptr;
                    if (pPresentInfo->waitSemaphoreCount > 0 && pPresentInfo->pWaitSemaphores) {
                        sem = pPresentInfo->pWaitSemaphores[0];
                    }
                    if (g_sdk.SubmitVkAsync(dd.wpCtx, &fi, dd.frameSlot++, &sem)) {
                        dd.frameCount++;
                        modSems.assign(pPresentInfo->pWaitSemaphores,
                                       pPresentInfo->pWaitSemaphores + pPresentInfo->waitSemaphoreCount);
                        if (modSems.empty()) {
                            modSems.push_back(static_cast<VkSemaphore>(sem));
                        } else {
                            modSems[0] = static_cast<VkSemaphore>(sem);
                        }
                        modPi.waitSemaphoreCount = static_cast<uint32_t>(modSems.size());
                        modPi.pWaitSemaphores = modSems.data();
                        if (dd.frameCount == 1 || (dd.frameCount % 600) == 0) {
                            LogLine("Submitted frame %llu (%ux%u yaw=%.3f pitch=%.3f directView=%d warped=%llu maxYaw=%.3f maxPitch=%.3f rawEv=%llu hidden=%d clipped=%d)",
                                    static_cast<unsigned long long>(dd.frameCount),
                                    sc.width, sc.height, yawDeg, pitchDeg,
                                    fi.swapchainView ? 1 : 0,
                                    static_cast<unsigned long long>(dd.windowWarpedFrames),
                                    dd.windowMaxYaw, dd.windowMaxPitch,
                                    static_cast<unsigned long long>(dd.windowRawEvents),
                                    cursorHidden ? 1 : 0, cursorClipped ? 1 : 0);
                            dd.windowWarpedFrames = 0;
                            dd.windowRawEvents = 0;
                            dd.windowMaxYaw = 0.0f;
                            dd.windowMaxPitch = 0.0f;
                        }
                    } else if (dd.frameCount == 0) {
                        dd.wpInitFailed = true;
                        LogLine("ERROR: WarpPulse_SubmitVkAsync failed: %s",
                                g_sdk.GetLastError ? g_sdk.GetLastError() : "unknown");
                    }
                }
            }
        }
    }
    return fn ? fn(queue, &modPi) : VK_ERROR_DEVICE_LOST;
}

}

WP_LAYER_EXPORT PFN_vkVoidFunction VKAPI_CALL WP_GetDeviceProcAddr(
    VkDevice device, const char* pName) {
    if (!pName) return nullptr;
    if (std::strcmp(pName, "vkGetDeviceProcAddr") == 0) return reinterpret_cast<PFN_vkVoidFunction>(WP_GetDeviceProcAddr);
    if (std::strcmp(pName, "vkDestroyDevice") == 0) return reinterpret_cast<PFN_vkVoidFunction>(WP_DestroyDevice);
    if (std::strcmp(pName, "vkGetDeviceQueue") == 0) return reinterpret_cast<PFN_vkVoidFunction>(WP_GetDeviceQueue);
    if (std::strcmp(pName, "vkGetDeviceQueue2") == 0) return reinterpret_cast<PFN_vkVoidFunction>(WP_GetDeviceQueue2);
    if (std::strcmp(pName, "vkCreateSwapchainKHR") == 0) return reinterpret_cast<PFN_vkVoidFunction>(WP_CreateSwapchainKHR);
    if (std::strcmp(pName, "vkDestroySwapchainKHR") == 0) return reinterpret_cast<PFN_vkVoidFunction>(WP_DestroySwapchainKHR);
    if (std::strcmp(pName, "vkGetSwapchainImagesKHR") == 0) return reinterpret_cast<PFN_vkVoidFunction>(WP_GetSwapchainImagesKHR);
    if (std::strcmp(pName, "vkQueuePresentKHR") == 0) return reinterpret_cast<PFN_vkVoidFunction>(WP_QueuePresentKHR);

    PFN_vkGetDeviceProcAddr gdpa = nullptr;
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        auto it = g_devices.find(GetKey(device));
        if (it != g_devices.end()) gdpa = it->second.gdpa;
    }
    return gdpa ? gdpa(device, pName) : nullptr;
}

WP_LAYER_EXPORT PFN_vkVoidFunction VKAPI_CALL WP_GetInstanceProcAddr(
    VkInstance instance, const char* pName) {
    if (!pName) return nullptr;
    if (std::strcmp(pName, "vkGetInstanceProcAddr") == 0) return reinterpret_cast<PFN_vkVoidFunction>(WP_GetInstanceProcAddr);
    if (std::strcmp(pName, "vkCreateInstance") == 0) return reinterpret_cast<PFN_vkVoidFunction>(WP_CreateInstance);
    if (std::strcmp(pName, "vkDestroyInstance") == 0) return reinterpret_cast<PFN_vkVoidFunction>(WP_DestroyInstance);
    if (std::strcmp(pName, "vkCreateDevice") == 0) return reinterpret_cast<PFN_vkVoidFunction>(WP_CreateDevice);
    if (std::strcmp(pName, "vkGetDeviceProcAddr") == 0) return reinterpret_cast<PFN_vkVoidFunction>(WP_GetDeviceProcAddr);
    if (std::strcmp(pName, "vkGetDeviceQueue") == 0) return reinterpret_cast<PFN_vkVoidFunction>(WP_GetDeviceQueue);
    if (std::strcmp(pName, "vkGetDeviceQueue2") == 0) return reinterpret_cast<PFN_vkVoidFunction>(WP_GetDeviceQueue2);

    PFN_vkGetInstanceProcAddr gipa = nullptr;
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        auto it = g_instances.find(GetKey(instance));
        if (it != g_instances.end()) gipa = it->second.gipa;
    }
    return gipa ? gipa(instance, pName) : nullptr;
}

WP_LAYER_EXPORT VkResult VKAPI_CALL WP_NegotiateLoaderLayerInterfaceVersion(
    VkNegotiateLayerInterface* pVersionStruct) {
    if (!pVersionStruct || pVersionStruct->sType != LAYER_NEGOTIATE_INTERFACE_STRUCT) {
        return VK_ERROR_INITIALIZATION_FAILED;
    }
    if (pVersionStruct->loaderLayerInterfaceVersion >= 2) {
        pVersionStruct->loaderLayerInterfaceVersion = 2;
        pVersionStruct->pfnGetInstanceProcAddr = WP_GetInstanceProcAddr;
        pVersionStruct->pfnGetDeviceProcAddr = WP_GetDeviceProcAddr;
        pVersionStruct->pfnGetPhysicalDeviceProcAddr = nullptr;
    }
    return VK_SUCCESS;
}
