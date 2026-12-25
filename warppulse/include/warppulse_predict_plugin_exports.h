#pragma once
#include <cstdint>
#if defined(_WIN32) && defined(WP_PREDICT_DLL_EXPORTS)
#define WP_PREDICT_API __declspec(dllexport)
#else
#define WP_PREDICT_API
#endif
#ifdef __cplusplus
extern "C" {
#endif
WP_PREDICT_API void* wpGetPluginFunction(const char* functionName);
WP_PREDICT_API uint32_t WarpPulse_Predict_InitContext(void);
WP_PREDICT_API int32_t WarpPulse_Predict_GetInternalSharedData(void* outSharedData);
WP_PREDICT_API int32_t WarpPulse_Predict_PushCameraAndPredict(
 uint32_t frameId,
 const float curWorldToView[16],
 const float curViewToClip[16],
 const float prevWorldToView[16],
 float outPredictedWorldToView[16]);
WP_PREDICT_API void WarpPulse_Predict_ShutdownContext(void);
#ifdef __cplusplus
}
#endif
