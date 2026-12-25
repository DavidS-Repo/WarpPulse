#include <cstdint>
#include <new>
#include "warppulse_types.h"
#include "warppulse_params.h"
#include "warppulse_registry.h"
namespace warppulse::wp {
uint32_t WPWarpPulse_DisposeFeatureState(WPWarpPulseCore* core,
 WarpPulseFeatureEntry* entry);
uint32_t WPWarpPulse_ReleaseFeature(WPWarpPulseCore* core,
 const FeatureRegistryKey* key) {
 const uint32_t counter = key->counter;
 const uint32_t featureId = key->featureId;
 WarpPulseFeatureEntry* sentinel =
 reinterpret_cast<WarpPulseFeatureEntry*>(core->listSentinel);
 BucketHeader* buckets = reinterpret_cast<BucketHeader*>(core->bucketVecBegin);
 const uint32_t hash = FeatureRegistryHash(*key);
 const uint64_t bucketIdx = static_cast<uint64_t>(hash) & core->bucketMask;
 WarpPulseFeatureEntry* node =
 reinterpret_cast<WarpPulseFeatureEntry*>(buckets[bucketIdx].field08);
 WarpPulseFeatureEntry* found = nullptr;
 if (node != sentinel) {
 for (;;) {
 if (node->featureId == featureId && node->appInstanceId == counter) {
 found = node;
 break;
 }
 if (reinterpret_cast<uint64_t>(node) == buckets[bucketIdx].field00) {
 break;
 }
 node = reinterpret_cast<WarpPulseFeatureEntry*>(node->listLinkB);
 }
 }
 if (found == nullptr) {
 found = sentinel;
 }
 if (found == sentinel) {
 return static_cast<uint32_t>(WPResult::kResultFail04);
 }
 WPWarpPulse_DisposeFeatureState(core, found);
 const FeatureRegistryKey entryKey = {found->appInstanceId, found->featureId};
 const uint64_t entryBucketIdx =
 static_cast<uint64_t>(FeatureRegistryHash(entryKey)) & core->bucketMask;
 BucketHeader* bucket = &buckets[entryBucketIdx];
 const uint64_t nodeAddr = reinterpret_cast<uint64_t>(found);
 if (bucket->field08 == nodeAddr) {
 if (bucket->field00 == nodeAddr) {
 bucket->field00 = reinterpret_cast<uint64_t>(sentinel);
 bucket->field08 = reinterpret_cast<uint64_t>(sentinel);
 } else {
 bucket->field08 = found->listLinkB;
 }
 } else if (bucket->field00 == nodeAddr) {
 bucket->field00 = found->listLinkA;
 }
 WarpPulseFeatureEntry* prevNode =
 reinterpret_cast<WarpPulseFeatureEntry*>(found->listLinkA);
 WarpPulseFeatureEntry* nextNode =
 reinterpret_cast<WarpPulseFeatureEntry*>(found->listLinkB);
 prevNode->listLinkB = found->listLinkB;
 nextNode->listLinkA = found->listLinkA;
 core->liveCount -= 1;
 operator delete(found);
 return 1;
}
}
