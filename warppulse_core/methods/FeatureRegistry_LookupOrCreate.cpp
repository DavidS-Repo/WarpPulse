#include <bit>
#include <cmath>
#include <cstdint>
#include <new>
#include <stdexcept>
#include "warppulse_types.h"
#include "warppulse_registry.h"
namespace warppulse::wp {
WarpPulseFeatureEntry* FeatureState_ctor(WarpPulseFeatureEntry* entry);
void FeatureRegistry_Grow(WPWarpPulseCore* core, uint64_t requestedCount);
[[noreturn]] static void ThrowUnorderedMapTooLong() {
 throw std::length_error("unordered_map/set too long");
}
FeatureLookupResult* FeatureRegistry_LookupOrCreate(WPWarpPulseCore* core,
 FeatureLookupResult* out,
 const FeatureRegistryKey* key) {
 WarpPulseFeatureEntry* sentinel =
 reinterpret_cast<WarpPulseFeatureEntry*>(core->listSentinel);
 BucketHeader* buckets = reinterpret_cast<BucketHeader*>(core->bucketVecBegin);
 const uint32_t hash = FeatureRegistryHash(*key);
 const uint64_t bucketIdx = static_cast<uint64_t>(hash) & core->bucketMask;
 WarpPulseFeatureEntry* walk =
 reinterpret_cast<WarpPulseFeatureEntry*>(buckets[bucketIdx].field08);
 if (walk == sentinel) {
 walk = sentinel;
 } else {
 for (;;) {
 if (key->featureId == walk->featureId &&
 key->counter == walk->appInstanceId) {
 out->entry = walk;
 out->created = 0;
 return out;
 }
 if (reinterpret_cast<uint64_t>(walk) == buckets[bucketIdx].field00) {
 break;
 }
 walk = reinterpret_cast<WarpPulseFeatureEntry*>(walk->listLinkB);
 }
 }
 if (core->liveCount == 0x003F80FE03F80FE0ull) {
 ThrowUnorderedMapTooLong();
 }
 auto* node = reinterpret_cast<WarpPulseFeatureEntry*>(
 operator new(sizeof(WarpPulseFeatureEntry)));
 *reinterpret_cast<uint64_t*>(&node->appInstanceId) =
 *reinterpret_cast<const uint64_t*>(key);
 FeatureState_ctor(node);
 WarpPulseFeatureEntry* anchor = walk;
 const float loadFactor = core->f70;
 const uint64_t bucketCount = core->bucketCount;
 if (loadFactor < static_cast<float>(core->liveCount + 1) /
 static_cast<float>(bucketCount)) {
 float required = std::ceilf(static_cast<float>(core->liveCount + 1) /
 loadFactor);
 constexpr float kSaturationBias = std::bit_cast<float>(0x5F000000u);
 int64_t correction = 0;
 if (kSaturationBias <= required) {
 required -= kSaturationBias;
 if (required < kSaturationBias) {
 correction = INT64_MIN;
 }
 }
 const int64_t converted = static_cast<int64_t>(required) + correction;
 uint64_t requiredClamped = 8;
 const uint64_t convertedU = static_cast<uint64_t>(converted);
 if (8 < convertedU) {
 requiredClamped = convertedU;
 }
 uint64_t newCount = bucketCount;
 if (bucketCount < requiredClamped) {
 if (0x1FFu < bucketCount) {
 newCount = requiredClamped;
 } else {
 newCount = bucketCount * 8;
 if (bucketCount * 8 < requiredClamped) {
 newCount = requiredClamped;
 }
 }
 }
 FeatureRegistry_Grow(core, newCount);
 buckets = reinterpret_cast<BucketHeader*>(core->bucketVecBegin);
 const uint64_t newBucketIdx =
 static_cast<uint64_t>(hash) & core->bucketMask;
 anchor = reinterpret_cast<WarpPulseFeatureEntry*>(buckets[newBucketIdx].field08);
 if (anchor == sentinel) {
 anchor = sentinel;
 } else {
 for (;;) {
 if (node->featureId == anchor->featureId &&
 node->appInstanceId == anchor->appInstanceId) {
 anchor = reinterpret_cast<WarpPulseFeatureEntry*>(
 anchor->listLinkA);
 break;
 }
 if (reinterpret_cast<uint64_t>(anchor) ==
 buckets[newBucketIdx].field00) {
 break;
 }
 anchor = reinterpret_cast<WarpPulseFeatureEntry*>(anchor->listLinkB);
 }
 }
 }
 WarpPulseFeatureEntry* anchorNext =
 reinterpret_cast<WarpPulseFeatureEntry*>(anchor->listLinkB);
 core->liveCount += 1;
 node->listLinkA = reinterpret_cast<uint64_t>(anchor);
 node->listLinkB = reinterpret_cast<uint64_t>(anchorNext);
 anchorNext->listLinkA = reinterpret_cast<uint64_t>(node);
 anchor->listLinkB = reinterpret_cast<uint64_t>(node);
 const uint64_t spliceBucketIdx =
 static_cast<uint64_t>(hash) & core->bucketMask;
 BucketHeader& hdr =
 reinterpret_cast<BucketHeader*>(core->bucketVecBegin)[spliceBucketIdx];
 const uint64_t nodeU = reinterpret_cast<uint64_t>(node);
 if (hdr.field00 == reinterpret_cast<uint64_t>(sentinel)) {
 hdr.field00 = nodeU;
 hdr.field08 = nodeU;
 } else if (hdr.field00 == reinterpret_cast<uint64_t>(anchor)) {
 hdr.field00 = nodeU;
 } else if (hdr.field08 == reinterpret_cast<uint64_t>(anchorNext)) {
 hdr.field08 = nodeU;
 }
 out->entry = node;
 out->created = 1;
 return out;
}
}
