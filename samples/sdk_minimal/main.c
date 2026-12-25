#include <stdio.h>
#define WARPPULSE_SDK_DYNAMIC
#include "warppulse_sdk.h"

void example_frame_hook(
    void *vkPhysDev, void *vkDevice, void *vkQueue, uint32_t queueFamily,
    void *swapchainImage, void *swapchainStorageView, uint32_t swapchainFormat,
    uint32_t width, uint32_t height, uint32_t frameSlot,
    float deltaYawDeg, void **ioRenderedSemaphore)
{
    static WarpPulseSdkApi wp;
    static WarpPulseHandle ctx;
    if (!wp.module && !WarpPulse_LoadSdk(NULL, &wp)) {
        return;
    }
    if (!ctx) {
        WarpPulseVkCreateInfo ci = {0};
        ci.structSize = sizeof(ci);
        ci.physicalDevice = vkPhysDev;
        ci.device = vkDevice;
        ci.queue = vkQueue;
        ci.queueFamilyIndex = queueFamily;
        ctx = wp.CreateVk(&ci);
        if (!ctx) {
            return;
        }
    }

    WarpPulseVkFrameInfo fi = {0};
    fi.structSize = sizeof(fi);
    fi.swapchainImage = swapchainImage;
    fi.swapchainView = swapchainStorageView;
    fi.swapchainFormat = swapchainFormat;
    fi.width = width;
    fi.height = height;
    fi.quality = WARPPULSE_QUALITY_FAST;
    fi.deltaYawDeg = deltaYawDeg;
    wp.SubmitVkAsync(ctx, &fi, frameSlot, ioRenderedSemaphore);
}

int main(int argc, char **argv)
{
    const char *dllPath = (argc > 1) ? argv[1] : NULL;
    WarpPulseSdkApi wp;
    if (!WarpPulse_LoadSdk(dllPath, &wp)) {
        printf("warppulse.dll not loaded (pass path as argv[1] or place beside exe)\n");
        return 1;
    }
    printf("warppulse.dll loaded OK\n");
    WarpPulse_UnloadSdk(&wp);
    return 0;
}
