#include <cstdint>
#include "warppulse_predict_plugin.h"
#include "warppulse_predict_stubs.h"
namespace sl::predict {
Result slPredictSetMarker(uint32_t marker, IFrameToken* frameToken) {
 PredictContext* core = gCore;
 if (marker == 0u ) {
 const int lockErr = MtxLock(&core->simStartMutex);
 if (lockErr != 0) {
 ThrowCError(lockErr);
 }
 const int64_t freq = QueryPerfFrequency();
 const int64_t ctr = QueryPerfCounter();
 const int64_t nowNs = (freq == 10000000LL)
 ? (ctr * 100LL)
 : (((ctr % freq) * 1000000000LL) / freq +
 (ctr / freq) * 1000000000LL);
 const uint32_t frameId = frameToken->getFrameIndex();
 const size_t slot = static_cast<size_t>(frameId) % kSimStartRingSize;
 core->simStartRing[slot].frameId = frameId;
 core->simStartRing[slot].timestampNs = nowNs;
 MtxUnlock(&core->simStartMutex);
 } else if (marker == 2u  &&
 core->sleepFenceOwner != nullptr &&
 core->sleepFence != nullptr) {
 const uint32_t targetVal = core->sleepFenceValue;
 if (targetVal != 0u) {
 const uint64_t curVal = core->compute->getFenceValue(core->sleepFence);
 if (curVal < targetVal) {
 core->compute->waitCPUFence(core->sleepFence, targetVal);
 }
 }
 }
 PredictMarkerStruct markerStruct{};
 markerStruct.base.next = (frameToken != nullptr)
 ? frameToken->asBaseStructure()
 : nullptr;
 markerStruct.base.structType = kPredictMarkerGuid;
 markerStruct.base.structVersion = 1u;
 markerStruct.marker = marker;
 return slSetData(&markerStruct.base, nullptr);
}
}
