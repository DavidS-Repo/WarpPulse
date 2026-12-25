#include <cstdint>
#include "warppulse_types.h"
#include "warppulse_registry.h"
namespace warppulse::wp {
extern RegistryBase gAppRegistry;
uint64_t GetOrCreateAppKey(void* appObject);
void* FeatureRegistry_FindByHandle(void* appObject) {
 const uint64_t appKey = GetOrCreateAppKey(appObject);
 const uint64_t hash =
 Fnv1aHash64(reinterpret_cast<const uint8_t*>(&appKey), 8);
 BucketHeader* hdr = reinterpret_cast<BucketHeader*>(
 reinterpret_cast<uint8_t*>(gAppRegistry.bucketVecBegin) +
 (gAppRegistry.bucketMask & hash) * sizeof(BucketHeader));
 AppRegistryEntry* sentinel =
 reinterpret_cast<AppRegistryEntry*>(gAppRegistry.listSentinel);
 AppRegistryEntry* matched = nullptr;
 AppRegistryEntry* walk = reinterpret_cast<AppRegistryEntry*>(hdr->field08);
 if (reinterpret_cast<uint64_t>(walk) == gAppRegistry.listSentinel) {
 matched = nullptr;
 } else {
 for (;;) {
 if (appKey == walk->appKey) {
 matched = walk;
 break;
 }
 if (reinterpret_cast<uint64_t>(walk) == hdr->field00) {
 matched = nullptr;
 break;
 }
 walk = reinterpret_cast<AppRegistryEntry*>(walk->listLinkB);
 }
 }
 AppRegistryEntry* result = (matched != nullptr) ? matched : sentinel;
 if (reinterpret_cast<uint64_t>(result) == gAppRegistry.listSentinel) {
 return nullptr;
 }
 return reinterpret_cast<void*>(reinterpret_cast<uint64_t>(result) + 0x18);
}
}
