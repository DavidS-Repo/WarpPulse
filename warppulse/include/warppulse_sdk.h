#pragma once

#include <stdint.h>
#include <stddef.h>
#include <math.h>

#if defined(_WIN32) && defined(WARPPULSE_DLL_EXPORTS)
#define WARPPULSE_SDK_API __declspec(dllexport)
#else
#define WARPPULSE_SDK_API
#endif

#ifdef __cplusplus
extern "C" {
#endif

typedef struct WarpPulseContext* WarpPulseHandle;
typedef void (*WarpPulseQueueLockFn)(void* userData);

enum WarpPulseQuality {
    WARPPULSE_QUALITY_FAST        = 0,
    WARPPULSE_QUALITY_SCATTER     = 1,
    WARPPULSE_QUALITY_PASSTHROUGH = 2
};

enum WarpPulseFrameFlags {
    WARPPULSE_FLAG_DEPTH_INVERTED  = 1u << 0,
    WARPPULSE_FLAG_PREMULTIPLIED_UI = 1u << 1,
    WARPPULSE_FLAG_USE_MATRIX4X4   = 1u << 2
};

typedef struct WarpPulseVkCreateInfo {
    uint32_t             structSize;
    void*                physicalDevice;
    void*                device;
    void*                queue;
    uint32_t             queueFamilyIndex;
    const char*          shaderDir;
    WarpPulseQueueLockFn queueLockFn;
    WarpPulseQueueLockFn queueUnlockFn;
    void*                queueLockUser;
} WarpPulseVkCreateInfo;

typedef struct WarpPulseVkFrameInfo {
    uint32_t structSize;
    void*    swapchainImage;
    void*    swapchainView;
    uint32_t swapchainFormat;
    uint32_t swapchainLayout;
    uint32_t width;
    uint32_t height;
    void*    depthView;
    void*    uiView;
    void*    motionVectorsView;
    void*    noWarpMaskView;
    uint32_t quality;
    uint32_t flags;
    float    deltaYawDeg;
    float    deltaPitchDeg;
    float    deltaRollDeg;
    float    camRelMatrix[16];
    float    inpaintRadius;
    uint32_t frameId;
} WarpPulseVkFrameInfo;

typedef struct WarpPulseD3D12CreateInfo {
    uint32_t    structSize;
    void*       device;
    void*       commandQueue;
    const char* shaderDir;
} WarpPulseD3D12CreateInfo;

typedef struct WarpPulseD3D12FrameInfo {
    uint32_t structSize;
    void*    swapchainResource;
    uint32_t swapchainState;
    uint32_t swapchainHasUav;
    uint32_t width;
    uint32_t height;
    void*    depthResource;
    void*    uiResource;
    void*    motionVectorsResource;
    void*    noWarpMaskResource;
    uint32_t quality;
    uint32_t flags;
    float    deltaYawDeg;
    float    deltaPitchDeg;
    float    deltaRollDeg;
    float    camRelMatrix[16];
    float    inpaintRadius;
    uint32_t frameId;
} WarpPulseD3D12FrameInfo;

WARPPULSE_SDK_API WarpPulseHandle WarpPulse_CreateVk(const WarpPulseVkCreateInfo* info);
WARPPULSE_SDK_API uint32_t WarpPulse_RecordVk(
    WarpPulseHandle ctx, void* vkCommandBuffer, const WarpPulseVkFrameInfo* frame);
WARPPULSE_SDK_API uint32_t WarpPulse_SubmitVkAsync(
    WarpPulseHandle ctx, const WarpPulseVkFrameInfo* frame,
    uint32_t frameSlot, void** ioWaitAndSignalSemaphore);
WARPPULSE_SDK_API void WarpPulse_DestroyVk(WarpPulseHandle ctx);

WARPPULSE_SDK_API WarpPulseHandle WarpPulse_CreateD3D12(const WarpPulseD3D12CreateInfo* info);
WARPPULSE_SDK_API uint32_t WarpPulse_RecordD3D12(
    WarpPulseHandle ctx, void* d3d12CmdList, const WarpPulseD3D12FrameInfo* frame);
WARPPULSE_SDK_API void WarpPulse_DestroyD3D12(WarpPulseHandle ctx);

WARPPULSE_SDK_API const char* WarpPulse_SdkGetLastError(void);

#ifdef __cplusplus
}
#endif

#if defined(WARPPULSE_SDK_DYNAMIC) && defined(_WIN32)
#include <windows.h>

typedef struct WarpPulseSdkApi {
    HMODULE module;
    WarpPulseHandle (*CreateVk)(const WarpPulseVkCreateInfo*);
    uint32_t (*RecordVk)(WarpPulseHandle, void*, const WarpPulseVkFrameInfo*);
    uint32_t (*SubmitVkAsync)(WarpPulseHandle, const WarpPulseVkFrameInfo*, uint32_t, void**);
    void (*DestroyVk)(WarpPulseHandle);
    WarpPulseHandle (*CreateD3D12)(const WarpPulseD3D12CreateInfo*);
    uint32_t (*RecordD3D12)(WarpPulseHandle, void*, const WarpPulseD3D12FrameInfo*);
    void (*DestroyD3D12)(WarpPulseHandle);
    const char* (*GetLastError)(void);
} WarpPulseSdkApi;

static inline int WarpPulse_LoadSdk(const char* dllPathOrNull, WarpPulseSdkApi* out) {
    char buf[MAX_PATH];
    const char* path = dllPathOrNull;
    HMODULE mod;
    if (!out) return 0;
    out->module = NULL;
    if (!path || !*path) {
        if (GetModuleFileNameA(NULL, buf, MAX_PATH) == 0) return 0;
        {
            char* s = buf;
            char* last = NULL;
            while (*s) { if (*s == '\\' || *s == '/') last = s; ++s; }
            if (last) {
                const char* fn = "warppulse.dll";
                char* d = last + 1;
                while ((*d++ = *fn++) != '\0') {}
                path = buf;
            } else {
                path = "warppulse.dll";
            }
        }
    }
    mod = LoadLibraryA(path);
    if (!mod) return 0;
    out->module        = mod;
    out->CreateVk      = (WarpPulseHandle (*)(const WarpPulseVkCreateInfo*))GetProcAddress(mod, "WarpPulse_CreateVk");
    out->RecordVk      = (uint32_t (*)(WarpPulseHandle, void*, const WarpPulseVkFrameInfo*))GetProcAddress(mod, "WarpPulse_RecordVk");
    out->SubmitVkAsync = (uint32_t (*)(WarpPulseHandle, const WarpPulseVkFrameInfo*, uint32_t, void**))GetProcAddress(mod, "WarpPulse_SubmitVkAsync");
    out->DestroyVk     = (void (*)(WarpPulseHandle))GetProcAddress(mod, "WarpPulse_DestroyVk");
    out->CreateD3D12   = (WarpPulseHandle (*)(const WarpPulseD3D12CreateInfo*))GetProcAddress(mod, "WarpPulse_CreateD3D12");
    out->RecordD3D12   = (uint32_t (*)(WarpPulseHandle, void*, const WarpPulseD3D12FrameInfo*))GetProcAddress(mod, "WarpPulse_RecordD3D12");
    out->DestroyD3D12  = (void (*)(WarpPulseHandle))GetProcAddress(mod, "WarpPulse_DestroyD3D12");
    out->GetLastError  = (const char* (*)(void))GetProcAddress(mod, "WarpPulse_SdkGetLastError");
    if (!out->CreateVk || !out->RecordVk || !out->SubmitVkAsync || !out->DestroyVk) {
        FreeLibrary(mod);
        out->module = NULL;
        return 0;
    }
    return 1;
}

static inline void WarpPulse_UnloadSdk(WarpPulseSdkApi* api) {
    if (api && api->module) {
        FreeLibrary(api->module);
        api->module = NULL;
    }
}
#endif
