#include <cstdint>
#include <stdexcept>
#include "warppulse_types.h"
#include "warppulse_registry.h"
namespace warppulse::wp {
void VectorAssignFill(uint64_t** controlBlock, uint64_t count, uint64_t fillValue);
[[noreturn]] static void ThrowInvalidHashBucketCount() {
 throw std::length_error("invalid hash bucket count");
}
void FeatureRegistry_Grow(WPWarpPulseCore* core, uint64_t requestedCount) {
 WarpPulseFeatureEntry* sentinel =
 reinterpret_cast<WarpPulseFeatureEntry*>(core->listSentinel);
 uint32_t bitPos = 0x3f;
 while ((0x0FFFFFFFFFFFFFFFull >> bitPos) == 0) {
 --bitPos;
 }
 if ((1ULL << (static_cast<uint8_t>(bitPos) & 0x3f)) < requestedCount) {
 ThrowInvalidHashBucketCount();
 }
 uint64_t scan = (requestedCount - 1) | 1;
 uint32_t scanPos = 0x3f;
 if (scan != 0) {
 while ((scan >> scanPos) == 0) {
 --scanPos;
 }
 }
 const uint64_t newCount =
 1ULL << ((static_cast<int8_t>(scanPos) + 1) & 0x3f);
 VectorAssignFill(reinterpret_cast<uint64_t**>(&core->bucketVecBegin),
 newCount * 2, reinterpret_cast<uint64_t>(sentinel));
 core->bucketCount = newCount;
 core->bucketMask = newCount - 1;
 BucketHeader* buckets = reinterpret_cast<BucketHeader*>(core->bucketVecBegin);
 WarpPulseFeatureEntry* node =
 reinterpret_cast<WarpPulseFeatureEntry*>(sentinel->listLinkA);
 uint32_t featureId = 0;
 uint32_t counter = 0;
 WarpPulseFeatureEntry* prev = nullptr;
 BucketHeader* hdr = nullptr;
joined:
 for (;;) {
 for (;;) {
 if (node == sentinel) {
 return;
 }
 featureId = node->featureId;
 counter = node->appInstanceId;
 prev = reinterpret_cast<WarpPulseFeatureEntry*>(node->listLinkA);
 const uint64_t bucketIdx =
 static_cast<uint64_t>(static_cast<uint32_t>(
 featureId * 0x100u + counter)) & core->bucketMask;
 hdr = &buckets[bucketIdx];
 if (hdr->field00 != reinterpret_cast<uint64_t>(sentinel)) {
 break;
 }
 hdr->field00 = reinterpret_cast<uint64_t>(node);
 hdr->field08 = reinterpret_cast<uint64_t>(node);
 node = prev;
 }
 WarpPulseFeatureEntry* walk =
 reinterpret_cast<WarpPulseFeatureEntry*>(hdr->field08);
 if (walk->featureId != featureId ||
 walk->appInstanceId != counter) {
 for (;;) {
 if (reinterpret_cast<uint64_t>(walk) == hdr->field00) {
 WarpPulseFeatureEntry* next =
 reinterpret_cast<WarpPulseFeatureEntry*>(node->listLinkB);
 next->listLinkA = node->listLinkA;
 WarpPulseFeatureEntry* puVar7 =
 reinterpret_cast<WarpPulseFeatureEntry*>(prev->listLinkB);
 puVar7->listLinkA = reinterpret_cast<uint64_t>(walk);
 WarpPulseFeatureEntry* puVar8 =
 reinterpret_cast<WarpPulseFeatureEntry*>(walk->listLinkB);
 puVar8->listLinkA = reinterpret_cast<uint64_t>(node);
 walk->listLinkB = reinterpret_cast<uint64_t>(puVar7);
 prev->listLinkB = reinterpret_cast<uint64_t>(next);
 node->listLinkB = reinterpret_cast<uint64_t>(puVar8);
 hdr->field00 = reinterpret_cast<uint64_t>(node);
 node = prev;
 goto joined;
 }
 walk = reinterpret_cast<WarpPulseFeatureEntry*>(walk->listLinkB);
 if (walk->featureId == featureId &&
 walk->appInstanceId == counter) {
 WarpPulseFeatureEntry* lVar11 =
 reinterpret_cast<WarpPulseFeatureEntry*>(walk->listLinkA);
 WarpPulseFeatureEntry* nodeNext =
 reinterpret_cast<WarpPulseFeatureEntry*>(node->listLinkB);
 nodeNext->listLinkA = node->listLinkA;
 WarpPulseFeatureEntry* puVar6 =
 reinterpret_cast<WarpPulseFeatureEntry*>(
 reinterpret_cast<WarpPulseFeatureEntry*>(node->listLinkA)
 ->listLinkB);
 puVar6->listLinkA = reinterpret_cast<uint64_t>(lVar11);
 WarpPulseFeatureEntry* puVar12 =
 reinterpret_cast<WarpPulseFeatureEntry*>(lVar11->listLinkB);
 puVar12->listLinkA = reinterpret_cast<uint64_t>(node);
 lVar11->listLinkB = reinterpret_cast<uint64_t>(puVar6);
 reinterpret_cast<WarpPulseFeatureEntry*>(node->listLinkA)
 ->listLinkB = reinterpret_cast<uint64_t>(nodeNext);
 node->listLinkB = reinterpret_cast<uint64_t>(puVar12);
 node = prev;
 break;
 }
 }
 } else {
 WarpPulseFeatureEntry* matchedPrev =
 reinterpret_cast<WarpPulseFeatureEntry*>(walk->listLinkA);
 if (matchedPrev != node) {
 WarpPulseFeatureEntry* next =
 reinterpret_cast<WarpPulseFeatureEntry*>(node->listLinkB);
 next->listLinkA = node->listLinkA;
 WarpPulseFeatureEntry* puVar7 =
 reinterpret_cast<WarpPulseFeatureEntry*>(
 reinterpret_cast<WarpPulseFeatureEntry*>(node->listLinkA)
 ->listLinkB);
 puVar7->listLinkA = reinterpret_cast<uint64_t>(matchedPrev);
 WarpPulseFeatureEntry* puVar8 =
 reinterpret_cast<WarpPulseFeatureEntry*>(matchedPrev->listLinkB);
 puVar8->listLinkA = reinterpret_cast<uint64_t>(node);
 matchedPrev->listLinkB = reinterpret_cast<uint64_t>(puVar7);
 reinterpret_cast<WarpPulseFeatureEntry*>(node->listLinkA)
 ->listLinkB = reinterpret_cast<uint64_t>(next);
 node->listLinkB = reinterpret_cast<uint64_t>(puVar8);
 }
 hdr->field08 = reinterpret_cast<uint64_t>(node);
 node = prev;
 }
 }
}
}
