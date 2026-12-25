#pragma once
#include <cstdint>
#include "warppulse_predict_types.h"
namespace sl::predict {
void* wpGetPluginFunction(const char* functionName);
bool slOnPluginLoad(IParameters* params, const char* loaderJSON, const char** pluginJSON);
bool slOnPluginStartup(const char* jsonConfig, void* device);
void slOnPluginShutdown();
Result slSetData(const BaseStructure* inputs, void* cmdList);
Result wpGetData(void* cmdList, BaseStructure* outputs, void* params);
Result slPredictGetState(PredictState* state);
Result slPredictSetMarker(uint32_t marker, IFrameToken* frameToken);
Result slPredictSleep(IFrameToken* frameToken);
Result slPredictSetOptions(const PredictOptions* options);
Result slPredictSetCameraData(void* cmdList, IFrameToken* frameToken,
 const PredictCameraData* cameraData);
Result slPredictGetPredictedCameraData(void* cmdList, IFrameToken* frameToken,
 PredictPredictedCameraData* outData);
int32_t Predict_GetInternalSharedData(PredictInternalSharedData* data);
void Predict_MatrixMultiply4x4(float out[16], const float a[16], const float b[16]);
int32_t Predict_ExtrapolateCameraData(const PredictCameraData* curCamera,
 const Float4x4* prevWorldToView,
 uint32_t frameId,
 PredictPredictedCameraData* outPredicted);
void CameraRing_Insert(CameraRingBuffer<PredictCameraData>* ring,
 uint32_t frameId,
 const PredictCameraData* data);
void PredictedCameraRing_Insert(CameraRingBuffer<PredictPredictedCameraData>* ring,
 uint32_t frameId,
 const PredictPredictedCameraData* data);
PredictedCameraLookupResult PredictedCameraRing_Get(
 CameraRingBuffer<PredictPredictedCameraData>* ring,
 uint32_t frameId);
CameraLookupResult CameraRing_Get(
 CameraRingBuffer<PredictCameraData>* ring,
 uint32_t frameId);
Result slPredictGetCameraDataInternal(void* unused,
 uint32_t frameId,
 PredictCameraData* outData);
int32_t Predict_SetSleepFence(void* unused,
 void* sleepFence,
 uint32_t sleepFenceValue,
 void* sleepFenceOwner);
Result Predict_GetFrameSimTimeDeltaUs(uint32_t frameId,
 int64_t* outDeltaUs);
int32_t Predict_RegisterCameraDataCallback(PFunCameraDataCallback callback);
}
