#pragma once
#include <cstdint>
#if defined(_WIN32) && defined(WARPPULSE_DLL_EXPORTS)
#define WARPPULSE_API __declspec(dllexport)
#else
#define WARPPULSE_API
#endif
#ifdef __cplusplus
extern "C" {
#endif
WARPPULSE_API uint32_t WarpPulse_Init(uint32_t deviceType);
WARPPULSE_API uint32_t WarpPulse_InitWithGpu(uint32_t deviceType,
 const char* shaderDir);
WARPPULSE_API uint32_t WarpPulse_InitExternalD3D12(
 void* d3d12Device, void* d3d12Queue, const char* shaderDir);
WARPPULSE_API uint32_t WarpPulse_InitExternalD3D11(
 void* d3d12Device, void* d3d12Queue,
 void* d3d11Device, void* d3d11Context,
 const char* shaderDir);
WARPPULSE_API uint32_t WarpPulse_InitExternalVulkan(
 void* vkPhysDev, void* vkDevice, void* vkQueue, uint32_t queueFamily, const char* shaderDir);
WARPPULSE_API const char* WarpPulse_GetLastError(void);
WARPPULSE_API void WarpPulse_SetBackend(void* backendPtr);
WARPPULSE_API uint32_t WarpPulse_CreateFeature(uint32_t featureId,
 void* wpParams,
 void** outHandle);
WARPPULSE_API uint32_t WarpPulse_EvaluateFeature(void* cmdList,
 const void* handle,
 void* wpParams,
 const void* resourceBindings);
WARPPULSE_API uint32_t WarpPulse_EvaluateFeatureNative(void* cmdList,
 const void* handle,
 void* wpParams,
 const void* nativeBindings);
WARPPULSE_API uint32_t WarpPulse_ReleaseFeature(const void* handle);
WARPPULSE_API uint32_t WarpPulse_GetFeatureRequirements(uint32_t featureId,
 uint32_t* outMinArch,
 uint32_t* outMinOsBuild);
WARPPULSE_API uint32_t WarpPulse_GetNativeHandles(
 uint32_t* outApiType,
 void** outDevice,
 void** outQueue,
 void** outPhysicalDevice,
 uint32_t* outQueueFamily);
WARPPULSE_API uint32_t WarpPulse_EnsureScatterBuffer(
 uint32_t width, uint32_t height);
WARPPULSE_API uint32_t WarpPulse_RecordDispatchNative(
 void* cmdList, uint32_t pass, uint32_t gridX, uint32_t gridY,
 const void* gpuConstants, const void* nativeBindings);
WARPPULSE_API void WarpPulse_RecordScatterBarrierNative(
 void* cmdList);
WARPPULSE_API uint32_t WarpPulse_WaitForGpu(
 void* cmdBufOrNull);
WARPPULSE_API void WarpPulse_Shutdown(void);
#ifdef __cplusplus
}
#endif
