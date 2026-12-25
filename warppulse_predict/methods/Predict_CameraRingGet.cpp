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
CameraLookupResult CameraRing_Get(CameraRingBuffer<PredictCameraData>* ring,
 uint32_t frameId) {
 CameraLookupResult out{};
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
 const CameraRingEntry<PredictCameraData>* slot = &ring->first[idx];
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
