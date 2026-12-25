#include <cstdint>
#include <new>
#include "warppulse_params.h"
#include "warppulse_types.h"
#include "warppulse_registry.h"
namespace warppulse::wp {
extern char gInitMutex[];
extern RegistryBase gHandleRegistry;
int NgxInitMutexLock(void* mutex);
[[noreturn]] void NgxInitMutexLockFailed(int errorCode);
void NgxInitMutexUnlock(void* mutex);
void* FeatureRegistry_FindByHandle(void* appObject);
uint32_t WPWarpPulse_ReleaseFeature(WPWarpPulseCore* core,
 const FeatureRegistryKey* key);
uint32_t NVSDK_WP_D3D12_ReleaseFeature(FeatureRegistryKey* handle) {
 const int lockResult = NgxInitMutexLock(gInitMutex);
 if (lockResult != 0) {
 NgxInitMutexLockFailed(lockResult);
 }
 const uint32_t key = handle->counter;
 const uint64_t hash = Fnv1aHash64(
 reinterpret_cast<const uint8_t*>(&key), 4u);
 auto* hdr = reinterpret_cast<BucketHeader*>(
 reinterpret_cast<uint8_t*>(gHandleRegistry.bucketVecBegin) +
 (gHandleRegistry.bucketMask & hash) * sizeof(BucketHeader));
 HandleRegistryNode* found = nullptr;
 auto* walk = reinterpret_cast<HandleRegistryNode*>(hdr->field08);
 if (reinterpret_cast<uint64_t>(walk) != gHandleRegistry.listSentinel) {
 for (;;) {
 if (walk->key == key) {
 found = walk;
 break;
 }
 if (reinterpret_cast<uint64_t>(walk) == hdr->field00) {
 break;
 }
 walk = reinterpret_cast<HandleRegistryNode*>(walk->listLinkB);
 }
 }
 uint32_t result = 0u;
 if (found == nullptr) {
 result = static_cast<uint32_t>(WPResult::kResultFail05);
 } else {
 void* appObject = reinterpret_cast<void*>(found->appObject);
 const uint64_t foundAddr = reinterpret_cast<uint64_t>(found);
 if (hdr->field08 == foundAddr) {
 if (hdr->field00 == foundAddr) {
 hdr->field00 = gHandleRegistry.listSentinel;
 hdr->field08 = gHandleRegistry.listSentinel;
 } else {
 hdr->field08 = found->listLinkB;
 }
 } else if (hdr->field00 == foundAddr) {
 hdr->field00 = found->listLinkA;
 }
 auto* prev = reinterpret_cast<HandleRegistryNode*>(found->listLinkA);
 gHandleRegistry.liveCount -= 1;
 reinterpret_cast<HandleRegistryNode*>(found->listLinkB)->listLinkA =
 reinterpret_cast<uint64_t>(prev);
 prev->listLinkB = found->listLinkB;
 operator delete(found);
 if (appObject == nullptr) {
 result = static_cast<uint32_t>(WPResult::kResultFail07);
 } else {
 void* appState = FeatureRegistry_FindByHandle(appObject);
 if (appState == nullptr) {
 result = static_cast<uint32_t>(WPResult::kResultFail02);
 } else {
 auto* core = *reinterpret_cast<WPWarpPulseCore**>(
 static_cast<uint8_t*>(appState) + 0x38);
 result = WPWarpPulse_ReleaseFeature(core, handle);
 }
 }
 }
 NgxInitMutexUnlock(gInitMutex);
 return result;
}
}
