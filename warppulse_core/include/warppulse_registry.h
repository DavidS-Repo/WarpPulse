#pragma once
#include <cstddef>
#include <cstdint>
#include "warppulse_types.h"
namespace warppulse::wp {
struct FeatureRegistryKey {
 uint32_t counter;
 uint32_t featureId;
};
static_assert(sizeof(FeatureRegistryKey) == 8, "registry key is 8 bytes");
inline uint32_t FeatureRegistryHash(const FeatureRegistryKey& key) {
 return static_cast<uint32_t>(key.featureId * 0x100u + key.counter);
}
struct FeatureLookupResult {
 WarpPulseFeatureEntry* entry;
 uint8_t created;
};
static_assert(offsetof(FeatureLookupResult, created) == 8, "created @ +0x08");
struct BucketHeader {
 uint64_t field00;
 uint64_t field08;
};
static_assert(sizeof(BucketHeader) == 0x10, "bucket header is 0x10 bytes");
struct RegistryBase {
 float loadFactor;
 uint32_t pad04;
 uint64_t listSentinel;
 uint64_t liveCount;
 uint64_t bucketVecBegin;
 uint64_t bucketVecEnd;
 uint64_t bucketVecCap;
 uint64_t bucketMask;
 uint64_t bucketCount;
};
static_assert(sizeof(RegistryBase) == 0x40, "registry base is 0x40 bytes");
inline uint64_t Fnv1aHash64(const uint8_t* data, uint32_t len) {
 uint64_t h = 0xcbf29ce484222325ull;
 for (uint32_t i = 0; i < len; ++i) {
 h ^= static_cast<uint64_t>(data[i]);
 h *= 0x100000001b3ull;
 }
 return h;
}
struct AppRegistryEntry {
 uint64_t listLinkA;
 uint64_t listLinkB;
 uint64_t appKey;
 uint64_t stateField00;
 uint32_t field20;
 uint32_t field24;
 uint64_t strBuf0;
 uint64_t strBuf1;
 uint64_t strSize;
 uint64_t strCap;
 uint32_t field48;
 uint32_t field4C;
 uint64_t core;
 uint64_t field58;
 uint64_t field60;
 uint64_t field68;
 uint64_t field70;
 uint64_t field78;
 uint64_t launchService;
 uint64_t field88;
};
static_assert(sizeof(AppRegistryEntry) == 0x90, "app entry is 0x90 bytes");
struct AppLookupResult {
 AppRegistryEntry* entry;
 uint8_t created;
};
static_assert(offsetof(AppLookupResult, created) == 8, "created @ +0x08");
struct HandleRegistryNode {
 uint64_t listLinkA;
 uint64_t listLinkB;
 uint32_t key;
 uint32_t pad14;
 uint64_t appObject;
};
static_assert(sizeof(HandleRegistryNode) == 0x20, "handle entry is 0x20 bytes");
struct HandleLookupResult {
 HandleRegistryNode* entry;
 uint8_t created;
};
static_assert(offsetof(HandleLookupResult, created) == 8, "created @ +0x08");
}
