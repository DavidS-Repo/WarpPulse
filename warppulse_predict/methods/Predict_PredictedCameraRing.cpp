#include <cstdint>
#include <limits>
#include "warppulse_predict_plugin.h"
#include "warppulse_predict_stubs.h"
namespace sl::predict {
namespace {
constexpr const char kSourceFile[] =
 "C:\\JF141tB-J\\0\\warplink\\sdk\\source\\plugins\\wp.predict\\predictEntry.cpp";
int64_t NowMonotonicNs() noexcept {
 const int64_t freq = QueryPerfFrequency();
 const int64_t ctr = QueryPerfCounter();
 if (freq == 10000000LL) {
 return ctr * 100LL;
 }
 return ((ctr % freq) * 1000000000LL) / freq + (ctr / freq) * 1000000000LL;
}
}
void PredictedCameraRing_Insert(CameraRingBuffer<PredictPredictedCameraData>* ring,
 uint32_t frameId,
 const PredictPredictedCameraData* data) {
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
 CameraRingEntry<PredictPredictedCameraData>* slot = &ring->first[idx];
 if (slot->frameId == frameId) {
 SlLogEmit(ConsoleForeground::eYellow, kSourceFile, 0x61u, "insertCameraData",
 LogType::eWarn, 1u,
 "Camera data for frame %d already set!", frameId);
 } else {
 if (ring->lastFrameId + 1u != frameId) {
 SlLogEmit(ConsoleForeground::eYellow, kSourceFile, 0x66u, "insertCameraData",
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
PredictedCameraLookupResult PredictedCameraRing_Get(
 CameraRingBuffer<PredictPredictedCameraData>* ring,
 uint32_t frameId) {
 PredictedCameraLookupResult out{};
 while (true) {
 const int lockErr = MtxLock(&ring->mtx);
 if (lockErr != 0) {
 ThrowCError(lockErr);
 }
 const size_t idx = static_cast<size_t>(frameId) % kCameraRingSize;
 const size_t count = static_cast<size_t>(ring->last - ring->first);
 if (idx >= count) {
 MtxUnlock(&ring->mtx);
 InvalidParameterNoInfo();
 }
 const CameraRingEntry<PredictPredictedCameraData>* slot = &ring->first[idx];
 if (slot->frameId == frameId) {
 out.data = slot->data;
 out.valid = 1u;
 MtxUnlock(&ring->mtx);
 return out;
 }
 MtxUnlock(&ring->mtx);
 const int waitLockErr = MtxLock(&ring->mtx);
 if (waitLockErr != 0) {
 ThrowCError(waitLockErr);
 }
 const int64_t waitMs = (frameId < 5u) ? 0LL : 100LL;
 int64_t deadlineNs = NowMonotonicNs();
 if (waitMs != 0LL) {
 if (deadlineNs < std::numeric_limits<int64_t>::max() - waitMs * 1000000LL) {
 deadlineNs += waitMs * 1000000LL;
 } else {
 deadlineNs = std::numeric_limits<int64_t>::max();
 }
 }
 const bool signaled = CndTimedWait(&ring->cnd, &ring->mtx, deadlineNs);
 if (!signaled) {
 if (waitMs != 0LL) {
 SlLogEmit(ConsoleForeground::eYellow, kSourceFile, 0x87u, "getCameraData",
 LogType::eWarn, 1u,
 "Time out trying to get data for frame %d (wait %dms)",
 frameId, static_cast<int32_t>(waitMs));
 }
 out.valid = 0u;
 MtxUnlock(&ring->mtx);
 return out;
 }
 MtxUnlock(&ring->mtx);
 }
}
}
