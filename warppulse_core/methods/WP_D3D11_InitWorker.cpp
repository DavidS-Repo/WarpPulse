#include <cstdint>
#include <new>
#include "warppulse_interfaces.h"
#include "warppulse_types.h"
#include "warppulse_registry.h"
namespace warppulse::wp {
extern char gD3D11InitMutex[];
extern RegistryBase gD3D11AppRegistry;
int NgxInitMutexLock(void* mutex);
[[noreturn]] void NgxInitMutexLockFailed(int errorCode);
void NgxInitMutexUnlock(void* mutex);
uint32_t WPWarpPulse_InitLogging(const wchar_t* wideName, void* parameterQuery);
void WStringAssignOpaque(void* dest, const wchar_t* src, uint64_t len);
void DestroyAppStateOpaque(void* appState);
void WStringDeallocateOpaque(void* str);
uint32_t D3D11_GetOrCreateAppKey_Opaque(void* appObject);
AppLookupResult* D3D11_AppRegistry_LookupOrCreate_Opaque(
 RegistryBase* registry, AppLookupResult* out, const uint8_t* key);
LaunchService* D3D11_LaunchService_Create_Opaque();
WPWarpPulseCore* WPWarpPulseCore_ctor(WPWarpPulseCore* core, uint32_t deviceType);
uint32_t WPWarpPulse_Init(WPWarpPulseCore* core, LaunchService* service);
uint32_t WP_D3D11_InitWorker(uint64_t hostParam,
 const wchar_t* wideName,
 int32_t featureParam,
 void* parameterQuery,
 void* appObject,
 uint64_t param6,
 uint64_t param7,
 uint64_t param8,
 uint64_t param9) {
 const int lockResult = NgxInitMutexLock(gD3D11InitMutex);
 if (lockResult != 0) {
 NgxInitMutexLockFailed(lockResult);
 }
 uint32_t result = WPWarpPulse_InitLogging(wideName, parameterQuery);
 if ((result & 0xFFF00000u) == 0xBAD00000u) {
 } else if (featureParam < 0x15 && gD3D11AppRegistry.liveCount != 0) {
 result = 1u;
 } else if (appObject == nullptr) {
 result = 0xBAD00005u;
 } else {
 const uint32_t appKey = D3D11_GetOrCreateAppKey_Opaque(appObject);
 AppLookupResult lookup{};
 D3D11_AppRegistry_LookupOrCreate_Opaque(
 &gD3D11AppRegistry, &lookup,
 reinterpret_cast<const uint8_t*>(&appKey));
 AppRegistryEntry* entry = lookup.entry;
 entry->stateField00 = hostParam;
 uint64_t nameLen = 0;
 while (wideName[nameLen] != 0) {
 ++nameLen;
 }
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
 WPWarpPulseCore* corePtr =
 (rawCore != nullptr)
 ? WPWarpPulseCore_ctor(
 static_cast<WPWarpPulseCore*>(rawCore), entry->field20)
 : nullptr;
 entry->core = reinterpret_cast<uint64_t>(corePtr);
 LaunchService* service = D3D11_LaunchService_Create_Opaque();
 entry->launchService = reinterpret_cast<uint64_t>(service);
 result = WPWarpPulse_Init(corePtr, service);
 const uint64_t savedSentinel = gD3D11AppRegistry.listSentinel;
 if (result != 1u) {
 const uint64_t hash = Fnv1aHash64(
 reinterpret_cast<const uint8_t*>(&appKey), 4u);
 auto* hdr = reinterpret_cast<BucketHeader*>(
 reinterpret_cast<uint8_t*>(gD3D11AppRegistry.bucketVecBegin) +
 (gD3D11AppRegistry.bucketMask & hash) * sizeof(BucketHeader));
 AppRegistryEntry* found = nullptr;
 auto* walk = reinterpret_cast<AppRegistryEntry*>(hdr->field08);
 if (reinterpret_cast<uint64_t>(walk) != savedSentinel) {
 for (;;) {
 if (static_cast<uint32_t>(walk->appKey) == appKey) {
 found = walk;
 break;
 }
 if (reinterpret_cast<uint64_t>(walk) == hdr->field00) {
 break;
 }
 walk = reinterpret_cast<AppRegistryEntry*>(walk->listLinkB);
 }
 }
 if (found != nullptr) {
 if (reinterpret_cast<uint64_t>(found) == hdr->field08) {
 if (hdr->field00 == reinterpret_cast<uint64_t>(found)) {
 hdr->field00 = gD3D11AppRegistry.listSentinel;
 hdr->field08 = savedSentinel;
 } else {
 hdr->field08 = found->listLinkB;
 }
 } else if (hdr->field00 == reinterpret_cast<uint64_t>(found)) {
 hdr->field00 = found->listLinkA;
 }
 auto* prev = reinterpret_cast<AppRegistryEntry*>(found->listLinkA);
 gD3D11AppRegistry.liveCount -= 1;
 reinterpret_cast<AppRegistryEntry*>(found->listLinkB)->listLinkA =
 reinterpret_cast<uint64_t>(prev);
 prev->listLinkB = found->listLinkB;
 DestroyAppStateOpaque(&found->stateField00);
 WStringDeallocateOpaque(&found->strBuf0);
 operator delete(found);
 }
 }
 }
 }
 NgxInitMutexUnlock(gD3D11InitMutex);
 return result;
}
}
