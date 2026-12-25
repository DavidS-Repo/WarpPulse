#include <cstdint>
#include <new>
#include "warppulse_registry.h"
namespace warppulse::wp {
extern char gInitMutex[];
extern RegistryBase gAppRegistry;
extern RegistryBase gHandleRegistry;
int NgxInitMutexLock(void* mutex);
[[noreturn]] void NgxInitMutexLockFailed(int errorCode);
void NgxInitMutexUnlock(void* mutex);
uint64_t GetOrCreateAppKey(void* appObject);
void WStringDeallocateOpaque(void* str);
int32_t TeardownAppState_Opaque(void* appState);
void AppRegistry_Clear_Opaque(RegistryBase* registry);
void HandleRegistry_Clear_Opaque(RegistryBase* registry);
int32_t WP_D3D12_ShutdownWorker(void* appObject, bool propagateError) {
 const int lockResult = NgxInitMutexLock(gInitMutex);
 if (lockResult != 0) {
 NgxInitMutexLockFailed(lockResult);
 }
 int32_t result = 1;
 int32_t keptCount = 0;
 const uint64_t appKey = GetOrCreateAppKey(appObject);
 auto* sentinel = reinterpret_cast<AppRegistryEntry*>(gAppRegistry.listSentinel);
 auto* cur = reinterpret_cast<AppRegistryEntry*>(sentinel->listLinkA);
 while (cur != sentinel) {
 AppRegistryEntry* next = nullptr;
 if (appObject == nullptr || cur->appKey == appKey) {
 const int32_t st = TeardownAppState_Opaque(&cur->stateField00);
 if (st != 1 && propagateError) {
 result = st;
 }
 const uint64_t hash = Fnv1aHash64(
 reinterpret_cast<const uint8_t*>(&cur->appKey), 8u);
 auto* hdr = reinterpret_cast<BucketHeader*>(
 reinterpret_cast<uint8_t*>(gAppRegistry.bucketVecBegin) +
 (gAppRegistry.bucketMask & hash) * sizeof(BucketHeader));
 const uint64_t curAddr = reinterpret_cast<uint64_t>(cur);
 if (hdr->field08 == curAddr) {
 if (hdr->field00 == curAddr) {
 hdr->field00 = gAppRegistry.listSentinel;
 hdr->field08 = gAppRegistry.listSentinel;
 } else {
 hdr->field08 = cur->listLinkB;
 }
 } else if (hdr->field00 == curAddr) {
 hdr->field00 = cur->listLinkA;
 }
 next = reinterpret_cast<AppRegistryEntry*>(cur->listLinkA);
 gAppRegistry.liveCount -= 1;
 reinterpret_cast<AppRegistryEntry*>(cur->listLinkB)->listLinkA =
 reinterpret_cast<uint64_t>(next);
 next->listLinkB = cur->listLinkB;
 (void)TeardownAppState_Opaque(&cur->stateField00);
 WStringDeallocateOpaque(&cur->strBuf0);
 operator delete(cur);
 } else {
 ++keptCount;
 next = reinterpret_cast<AppRegistryEntry*>(cur->listLinkA);
 }
 cur = next;
 }
 if (keptCount == 0) {
 AppRegistry_Clear_Opaque(&gAppRegistry);
 HandleRegistry_Clear_Opaque(&gHandleRegistry);
 }
 NgxInitMutexUnlock(gInitMutex);
 return result;
}
}
