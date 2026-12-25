#include <cstdint>
#include "warppulse_predict_plugin.h"
#include "warppulse_predict_stubs.h"
namespace sl::predict {
Result slPredictSetCameraData(void* ,
 IFrameToken* frameToken,
 const PredictCameraData* cameraData) {
 PredictContext* core = gCore;
 const uint32_t frameId = frameToken->getFrameIndex();
 core->compute->setPredictMarker(0x11u, frameId);
 if (core->setPclStatsMarker != nullptr) {
 core->setPclStatsMarker(0x11u, frameId);
 }
 if (core->predictedCameraRequested != 0u && frameId != 0u) {
 PredictPredictedCameraData predicted{};
 predicted.base.next = nullptr;
 predicted.base.structType = kPredictPredictedCameraDataGuid;
 predicted.base.structVersion = 1u;
 Predict_ExtrapolateCameraData(cameraData, &core->lastWorldToView, frameId, &predicted);
 PredictedCameraRing_Insert(&core->predictedCameraRing, frameId, &predicted);
 }
 CameraRing_Insert(&core->cameraRing, frameId, cameraData);
 core->lastWorldToView = cameraData->worldToView;
 core->lastViewToClip = cameraData->viewToClip;
 const int lockErr = MtxLock(&core->cameraCallbackMutex);
 if (lockErr != 0) {
 ThrowCError(lockErr);
 }
 if (core->cameraDataCallback != nullptr) {
 core->cameraDataCallback(frameId, cameraData);
 }
 MtxUnlock(&core->cameraCallbackMutex);
 return Result::eOk;
}
}
