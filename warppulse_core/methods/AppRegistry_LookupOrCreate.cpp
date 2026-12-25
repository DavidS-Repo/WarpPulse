#include <bit>
#include <cmath>
#include <cstdint>
#include <new>
#include <stdexcept>
#include "warppulse_types.h"
#include "warppulse_registry.h"
namespace warppulse::wp {
void AppRegistry_Grow(RegistryBase* registry, uint64_t requestedCount);
[[noreturn]] static void ThrowUnorderedMapTooLong() {
 throw std::length_error("unordered_map/set too long");
}
AppLookupResult* AppRegistry_LookupOrCreate(RegistryBase* registry,
 AppLookupResult* out,
 const uint8_t* key) {
 AppRegistryEntry* sentinel =
 reinterpret_cast<AppRegistryEntry*>(registry->listSentinel);
 BucketHeader* buckets = reinterpret_cast<BucketHeader*>(registry->bucketVecBegin);
 const uint64_t hash = Fnv1aHash64(key, 8);
 const uint64_t bucketIdx = registry->bucketMask & hash;
 AppRegistryEntry* anchor = sentinel;
 AppRegistryEntry* walk = reinterpret_cast<AppRegistryEntry*>(buckets[bucketIdx].field08);
 if (reinterpret_cast<uint64_t>(walk) != registry->listSentinel) {
 uint64_t walkKey = walk->appKey;
 for (;;) {
 if (*reinterpret_cast<const uint64_t*>(key) == walkKey) {
 out->entry = walk;
 out->created = 0;
 return out;
 }
 if (reinterpret_cast<uint64_t>(walk) == buckets[bucketIdx].field00) {
 break;
 }
 walk = reinterpret_cast<AppRegistryEntry*>(walk->listLinkB);
 walkKey = walk->appKey;
 }
 anchor = walk;
 }
 if (registry->liveCount == 0x01C71C71C71C71C7ull) {
 ThrowUnorderedMapTooLong();
 }
 AppRegistryEntry* node = reinterpret_cast<AppRegistryEntry*>(
 operator new(sizeof(AppRegistryEntry)));
 node->appKey = *reinterpret_cast<const uint64_t*>(key);
 node->stateField00 = 0;
 node->strBuf0 = 0;
 node->strSize = 0;
 node->strCap = 7;
 node->field48 = 0;
 node->core = 0;
 node->field58 = 0;
 node->field60 = 0;
 node->field68 = 0;
 node->field70 = 0;
 node->field78 = 0;
 node->launchService = 0;
 node->field88 = 0;
 node->field20 = 1;
 const float loadFactor = registry->loadFactor;
 const uint64_t bucketCount = registry->bucketCount;
 if (loadFactor < static_cast<float>(registry->liveCount + 1) /
 static_cast<float>(bucketCount)) {
 float required = std::ceilf(static_cast<float>(registry->liveCount + 1) /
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
 AppRegistry_Grow(registry, newCount);
 buckets = reinterpret_cast<BucketHeader*>(registry->bucketVecBegin);
 const uint64_t newBucketIdx = registry->bucketMask & hash;
 AppRegistryEntry* rewalk =
 reinterpret_cast<AppRegistryEntry*>(buckets[newBucketIdx].field08);
 if (reinterpret_cast<uint64_t>(rewalk) != registry->listSentinel) {
 uint64_t rewalkKey = rewalk->appKey;
 bool keyMatched = false;
 for (;;) {
 if (node->appKey == rewalkKey) {
 keyMatched = true;
 break;
 }
 if (reinterpret_cast<uint64_t>(rewalk) ==
 buckets[newBucketIdx].field00) {
 break;
 }
 rewalk = reinterpret_cast<AppRegistryEntry*>(rewalk->listLinkB);
 rewalkKey = rewalk->appKey;
 }
 anchor = keyMatched
 ? reinterpret_cast<AppRegistryEntry*>(rewalk->listLinkA)
 : rewalk;
 }
 }
 AppRegistryEntry* anchorNext =
 reinterpret_cast<AppRegistryEntry*>(anchor->listLinkB);
 registry->liveCount += 1;
 node->listLinkA = reinterpret_cast<uint64_t>(anchor);
 node->listLinkB = reinterpret_cast<uint64_t>(anchorNext);
 anchorNext->listLinkA = reinterpret_cast<uint64_t>(node);
 anchor->listLinkB = reinterpret_cast<uint64_t>(node);
 const uint64_t spliceBucketIdx = registry->bucketMask & hash;
 BucketHeader& hdr =
 reinterpret_cast<BucketHeader*>(registry->bucketVecBegin)[spliceBucketIdx];
 const uint64_t nodeU = reinterpret_cast<uint64_t>(node);
 if (hdr.field00 == registry->listSentinel) {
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
