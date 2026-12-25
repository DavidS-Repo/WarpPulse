#include <cstdint>
#include <new>
#include "warppulse_types.h"
#include "warppulse_interfaces.h"
#include "warppulse_registry.h"
namespace warppulse::wp {
extern RegistryBase gAppRegistry;
extern char gInitMutex[];
int NgxInitMutexLock(void* mutex);
[[noreturn]] void NgxInitMutexLockFailed(int errorCode);
void NgxInitMutexUnlock(void* mutex);
uint32_t WPWarpPulse_InitLogging(const wchar_t* wideName, void* parameterQuery);
void WStringAssignOpaque(void* dest, const wchar_t* src, uint64_t len);
void DestroyAppStateOpaque(void* appState);
void WStringDeallocateOpaque(void* str);
LaunchService* WP_LaunchService_Create();
uint64_t GetOrCreateAppKey(void* appObject);
AppLookupResult* AppRegistry_LookupOrCreate(RegistryBase* registry,
 AppLookupResult* out,
 const uint8_t* key);
WPWarpPulseCore* WPWarpPulseCore_ctor(WPWarpPulseCore* core, uint32_t deviceType);
uint32_t WPWarpPulse_Init(WPWarpPulseCore* core, LaunchService* service);
uint32_t WP_InitWorker(uint64_t hostParam, const wchar_t* wideName,
 int featureParam, void* parameterQuery,
 void* appObject, uint64_t param6, uint64_t param7,
 uint64_t param8, uint64_t param9) {
 uint32_t result;
 const int lockResult = NgxInitMutexLock(gInitMutex);
 if (lockResult != 0) {
 NgxInitMutexLockFailed(lockResult);
 }
 result = WPWarpPulse_InitLogging(wideName, parameterQuery);
 if ((result & 0xFFF00000u) == 0xBAD00000u) {
 } else if (featureParam < 0x15 && gAppRegistry.liveCount != 0) {
 result = 1;
 } else if (appObject == nullptr) {
 result = 0xBAD00005u;
 } else {
 const uint64_t appKey = GetOrCreateAppKey(appObject);
 AppLookupResult lookup;
 AppRegistry_LookupOrCreate(&gAppRegistry, &lookup,
 reinterpret_cast<const uint8_t*>(&appKey));
 AppRegistryEntry* entry = lookup.entry;
 entry->stateField00 = hostParam;
 uint64_t nameLen = 0xffffffffffffffffull;
 do {
 nameLen += 1;
 } while (wideName[nameLen] != 0);
 WStringAssignOpaque(&entry->strBuf0, wideName, nameLen);
 entry->field48 = static_cast<uint32_t>(featureParam);
 entry->field58 = param6;
 entry->field60 = param7;
 entry->field68 = reinterpret_cast<uint64_t>(appObject);
 entry->field70 = param8;
 entry->field78 = param9;
 entry->field88 = reinterpret_cast<uint64_t>(appObject);
 if (entry->core == 0) {
 void* rawCore = operator new(sizeof(WPWarpPulseCore));
 WPWarpPulseCore* corePtr;
 if (rawCore != nullptr) {
 corePtr = WPWarpPulseCore_ctor(
 static_cast<WPWarpPulseCore*>(rawCore), entry->field20);
 } else {
 corePtr = nullptr;
 }
 entry->core = reinterpret_cast<uint64_t>(corePtr);
 LaunchService* service = WP_LaunchService_Create();
 entry->launchService = reinterpret_cast<uint64_t>(service);
 result = WPWarpPulse_Init(corePtr, service);
 const uint64_t savedSentinel = gAppRegistry.listSentinel;
 if (result != 1) {
 const uint64_t hash =
 Fnv1aHash64(reinterpret_cast<const uint8_t*>(&appKey), 8);
 BucketHeader* hdr = reinterpret_cast<BucketHeader*>(
 reinterpret_cast<uint8_t*>(gAppRegistry.bucketVecBegin) +
 (gAppRegistry.bucketMask & hash) * sizeof(BucketHeader));
 AppRegistryEntry* found = nullptr;
 AppRegistryEntry* walk =
 reinterpret_cast<AppRegistryEntry*>(hdr->field08);
 if (reinterpret_cast<uint64_t>(walk) !=
 gAppRegistry.listSentinel) {
 uint64_t walkKey = walk->appKey;
 for (;;) {
 if (appKey == walkKey) {
 found = walk;
 break;
 }
 if (reinterpret_cast<uint64_t>(walk) ==
 hdr->field00) {
 break;
 }
 walk = reinterpret_cast<AppRegistryEntry*>(walk->listLinkB);
 walkKey = walk->appKey;
 }
 }
 if (found != nullptr) {
 if (reinterpret_cast<uint64_t>(found) == hdr->field08) {
 if (hdr->field00 ==
 reinterpret_cast<uint64_t>(found)) {
 hdr->field00 = gAppRegistry.listSentinel;
 hdr->field08 = savedSentinel;
 } else {
 hdr->field08 = found->listLinkB;
 }
 } else if (hdr->field00 ==
 reinterpret_cast<uint64_t>(found)) {
 hdr->field00 = found->listLinkA;
 }
 AppRegistryEntry* prev =
 reinterpret_cast<AppRegistryEntry*>(found->listLinkA);
 gAppRegistry.liveCount -= 1;
 reinterpret_cast<AppRegistryEntry*>(found->listLinkB)
 ->listLinkA = reinterpret_cast<uint64_t>(prev);
 prev->listLinkB = found->listLinkB;
 DestroyAppStateOpaque(&found->stateField00);
 WStringDeallocateOpaque(&found->strBuf0);
 operator delete(found);
 }
 }
 }
 }
 NgxInitMutexUnlock(gInitMutex);
 return result;
}
}
