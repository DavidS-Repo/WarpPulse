#include <cstdint>
#include "warppulse_predict_plugin.h"
#include "warppulse_predict_stubs.h"
namespace sl::predict {
int32_t Predict_SetSleepFence(void* ,
 void* sleepFence,
 uint32_t sleepFenceValue,
 void* sleepFenceOwner) {
 PredictContext* core = gCore;
 core->sleepFenceOwner = sleepFenceOwner;
 core->sleepFence = sleepFence;
 core->sleepFenceValue = sleepFenceValue;
 return 0;
}
Result Predict_GetFrameSimTimeDeltaUs(uint32_t frameId, int64_t* outDeltaUs) {
 PredictContext* core = gCore;
 if (frameId < 2u) {
 return Result::eErrorInvalidIntegration;
 }
 const int lockErr = MtxLock(&core->simStartMutex);
 if (lockErr != 0) {
 ThrowCError(lockErr);
 }
 Result rc = Result::eErrorInvalidIntegration;
 const SimStartTimestampEntry& cur =
 core->simStartRing[static_cast<size_t>(frameId) % kSimStartRingSize];
 if (cur.frameId == frameId) {
 const SimStartTimestampEntry& prev =
 core->simStartRing[static_cast<size_t>(frameId - 1u) % kSimStartRingSize];
 if (prev.frameId == frameId - 1u) {
 *outDeltaUs = (cur.timestampNs - prev.timestampNs) / 1000LL;
 rc = Result::eOk;
 }
 }
 MtxUnlock(&core->simStartMutex);
 return rc;
}
int32_t Predict_RegisterCameraDataCallback(PFunCameraDataCallback callback) {
 PredictContext* core = gCore;
 const int lockErr = MtxLock(&core->cameraCallbackMutex);
 if (lockErr != 0) {
 ThrowCError(lockErr);
 }
 core->cameraDataCallback = callback;
 MtxUnlock(&core->cameraCallbackMutex);
 return 0;
}
}
