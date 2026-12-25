#include <cstdint>
#include "warppulse_predict_plugin.h"
#include "warppulse_predict_stubs.h"
namespace sl::predict {
namespace {
constexpr const char kSourceFile[] =
 "C:\\JF141tB-J\\0\\warplink\\sdk\\source\\plugins\\wp.predict\\predictEntry.cpp";
constexpr const char kFuncName[] = "insertCameraData";
}
void CameraRing_Insert(CameraRingBuffer<PredictCameraData>* ring,
 uint32_t frameId,
 const PredictCameraData* data) {
 const int lockErr = MtxLock(&ring->mtx);
 if (lockErr != 0) {
 ThrowCError(lockErr);
 }
 if (frameId != 0u) {
 const size_t idx = static_cast<size_t>(frameId) % kCameraRingSize;
 const size_t count = static_cast<size_t>(ring->last - ring->first);
 if (idx >= count) {
 MtxUnlock(&ring->mtx);
 InvalidParameterNoInfo();
 }
 CameraRingEntry<PredictCameraData>* slot = &ring->first[idx];
 if (slot->frameId == frameId) {
 SlLogEmit(ConsoleForeground::eYellow, kSourceFile, 0x61u, kFuncName,
 LogType::eWarn, 1u,
 "Camera data for frame %d already set!", frameId);
 } else {
 if (ring->lastFrameId + 1u != frameId) {
 SlLogEmit(ConsoleForeground::eYellow, kSourceFile, 0x66u, kFuncName,
 LogType::eWarn, 1u,
 "Out of order camera data detected! last: %d, pushing: %d",
 ring->lastFrameId, frameId);
 }
 slot->frameId = frameId;
 slot->data = *data;
 ring->lastFrameId = frameId;
 CndSignal(&ring->cnd);
 }
 }
 MtxUnlock(&ring->mtx);
}
}
