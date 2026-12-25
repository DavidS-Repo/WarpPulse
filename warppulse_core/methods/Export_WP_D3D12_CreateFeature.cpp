#include <cstdint>
#include "warppulse_interfaces.h"
#include "warppulse_params.h"
#include "warppulse_types.h"
#include "warppulse_registry.h"
namespace warppulse::wp {
extern char gInitMutex[];
extern RegistryBase gAppRegistry;
extern RegistryBase gHandleRegistry;
int NgxInitMutexLock(void* mutex);
[[noreturn]] void NgxInitMutexLockFailed(int errorCode);
void NgxInitMutexUnlock(void* mutex);
void* FeatureRegistry_FindByHandle(void* appObject);
uint32_t WPWarpPulse_CreateFeature(WPWarpPulseCore* core,
 uint32_t appField48,
 uint32_t featureId,
 void* hostParameters,
 WPParameter* pParams,
 FeatureHandle* outHandle);
HandleLookupResult* HandleRegistry_Insert(RegistryBase* registry,
 HandleLookupResult* out,
 const uint32_t* key);
namespace create_export_detail {
struct CmdListVtable {
 int32_t (*getDevice)(void* cmdList, const void* iid, void** outDevice);
};
}
uint32_t NVSDK_WP_D3D12_CreateFeature(void* cmdList,
 uint32_t featureId,
 WPParameter* params,
 FeatureHandle* outHandle) {
 *outHandle = nullptr;
 const int lockResult = NgxInitMutexLock(gInitMutex);
 if (lockResult != 0) {
 NgxInitMutexLockFailed(lockResult);
 }
 static constexpr uint8_t kId3d12DeviceIid[16] = {0};
 void* appObject = nullptr;
 if (cmdList != nullptr) {
 auto* vt = *reinterpret_cast<create_export_detail::CmdListVtable**>(cmdList);
 void* dev = nullptr;
 if (vt->getDevice(cmdList, kId3d12DeviceIid, &dev) == 0 && dev != nullptr) {
 appObject = dev;
 }
 }
 if (appObject == nullptr) {
 if (1u < gAppRegistry.liveCount) {
 NgxInitMutexUnlock(gInitMutex);
 return static_cast<uint32_t>(WPResult::kResultFail02);
 }
 auto* sentinel = reinterpret_cast<AppRegistryEntry*>(gAppRegistry.listSentinel);
 auto* first = reinterpret_cast<AppRegistryEntry*>(sentinel->listLinkA);
 appObject = reinterpret_cast<void*>(first->field88);
 }
 void* appState = FeatureRegistry_FindByHandle(appObject);
 uint32_t result = static_cast<uint32_t>(WPResult::kResultFail07);
 if (appState != nullptr) {
 auto* core = *reinterpret_cast<WPWarpPulseCore**>(
 static_cast<uint8_t*>(appState) + 0x38);
 const uint32_t appField48 = *reinterpret_cast<const uint32_t*>(
 static_cast<uint8_t*>(appState) + 0x30);
 result = WPWarpPulse_CreateFeature(core, appField48, featureId,
 cmdList, params, outHandle);
 if (result == 1u) {
 const uint32_t handleKey = *static_cast<const uint32_t*>(*outHandle);
 HandleLookupResult hLookup{};
 HandleRegistry_Insert(&gHandleRegistry, &hLookup, &handleKey);
 hLookup.entry->appObject = reinterpret_cast<uint64_t>(appObject);
 }
 }
 NgxInitMutexUnlock(gInitMutex);
 return result;
}
}
