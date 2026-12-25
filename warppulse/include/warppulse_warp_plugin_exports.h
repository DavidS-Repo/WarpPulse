#pragma once
#include <cstdint>
#if defined(_WIN32) && defined(WP_WARPPULSE_DLL_EXPORTS)
#define WP_WARPPULSE_API __declspec(dllexport)
#else
#define WP_WARPPULSE_API
#endif
#ifdef __cplusplus
extern "C" {
#endif
WP_WARPPULSE_API void* wpGetPluginFunction(const char* functionName);
WP_WARPPULSE_API uint32_t WarpPulse_Warp_InitContext(
 void* predictGetSharedDataFn,
 void* wpEvalCallback,
 void* wpFeatureHandle);
WP_WARPPULSE_API int32_t WarpPulse_Warp_Evaluate(
 void* cmdList,
 uint32_t frameId);
WP_WARPPULSE_API void WarpPulse_Warp_GetStats(
 int32_t* outPclMarkers,
 int32_t* outFenceWaits,
 int32_t* outWpEvals,
 uint32_t* outHasPredictHandshake);
WP_WARPPULSE_API void WarpPulse_Warp_ShutdownContext(void);
#ifdef __cplusplus
}
#endif
