#include <cstdint>
#include <cstring>
#include "warppulse_interfaces.h"
#include "warppulse_types.h"
#include "warppulse_registry.h"
namespace warppulse::wp {
extern uint32_t gInstanceCounter;
FeatureLookupResult* FeatureRegistry_LookupOrCreate(WPWarpPulseCore* core,
 FeatureLookupResult* out,
 const FeatureRegistryKey* key);
uint32_t WPWarpPulse_CreateFeature(WPWarpPulseCore* core,
 uint32_t appField48,
 uint32_t featureId,
 void* hostParameters,
 WPParameter* pParams,
 FeatureHandle* outHandle)
{
 (void)appField48;
 (void)hostParameters;
 if (core->liveCount > 0xFFFFFFFE) {
 return static_cast<uint32_t>(WPResult::kResultFail0D);
 }
 core->service->OnCreateParameters(pParams);
 WarpPulseFeatureEntry* sentinel =
 reinterpret_cast<WarpPulseFeatureEntry*>(core->listSentinel);
 BucketHeader* buckets = reinterpret_cast<BucketHeader*>(core->bucketVecBegin);
 uint32_t counter = 0;
 for (;;) {
 counter = gInstanceCounter;
 const FeatureRegistryKey candidateKey = {counter, featureId};
 const uint64_t bucketIdx =
 static_cast<uint64_t>(FeatureRegistryHash(candidateKey)) &
 core->bucketMask;
 gInstanceCounter = counter + 1;
 bool keyInUse = false;
 WarpPulseFeatureEntry* walk =
 reinterpret_cast<WarpPulseFeatureEntry*>(buckets[bucketIdx].field08);
 if (walk != sentinel) {
 for (;;) {
 if (walk->featureId == featureId &&
 walk->appInstanceId == counter) {
 keyInUse = true;
 break;
 }
 if (reinterpret_cast<uint64_t>(walk) == buckets[bucketIdx].field00) {
 break;
 }
 walk = reinterpret_cast<WarpPulseFeatureEntry*>(walk->listLinkB);
 }
 }
 if (!keyInUse) {
 break;
 }
 }
 const FeatureRegistryKey key = {counter, featureId};
 FeatureLookupResult lookup = {};
 FeatureRegistry_LookupOrCreate(core, &lookup, &key);
 WarpPulseFeatureEntry* entry = lookup.entry;
 entry->flag1B0 = 0;
 if (pParams->GetByName("WarpPulse.Output.Width", &entry->outputWidth) != 1 ||
 pParams->GetByName("WarpPulse.Output.Height", &entry->outputHeight) != 1) {
 return static_cast<uint32_t>(WPResult::kResultFail05);
 }
 if (core->service->EnsureFeatureGpuObject(&entry->gpuObject) != 0) {
 return static_cast<uint32_t>(WPResult::kResultFail02);
 }
 std::memcpy(entry->cachedWorldToView, kIdentityMatrix,
 sizeof(kIdentityMatrix));
 std::memcpy(entry->cachedViewToClip, kIdentityMatrix,
 sizeof(kIdentityMatrix));
 buckets = reinterpret_cast<BucketHeader*>(core->bucketVecBegin);
 const uint64_t handleBucketIdx =
 static_cast<uint64_t>(FeatureRegistryHash(key)) & core->bucketMask;
 WarpPulseFeatureEntry* handleNode = nullptr;
 WarpPulseFeatureEntry* walk =
 reinterpret_cast<WarpPulseFeatureEntry*>(buckets[handleBucketIdx].field08);
 if (walk != sentinel) {
 for (;;) {
 if (walk->featureId == featureId && walk->appInstanceId == counter) {
 handleNode = walk;
 break;
 }
 if (reinterpret_cast<uint64_t>(walk) ==
 buckets[handleBucketIdx].field00) {
 break;
 }
 walk = reinterpret_cast<WarpPulseFeatureEntry*>(walk->listLinkB);
 }
 }
 WarpPulseFeatureEntry* handleBase = handleNode ? handleNode : sentinel;
 *outHandle = static_cast<void*>(&handleBase->appInstanceId);
 return 1;
}
}
