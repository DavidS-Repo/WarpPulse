#include "warppulse_sdk.h"

#include <chrono>
#include <cmath>
#include <cstring>
#include <immintrin.h>
#include <memory>
#include <string>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <d3d12.h>
#include <wrl/client.h>
#include <vulkan/vulkan.h>

#include "warppulse_backend_d3d12.h"
#include "warppulse_backend_vulkan.h"

using Microsoft::WRL::ComPtr;

namespace {

thread_local std::string g_sdkLastError;

void SetSdkError(const char* msg) {
    g_sdkLastError = msg ? msg : "";
}

std::string ResolveShaderDir(const char* shaderDir) {
    if (shaderDir && shaderDir[0] != '\0') {
        return shaderDir;
    }
    HMODULE hm = nullptr;
    if (GetModuleHandleExA(
            GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
            reinterpret_cast<LPCSTR>(&ResolveShaderDir), &hm) &&
        hm != nullptr) {
        char path[MAX_PATH] = {};
        if (GetModuleFileNameA(hm, path, MAX_PATH) > 0) {
            char* slash = strrchr(path, '\\');
            if (!slash) slash = strrchr(path, '/');
            if (slash) {
                *(slash + 1) = '\0';
                return std::string(path) + "shaders";
            }
        }
    }
    return "shaders";
}

void BuildRotationMatrix(float yawDeg, float pitchDeg, float rollDeg, float out[16]) {
    if (yawDeg == 0.0f && pitchDeg == 0.0f && rollDeg == 0.0f) {
        std::memset(out, 0, sizeof(float) * 16u);
        out[0]  = 1.0f;
        out[5]  = 1.0f;
        out[10] = 1.0f;
        out[15] = 1.0f;
        return;
    }
    constexpr float kDegToRad = 3.14159265358979323846f / 180.0f;
    const float cy = std::cos(yawDeg * kDegToRad);
    const float sy = std::sin(yawDeg * kDegToRad);
    const float cp = std::cos(pitchDeg * kDegToRad);
    const float sp = std::sin(pitchDeg * kDegToRad);
    const float cr = std::cos(rollDeg * kDegToRad);
    const float sr = std::sin(rollDeg * kDegToRad);

    std::memset(out, 0, sizeof(float) * 16u);
    out[0]  = cy * cr + sy * sp * sr;
    out[1]  = cr * sy * sp - cy * sr;
    out[2]  = -sy * cp;
    out[4]  = cp * sr;
    out[5]  = cp * cr;
    out[6]  = sp;
    out[8]  = sy * cr - cy * sp * sr;
    out[9]  = -sy * sr - cy * sp * cr;
    out[10] = cy * cp;
    out[15] = 1.0f;
}

warppulse::wrapper::WarpPulseGpuConstants BuildWarpConstants(
    uint32_t w, uint32_t h,
    bool hasExternalDepth, bool hasUi, bool hasMv, bool hasNoWarp,
    uint32_t flags, float yawDeg, float pitchDeg, float rollDeg,
    const float camRelMatrix[16], float inpaintRadius, uint32_t frameId) {
    warppulse::wrapper::WarpPulseGpuConstants c{};
    c.outAndDepthDim[0] = w;
    c.outAndDepthDim[1] = h;
    c.outAndDepthDim[2] = w;
    c.outAndDepthDim[3] = h;
    c.outputSubrect[2]  = static_cast<int32_t>(w);
    c.outputSubrect[3]  = static_cast<int32_t>(h);
    c.hudlessSubrect[2] = static_cast<int32_t>(w);
    c.hudlessSubrect[3] = static_cast<int32_t>(h);
    c.depthSubrect[2]   = hasExternalDepth ? static_cast<int32_t>(w) : 1;
    c.depthSubrect[3]   = hasExternalDepth ? static_cast<int32_t>(h) : 1;
    if (hasUi) {
        c.uiSubrect[2] = static_cast<int32_t>(w);
        c.uiSubrect[3] = static_cast<int32_t>(h);
    }
    if (hasMv) {
        c.mvSubrect[2] = static_cast<int32_t>(w);
        c.mvSubrect[3] = static_cast<int32_t>(h);
    }
    if (hasNoWarp) {
        c.noWarpSubrect[2] = static_cast<int32_t>(w);
        c.noWarpSubrect[3] = static_cast<int32_t>(h);
    }
    c.seedRadiusFrame[0] = 257u;
    const float r = (inpaintRadius > 0.0f) ? inpaintRadius : 3.0f;
    std::memcpy(&c.seedRadiusFrame[1], &r, sizeof(float));
    c.seedRadiusFrame[2] = frameId;
    c.boolFlags[0] = (flags & WARPPULSE_FLAG_DEPTH_INVERTED) ? 1u : 0u;
    c.boolFlags[2] = hasNoWarp ? 1u : 0u;
    c.boolFlags[3] = (flags & WARPPULSE_FLAG_PREMULTIPLIED_UI) ? 1u : 0u;
    c.extentPad[0] = w;
    c.extentPad[1] = h;
    c.extentPad[2] = (hasMv ? 1u : 0u) | (hasUi ? 2u : 0u) | (hasExternalDepth ? 0u : 8u);

    if (flags & WARPPULSE_FLAG_USE_MATRIX4X4) {
        std::memcpy(c.camRelMatrixA, camRelMatrix, sizeof(c.camRelMatrixA));
    } else {
        BuildRotationMatrix(yawDeg, pitchDeg, rollDeg, c.camRelMatrixA);
    }
    c.camRelMatrixB[0]  = 1.0f;
    c.camRelMatrixB[5]  = 1.0f;
    c.camRelMatrixB[10] = 1.0f;
    c.camRelMatrixB[15] = 1.0f;
    return c;
}

VkFormat StripSrgbVk(VkFormat fmt) {
    switch (fmt) {
        case VK_FORMAT_R8G8B8A8_SRGB:       return VK_FORMAT_R8G8B8A8_UNORM;
        case VK_FORMAT_B8G8R8A8_SRGB:       return VK_FORMAT_B8G8R8A8_UNORM;
        case VK_FORMAT_A8B8G8R8_SRGB_PACK32:return VK_FORMAT_A8B8G8R8_UNORM_PACK32;
        default:                            return fmt;
    }
}

DXGI_FORMAT StripSrgbDxgi(DXGI_FORMAT fmt) {
    switch (fmt) {
        case DXGI_FORMAT_R8G8B8A8_UNORM_SRGB: return DXGI_FORMAT_R8G8B8A8_UNORM;
        case DXGI_FORMAT_B8G8R8A8_UNORM_SRGB: return DXGI_FORMAT_B8G8R8A8_UNORM;
        default:                              return fmt;
    }
}

uint32_t FindMemoryType(const VkPhysicalDeviceMemoryProperties& mp,
                        uint32_t bits, VkMemoryPropertyFlags props) {
    for (uint32_t i = 0; i < mp.memoryTypeCount; ++i) {
        if ((bits & (1u << i)) && ((mp.memoryTypes[i].propertyFlags & props) == props)) {
            return i;
        }
    }
    return UINT32_MAX;
}

struct VkSdkContext {
    std::unique_ptr<warppulse::wrapper::VulkanWarpPulseBackend> backend;
    VkPhysicalDevice physDev = VK_NULL_HANDLE;
    VkDevice dev = VK_NULL_HANDLE;
    VkQueue queue = VK_NULL_HANDLE;
    uint32_t queueFamily = 0;
    VkPhysicalDeviceMemoryProperties memProps{};
    WarpPulseQueueLockFn lockFn = nullptr;
    WarpPulseQueueLockFn unlockFn = nullptr;
    void* lockUser = nullptr;

    uint32_t width = 0;
    uint32_t height = 0;
    VkFormat format = VK_FORMAT_UNDEFINED;
    VkImage hudImg = VK_NULL_HANDLE;
    VkDeviceMemory hudMem = VK_NULL_HANDLE;
    VkImageView hudView = VK_NULL_HANDLE;
    VkImageLayout hudLayout = VK_IMAGE_LAYOUT_UNDEFINED;

    VkImage depImg = VK_NULL_HANDLE;
    VkDeviceMemory depMem = VK_NULL_HANDLE;
    VkImageView depView = VK_NULL_HANDLE;
    bool depInitialized = false;

    VkImage outImg = VK_NULL_HANDLE;
    VkDeviceMemory outMem = VK_NULL_HANDLE;
    VkImageView outView = VK_NULL_HANDLE;
    VkImageLayout outLayout = VK_IMAGE_LAYOUT_UNDEFINED;

    VkCommandPool pool = VK_NULL_HANDLE;
    VkCommandBuffer cb[2] = {VK_NULL_HANDLE, VK_NULL_HANDLE};
    VkFence fence[2] = {VK_NULL_HANDLE, VK_NULL_HANDLE};
    VkSemaphore doneSem[2] = {VK_NULL_HANDLE, VK_NULL_HANDLE};
    bool slotSubmitted[2] = {false, false};

    void DestroyImages() {
        if (hudView) { vkDestroyImageView(dev, hudView, nullptr); hudView = VK_NULL_HANDLE; }
        if (hudImg)  { vkDestroyImage(dev, hudImg, nullptr); hudImg = VK_NULL_HANDLE; }
        if (hudMem)  { vkFreeMemory(dev, hudMem, nullptr); hudMem = VK_NULL_HANDLE; }
        if (depView) { vkDestroyImageView(dev, depView, nullptr); depView = VK_NULL_HANDLE; }
        if (depImg)  { vkDestroyImage(dev, depImg, nullptr); depImg = VK_NULL_HANDLE; }
        if (depMem)  { vkFreeMemory(dev, depMem, nullptr); depMem = VK_NULL_HANDLE; }
        if (outView) { vkDestroyImageView(dev, outView, nullptr); outView = VK_NULL_HANDLE; }
        if (outImg)  { vkDestroyImage(dev, outImg, nullptr); outImg = VK_NULL_HANDLE; }
        if (outMem)  { vkFreeMemory(dev, outMem, nullptr); outMem = VK_NULL_HANDLE; }
        hudLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        outLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        depInitialized = false;
        width = 0;
        height = 0;
        format = VK_FORMAT_UNDEFINED;
    }

    bool CreateImageAndView(uint32_t w, uint32_t h, VkFormat fmt,
                            VkImageUsageFlags usage,
                            VkImage& outImage, VkDeviceMemory& outMemory,
                            VkImageView& outImageView) {
        VkImageCreateInfo ii{};
        ii.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
        ii.imageType = VK_IMAGE_TYPE_2D;
        ii.format = fmt;
        ii.extent = {w, h, 1};
        ii.mipLevels = 1;
        ii.arrayLayers = 1;
        ii.samples = VK_SAMPLE_COUNT_1_BIT;
        ii.tiling = VK_IMAGE_TILING_OPTIMAL;
        ii.usage = usage;
        ii.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
        ii.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        if (vkCreateImage(dev, &ii, nullptr, &outImage) != VK_SUCCESS) return false;
        VkMemoryRequirements mr{};
        vkGetImageMemoryRequirements(dev, outImage, &mr);
        const uint32_t mt = FindMemoryType(memProps, mr.memoryTypeBits,
                                           VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
        if (mt == UINT32_MAX) return false;
        VkMemoryAllocateInfo ma{};
        ma.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
        ma.allocationSize = mr.size;
        ma.memoryTypeIndex = mt;
        if (vkAllocateMemory(dev, &ma, nullptr, &outMemory) != VK_SUCCESS) return false;
        if (vkBindImageMemory(dev, outImage, outMemory, 0) != VK_SUCCESS) return false;
        VkImageViewCreateInfo vi{};
        vi.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
        vi.image = outImage;
        vi.viewType = VK_IMAGE_VIEW_TYPE_2D;
        vi.format = fmt;
        vi.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        return vkCreateImageView(dev, &vi, nullptr, &outImageView) == VK_SUCCESS;
    }

    bool EnsureImages(uint32_t w, uint32_t h, VkFormat fmt, bool needFallbackOut) {
        if (w != width || h != height || fmt != format || hudImg == VK_NULL_HANDLE) {
            DestroyImages();
            if (!CreateImageAndView(w, h, fmt,
                    VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT,
                    hudImg, hudMem, hudView)) {
                DestroyImages();
                SetSdkError("WarpPulse_CreateVk: failed to create hudless image");
                return false;
            }
            if (!CreateImageAndView(1u, 1u, VK_FORMAT_R32_SFLOAT,
                    VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT,
                    depImg, depMem, depView)) {
                DestroyImages();
                SetSdkError("WarpPulse_CreateVk: failed to create 1x1 depth image");
                return false;
            }
            width = w;
            height = h;
            format = fmt;
        }
        if (needFallbackOut && outImg == VK_NULL_HANDLE) {
            if (!CreateImageAndView(w, h, VK_FORMAT_R16G16B16A16_SFLOAT,
                    VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT,
                    outImg, outMem, outView)) {
                SetSdkError("WarpPulse_RecordVk: failed to create fallback RGBA16F output");
                return false;
            }
            outLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        }
        return true;
    }

    bool EnsureAsyncObjects() {
        if (pool != VK_NULL_HANDLE) return true;
        VkCommandPoolCreateInfo ci{};
        ci.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
        ci.flags = VK_COMMAND_POOL_CREATE_TRANSIENT_BIT |
                   VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
        ci.queueFamilyIndex = queueFamily;
        if (vkCreateCommandPool(dev, &ci, nullptr, &pool) != VK_SUCCESS) return false;
        VkCommandBufferAllocateInfo ai{};
        ai.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
        ai.commandPool = pool;
        ai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        ai.commandBufferCount = 2;
        if (vkAllocateCommandBuffers(dev, &ai, cb) != VK_SUCCESS) return false;
        VkFenceCreateInfo fi{};
        fi.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
        fi.flags = VK_FENCE_CREATE_SIGNALED_BIT;
        VkSemaphoreCreateInfo smi{};
        smi.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;
        for (int i = 0; i < 2; ++i) {
            if (vkCreateFence(dev, &fi, nullptr, &fence[i]) != VK_SUCCESS) return false;
            if (vkCreateSemaphore(dev, &smi, nullptr, &doneSem[i]) != VK_SUCCESS) return false;
        }
        return true;
    }
};

struct D3D12SdkContext {
    std::unique_ptr<warppulse::wrapper::D3D12WarpPulseBackend> backend;
    ID3D12Device* dev = nullptr;
    ID3D12CommandQueue* queue = nullptr;
    uint32_t width = 0;
    uint32_t height = 0;
    DXGI_FORMAT format = DXGI_FORMAT_UNKNOWN;
    ComPtr<ID3D12Resource> hudCopy;
    ComPtr<ID3D12Resource> dep1x1;
    ComPtr<ID3D12Resource> depUpload;
    ComPtr<ID3D12Resource> outCopy;
    bool depInitialized = false;

    bool EnsureResources(uint32_t w, uint32_t h, DXGI_FORMAT fmt, bool needFallbackOut) {
        if (w != width || h != height || fmt != format || !hudCopy) {
            hudCopy.Reset();
            dep1x1.Reset();
            depUpload.Reset();
            outCopy.Reset();
            depInitialized = false;

            D3D12_HEAP_PROPERTIES heapDef{};
            heapDef.Type = D3D12_HEAP_TYPE_DEFAULT;
            D3D12_RESOURCE_DESC desc{};
            desc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
            desc.Width = w;
            desc.Height = h;
            desc.DepthOrArraySize = 1;
            desc.MipLevels = 1;
            desc.Format = fmt;
            desc.SampleDesc.Count = 1;
            desc.Layout = D3D12_TEXTURE_LAYOUT_UNKNOWN;
            desc.Flags = D3D12_RESOURCE_FLAG_NONE;
            if (FAILED(dev->CreateCommittedResource(
                    &heapDef, D3D12_HEAP_FLAG_NONE, &desc,
                    D3D12_RESOURCE_STATE_COPY_DEST, nullptr,
                    IID_PPV_ARGS(&hudCopy)))) {
                SetSdkError("WarpPulse_RecordD3D12: failed to create hudCopy");
                return false;
            }
            desc.Width = 1;
            desc.Height = 1;
            desc.Format = DXGI_FORMAT_R32_FLOAT;
            if (FAILED(dev->CreateCommittedResource(
                    &heapDef, D3D12_HEAP_FLAG_NONE, &desc,
                    D3D12_RESOURCE_STATE_COPY_DEST, nullptr,
                    IID_PPV_ARGS(&dep1x1)))) {
                SetSdkError("WarpPulse_RecordD3D12: failed to create dep1x1");
                return false;
            }
            D3D12_HEAP_PROPERTIES heapUp{};
            heapUp.Type = D3D12_HEAP_TYPE_UPLOAD;
            D3D12_RESOURCE_DESC upDesc{};
            upDesc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
            upDesc.Width = 256;
            upDesc.Height = 1;
            upDesc.DepthOrArraySize = 1;
            upDesc.MipLevels = 1;
            upDesc.Format = DXGI_FORMAT_UNKNOWN;
            upDesc.SampleDesc.Count = 1;
            upDesc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
            if (FAILED(dev->CreateCommittedResource(
                    &heapUp, D3D12_HEAP_FLAG_NONE, &upDesc,
                    D3D12_RESOURCE_STATE_GENERIC_READ, nullptr,
                    IID_PPV_ARGS(&depUpload)))) {
                SetSdkError("WarpPulse_RecordD3D12: failed to create depUpload");
                return false;
            }
            void* mapped = nullptr;
            if (SUCCEEDED(depUpload->Map(0, nullptr, &mapped)) && mapped) {
                const float half = 0.5f;
                std::memcpy(mapped, &half, sizeof(float));
                depUpload->Unmap(0, nullptr);
            }
            width = w;
            height = h;
            format = fmt;
        }
        if (needFallbackOut && !outCopy) {
            D3D12_HEAP_PROPERTIES heapDef{};
            heapDef.Type = D3D12_HEAP_TYPE_DEFAULT;
            D3D12_RESOURCE_DESC desc{};
            desc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
            desc.Width = w;
            desc.Height = h;
            desc.DepthOrArraySize = 1;
            desc.MipLevels = 1;
            desc.Format = DXGI_FORMAT_R32G32B32A32_FLOAT;
            desc.SampleDesc.Count = 1;
            desc.Layout = D3D12_TEXTURE_LAYOUT_UNKNOWN;
            desc.Flags = D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS;
            if (FAILED(dev->CreateCommittedResource(
                    &heapDef, D3D12_HEAP_FLAG_NONE, &desc,
                    D3D12_RESOURCE_STATE_UNORDERED_ACCESS, nullptr,
                    IID_PPV_ARGS(&outCopy)))) {
                SetSdkError("WarpPulse_RecordD3D12: failed to create outCopy");
                return false;
            }
        }
        return true;
    }
};

}

extern "C" {

const char* WarpPulse_SdkGetLastError(void) {
    return g_sdkLastError.c_str();
}

WarpPulseHandle WarpPulse_CreateVk(const WarpPulseVkCreateInfo* info) {
    if (!info || !info->physicalDevice || !info->device || !info->queue) {
        SetSdkError("WarpPulse_CreateVk: null physicalDevice, device, or queue");
        return nullptr;
    }
    auto ctx = std::make_unique<VkSdkContext>();
    ctx->physDev = static_cast<VkPhysicalDevice>(info->physicalDevice);
    ctx->dev = static_cast<VkDevice>(info->device);
    ctx->queue = static_cast<VkQueue>(info->queue);
    ctx->queueFamily = info->queueFamilyIndex;
    ctx->lockFn = info->queueLockFn;
    ctx->unlockFn = info->queueUnlockFn;
    ctx->lockUser = info->queueLockUser;
    vkGetPhysicalDeviceMemoryProperties(ctx->physDev, &ctx->memProps);

    const std::string shaderDir = ResolveShaderDir(info->shaderDir);
    ctx->backend = std::make_unique<warppulse::wrapper::VulkanWarpPulseBackend>(
        ctx->physDev, ctx->dev, ctx->queue, ctx->queueFamily, shaderDir);
    if (!ctx->backend->isAvailable()) {
        g_sdkLastError = ctx->backend->lastError();
        return nullptr;
    }
    return reinterpret_cast<WarpPulseHandle>(ctx.release());
}

uint32_t WarpPulse_RecordVk(
    WarpPulseHandle handle, void* vkCommandBuffer, const WarpPulseVkFrameInfo* frame) {
    if (!handle || !vkCommandBuffer || !frame || !frame->swapchainImage ||
        frame->width == 0 || frame->height == 0) {
        SetSdkError("WarpPulse_RecordVk: invalid argument");
        return 0u;
    }
    auto* ctx = reinterpret_cast<VkSdkContext*>(handle);
    auto cmd = static_cast<VkCommandBuffer>(vkCommandBuffer);
    auto scImg = static_cast<VkImage>(frame->swapchainImage);
    auto scView = static_cast<VkImageView>(frame->swapchainView);
    const VkFormat scFmt = static_cast<VkFormat>(frame->swapchainFormat);
    const VkImageLayout scLayout = (frame->swapchainLayout == 0u)
        ? VK_IMAGE_LAYOUT_PRESENT_SRC_KHR
        : static_cast<VkImageLayout>(frame->swapchainLayout);
    const bool directStorage = (scView != VK_NULL_HANDLE);
    const VkFormat hudFmt = directStorage ? StripSrgbVk(scFmt) : scFmt;

    if (!ctx->EnsureImages(frame->width, frame->height, hudFmt, !directStorage)) {
        return 0u;
    }

    if (!frame->depthView && !ctx->depInitialized) {
        VkImageMemoryBarrier db{};
        db.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
        db.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        db.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        db.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        db.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        db.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        db.image = ctx->depImg;
        db.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
                             VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 1, &db);
        VkClearColorValue half{{0.5f, 0.5f, 0.5f, 1.0f}};
        VkImageSubresourceRange rng{VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        vkCmdClearColorImage(cmd, ctx->depImg, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &half, 1, &rng);
        db.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        db.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        db.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        db.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
        vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT,
                             VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0, 0, nullptr, 0, nullptr, 1, &db);
        ctx->depInitialized = true;
    }

    const auto consts = BuildWarpConstants(
        frame->width, frame->height,
        frame->depthView != nullptr,
        frame->uiView != nullptr,
        frame->motionVectorsView != nullptr,
        frame->noWarpMaskView != nullptr,
        frame->flags,
        frame->deltaYawDeg, frame->deltaPitchDeg, frame->deltaRollDeg,
        frame->camRelMatrix, frame->inpaintRadius, frame->frameId);

    warppulse::wrapper::VulkanNativeResourceBindings binds{};
    binds.hudlessView = ctx->hudView;
    binds.depthView = frame->depthView ? static_cast<VkImageView>(frame->depthView) : ctx->depView;
    binds.uiView = static_cast<VkImageView>(frame->uiView);
    binds.motionVecsView = static_cast<VkImageView>(frame->motionVectorsView);
    binds.noWarpMaskView = static_cast<VkImageView>(frame->noWarpMaskView);
    binds.outputView = directStorage ? scView : ctx->outView;
    binds.scatterW = frame->width;
    binds.scatterH = frame->height;

    const warppulse::warp_ref::Grid2D scatterGrid =
        warppulse::warp_ref::ComputeScatterGrid(frame->width, frame->height);
    const warppulse::warp_ref::Grid2D outGrid =
        warppulse::warp_ref::ComputeOutputGrid(frame->width, frame->height);

    VkImageMemoryBarrier b[2]{};
    b[0].sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    b[0].srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
    b[0].dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
    b[0].oldLayout = scLayout;
    b[0].newLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
    b[0].srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b[0].dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b[0].image = scImg;
    b[0].subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};

    b[1].sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    b[1].srcAccessMask = 0;
    b[1].dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    b[1].oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    b[1].newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    b[1].srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b[1].dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b[1].image = ctx->hudImg;
    b[1].subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};

    vkCmdPipelineBarrier(cmd,
                         VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                         VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 2, b);

    VkImageCopy copy{};
    copy.srcSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    copy.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    copy.extent = {frame->width, frame->height, 1};
    vkCmdCopyImage(cmd, scImg, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                   ctx->hudImg, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &copy);

    auto runPasses = [&]() -> bool {
        if (frame->quality == WARPPULSE_QUALITY_SCATTER) {
            if (!ctx->backend->EnsureScatterBuffer(frame->width, frame->height)) return false;
            if (!ctx->backend->RecordDispatch(
                    cmd, warppulse::wrapper::WarpPass::Pass0_DepthScatter, scatterGrid, consts, binds, false)) {
                return false;
            }
            ctx->backend->RecordScatterBarrier(cmd);
            return ctx->backend->RecordDispatch(
                cmd, warppulse::wrapper::WarpPass::Pass1_GatherInpaintComposite, outGrid, consts, binds, false);
        }
        if (frame->quality == WARPPULSE_QUALITY_PASSTHROUGH) {
            return ctx->backend->RecordDispatch(
                cmd, warppulse::wrapper::WarpPass::Pass2_PassthroughComposite, outGrid, consts, binds, false);
        }
        return ctx->backend->RecordDispatch(
            cmd, warppulse::wrapper::WarpPass::Pass3_FastSingleGather, outGrid, consts, binds, false);
    };

    if (directStorage) {
        b[0].srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        b[0].dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
        b[0].oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        b[0].newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        b[0].image = ctx->hudImg;

        b[1].srcAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
        b[1].dstAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
        b[1].oldLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
        b[1].newLayout = VK_IMAGE_LAYOUT_GENERAL;
        b[1].image = scImg;

        vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT,
                             VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0, 0, nullptr, 0, nullptr, 2, b);
        ctx->hudLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;

        if (!runPasses()) return 0u;

        b[0].srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
        b[0].dstAccessMask = 0;
        b[0].oldLayout = VK_IMAGE_LAYOUT_GENERAL;
        b[0].newLayout = scLayout;
        b[0].image = scImg;
        vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                             VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, 0, 0, nullptr, 0, nullptr, 1, b);
    } else {
        b[0].srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        b[0].dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
        b[0].oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        b[0].newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        b[0].image = ctx->hudImg;

        b[1].srcAccessMask = 0;
        b[1].dstAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
        b[1].oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        b[1].newLayout = VK_IMAGE_LAYOUT_GENERAL;
        b[1].image = ctx->outImg;

        vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT,
                             VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0, 0, nullptr, 0, nullptr, 2, b);
        ctx->hudLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        ctx->outLayout = VK_IMAGE_LAYOUT_GENERAL;

        if (!runPasses()) return 0u;

        b[0].srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
        b[0].dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
        b[0].oldLayout = VK_IMAGE_LAYOUT_GENERAL;
        b[0].newLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
        b[0].image = ctx->outImg;

        b[1].srcAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
        b[1].dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        b[1].oldLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
        b[1].newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        b[1].image = scImg;

        vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_TRANSFER_BIT,
                             VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 2, b);
        ctx->outLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;

        VkImageBlit blit{};
        blit.srcSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        blit.srcOffsets[1] = {static_cast<int32_t>(frame->width), static_cast<int32_t>(frame->height), 1};
        blit.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        blit.dstOffsets[1] = {static_cast<int32_t>(frame->width), static_cast<int32_t>(frame->height), 1};
        vkCmdBlitImage(cmd, ctx->outImg, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                       scImg, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &blit, VK_FILTER_NEAREST);

        b[0].srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        b[0].dstAccessMask = 0;
        b[0].oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        b[0].newLayout = scLayout;
        b[0].image = scImg;
        vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT,
                             VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, 0, 0, nullptr, 0, nullptr, 1, b);
    }
    return 1u;
}

uint32_t WarpPulse_SubmitVkAsync(
    WarpPulseHandle handle, const WarpPulseVkFrameInfo* frame,
    uint32_t frameSlot, void** ioWaitAndSignalSemaphore) {
    if (!handle || !frame || !ioWaitAndSignalSemaphore) {
        SetSdkError("WarpPulse_SubmitVkAsync: invalid argument");
        return 0u;
    }
    auto* ctx = reinterpret_cast<VkSdkContext*>(handle);
    if (!ctx->EnsureAsyncObjects()) return 0u;
    const uint32_t slot = frameSlot & 1u;

    if (ctx->slotSubmitted[slot]) {
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::microseconds(300);
        int spin = 0;
        while (vkGetFenceStatus(ctx->dev, ctx->fence[slot]) == VK_NOT_READY) {
            if ((++spin & 15) == 0 && std::chrono::steady_clock::now() >= deadline) break;
            _mm_pause();
        }
        vkWaitForFences(ctx->dev, 1, &ctx->fence[slot], VK_TRUE, 5000000000ULL);
    }
    if ((frame->width != ctx->width || frame->height != ctx->height ||
         static_cast<VkFormat>(frame->swapchainFormat) != ctx->format) &&
        ctx->slotSubmitted[slot ^ 1u]) {
        vkWaitForFences(ctx->dev, 1, &ctx->fence[slot ^ 1u], VK_TRUE, 5000000000ULL);
    }

    VkCommandBuffer cmd = ctx->cb[slot];
    VkCommandBufferBeginInfo bi{};
    bi.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    vkResetCommandBuffer(cmd, 0);
    if (vkBeginCommandBuffer(cmd, &bi) != VK_SUCCESS) return 0u;
    const uint32_t recOk = WarpPulse_RecordVk(handle, cmd, frame);
    if (vkEndCommandBuffer(cmd) != VK_SUCCESS || !recOk) return 0u;

    auto waitSem = static_cast<VkSemaphore>(*ioWaitAndSignalSemaphore);
    VkPipelineStageFlags waitStage = VK_PIPELINE_STAGE_TRANSFER_BIT;
    VkSubmitInfo si{};
    si.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    si.waitSemaphoreCount = (waitSem != VK_NULL_HANDLE) ? 1u : 0u;
    si.pWaitSemaphores = (waitSem != VK_NULL_HANDLE) ? &waitSem : nullptr;
    si.pWaitDstStageMask = (waitSem != VK_NULL_HANDLE) ? &waitStage : nullptr;
    si.commandBufferCount = 1u;
    si.pCommandBuffers = &cmd;
    si.signalSemaphoreCount = 1u;
    si.pSignalSemaphores = &ctx->doneSem[slot];

    vkResetFences(ctx->dev, 1, &ctx->fence[slot]);
    if (ctx->lockFn) ctx->lockFn(ctx->lockUser);
    const VkResult res = vkQueueSubmit(ctx->queue, 1, &si, ctx->fence[slot]);
    if (ctx->unlockFn) ctx->unlockFn(ctx->lockUser);
    if (res != VK_SUCCESS) {
        SetSdkError("WarpPulse_SubmitVkAsync: vkQueueSubmit failed");
        return 0u;
    }
    ctx->slotSubmitted[slot] = true;
    *ioWaitAndSignalSemaphore = ctx->doneSem[slot];
    return 1u;
}

void WarpPulse_DestroyVk(WarpPulseHandle handle) {
    if (!handle) return;
    auto* ctx = reinterpret_cast<VkSdkContext*>(handle);
    if (ctx->dev != VK_NULL_HANDLE) {
        for (int i = 0; i < 2; ++i) {
            if (ctx->slotSubmitted[i] && ctx->fence[i] != VK_NULL_HANDLE) {
                vkWaitForFences(ctx->dev, 1, &ctx->fence[i], VK_TRUE, 5000000000ULL);
            }
        }
        ctx->DestroyImages();
        for (int i = 0; i < 2; ++i) {
            if (ctx->fence[i]) vkDestroyFence(ctx->dev, ctx->fence[i], nullptr);
            if (ctx->doneSem[i]) vkDestroySemaphore(ctx->dev, ctx->doneSem[i], nullptr);
        }
        if (ctx->pool) vkDestroyCommandPool(ctx->dev, ctx->pool, nullptr);
    }
    ctx->backend.reset();
    delete ctx;
}

WarpPulseHandle WarpPulse_CreateD3D12(const WarpPulseD3D12CreateInfo* info) {
    if (!info || !info->device || !info->commandQueue) {
        SetSdkError("WarpPulse_CreateD3D12: null device or commandQueue");
        return nullptr;
    }
    auto ctx = std::make_unique<D3D12SdkContext>();
    ctx->dev = static_cast<ID3D12Device*>(info->device);
    ctx->queue = static_cast<ID3D12CommandQueue*>(info->commandQueue);
    const std::string shaderDir = ResolveShaderDir(info->shaderDir);
    ctx->backend = std::make_unique<warppulse::wrapper::D3D12WarpPulseBackend>(
        ctx->dev, ctx->queue, shaderDir);
    if (!ctx->backend->isAvailable()) {
        g_sdkLastError = ctx->backend->lastError();
        return nullptr;
    }
    return reinterpret_cast<WarpPulseHandle>(ctx.release());
}

uint32_t WarpPulse_RecordD3D12(
    WarpPulseHandle handle, void* d3d12CmdList, const WarpPulseD3D12FrameInfo* frame) {
    if (!handle || !d3d12CmdList || !frame || !frame->swapchainResource ||
        frame->width == 0 || frame->height == 0) {
        SetSdkError("WarpPulse_RecordD3D12: invalid argument");
        return 0u;
    }
    auto* ctx = reinterpret_cast<D3D12SdkContext*>(handle);
    auto* cmd = static_cast<ID3D12GraphicsCommandList*>(d3d12CmdList);
    auto* scRes = static_cast<ID3D12Resource*>(frame->swapchainResource);
    const auto scDesc = scRes->GetDesc();
    const auto scState = static_cast<D3D12_RESOURCE_STATES>(frame->swapchainState);
    const bool directUav = (frame->swapchainHasUav != 0u);
    const DXGI_FORMAT hudFmt = directUav ? StripSrgbDxgi(scDesc.Format) : scDesc.Format;

    if (!ctx->EnsureResources(frame->width, frame->height, hudFmt, !directUav)) {
        return 0u;
    }

    auto makeBarrier = [](ID3D12Resource* r, D3D12_RESOURCE_STATES before, D3D12_RESOURCE_STATES after) {
        D3D12_RESOURCE_BARRIER rb{};
        rb.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
        rb.Transition.pResource = r;
        rb.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
        rb.Transition.StateBefore = before;
        rb.Transition.StateAfter = after;
        return rb;
    };

    if (!frame->depthResource && !ctx->depInitialized) {
        D3D12_TEXTURE_COPY_LOCATION dst{};
        dst.pResource = ctx->dep1x1.Get();
        dst.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
        D3D12_TEXTURE_COPY_LOCATION src{};
        src.pResource = ctx->depUpload.Get();
        src.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
        src.PlacedFootprint.Footprint.Format = DXGI_FORMAT_R32_FLOAT;
        src.PlacedFootprint.Footprint.Width = 1;
        src.PlacedFootprint.Footprint.Height = 1;
        src.PlacedFootprint.Footprint.Depth = 1;
        src.PlacedFootprint.Footprint.RowPitch = 256;
        cmd->CopyTextureRegion(&dst, 0, 0, 0, &src, nullptr);
        auto b = makeBarrier(ctx->dep1x1.Get(),
                             D3D12_RESOURCE_STATE_COPY_DEST,
                             D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
        cmd->ResourceBarrier(1, &b);
        ctx->depInitialized = true;
    }

    D3D12_RESOURCE_BARRIER pre[2]{
        makeBarrier(scRes, scState, D3D12_RESOURCE_STATE_COPY_SOURCE),
        makeBarrier(ctx->hudCopy.Get(),
                    D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_COPY_DEST),
    };
    cmd->ResourceBarrier(1, &pre[0]);
    cmd->CopyResource(ctx->hudCopy.Get(), scRes);

    D3D12_RESOURCE_BARRIER toCompute[2]{
        makeBarrier(ctx->hudCopy.Get(),
                    D3D12_RESOURCE_STATE_COPY_DEST,
                    D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE),
        makeBarrier(scRes,
                    D3D12_RESOURCE_STATE_COPY_SOURCE,
                    directUav ? D3D12_RESOURCE_STATE_UNORDERED_ACCESS : D3D12_RESOURCE_STATE_COPY_DEST),
    };
    cmd->ResourceBarrier(2, toCompute);

    const auto consts = BuildWarpConstants(
        frame->width, frame->height,
        frame->depthResource != nullptr,
        frame->uiResource != nullptr,
        frame->motionVectorsResource != nullptr,
        frame->noWarpMaskResource != nullptr,
        frame->flags,
        frame->deltaYawDeg, frame->deltaPitchDeg, frame->deltaRollDeg,
        frame->camRelMatrix, frame->inpaintRadius, frame->frameId);

    warppulse::wrapper::D3D12NativeResourceBindings binds{};
    binds.hudless = ctx->hudCopy.Get();
    binds.depth = frame->depthResource ? static_cast<ID3D12Resource*>(frame->depthResource) : ctx->dep1x1.Get();
    binds.ui = static_cast<ID3D12Resource*>(frame->uiResource);
    binds.motionVecs = static_cast<ID3D12Resource*>(frame->motionVectorsResource);
    binds.noWarpMask = static_cast<ID3D12Resource*>(frame->noWarpMaskResource);
    binds.output = directUav ? scRes : ctx->outCopy.Get();
    binds.scatterW = frame->width;
    binds.scatterH = frame->height;

    const warppulse::warp_ref::Grid2D scatterGrid =
        warppulse::warp_ref::ComputeScatterGrid(frame->width, frame->height);
    const warppulse::warp_ref::Grid2D outGrid =
        warppulse::warp_ref::ComputeOutputGrid(frame->width, frame->height);
    bool ok = false;
    if (frame->quality == WARPPULSE_QUALITY_SCATTER) {
        if (ctx->backend->EnsureScatterBuffer(frame->width, frame->height)) {
            ok = ctx->backend->RecordDispatch(
                cmd, warppulse::wrapper::WarpPass::Pass0_DepthScatter, scatterGrid, consts, binds, false);
            if (ok) {
                ctx->backend->RecordScatterBarrier(cmd);
                ok = ctx->backend->RecordDispatch(
                    cmd, warppulse::wrapper::WarpPass::Pass1_GatherInpaintComposite, outGrid, consts, binds, false);
            }
        }
    } else if (frame->quality == WARPPULSE_QUALITY_PASSTHROUGH) {
        ok = ctx->backend->RecordDispatch(
            cmd, warppulse::wrapper::WarpPass::Pass2_PassthroughComposite, outGrid, consts, binds, false);
    } else {
        ok = ctx->backend->RecordDispatch(
            cmd, warppulse::wrapper::WarpPass::Pass3_FastSingleGather, outGrid, consts, binds, false);
    }

    if (directUav) {
        D3D12_RESOURCE_BARRIER post[2]{
            makeBarrier(scRes, D3D12_RESOURCE_STATE_UNORDERED_ACCESS, scState),
            makeBarrier(ctx->hudCopy.Get(),
                        D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE,
                        D3D12_RESOURCE_STATE_COPY_DEST),
        };
        cmd->ResourceBarrier(2, post);
    } else {
        auto toSrc = makeBarrier(ctx->outCopy.Get(),
                                 D3D12_RESOURCE_STATE_UNORDERED_ACCESS,
                                 D3D12_RESOURCE_STATE_COPY_SOURCE);
        cmd->ResourceBarrier(1, &toSrc);
        cmd->CopyResource(scRes, ctx->outCopy.Get());
        D3D12_RESOURCE_BARRIER post[3]{
            makeBarrier(ctx->outCopy.Get(),
                        D3D12_RESOURCE_STATE_COPY_SOURCE,
                        D3D12_RESOURCE_STATE_UNORDERED_ACCESS),
            makeBarrier(scRes, D3D12_RESOURCE_STATE_COPY_DEST, scState),
            makeBarrier(ctx->hudCopy.Get(),
                        D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE,
                        D3D12_RESOURCE_STATE_COPY_DEST),
        };
        cmd->ResourceBarrier(3, post);
    }
    return ok ? 1u : 0u;
}

void WarpPulse_DestroyD3D12(WarpPulseHandle handle) {
    if (!handle) return;
    auto* ctx = reinterpret_cast<D3D12SdkContext*>(handle);
    ctx->backend.reset();
    delete ctx;
}

}
