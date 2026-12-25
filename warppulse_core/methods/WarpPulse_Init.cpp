#include "warppulse_types.h"
#include "warppulse_interfaces.h"
#include <cstdint>
namespace warppulse::wp {
uint32_t WPWarpPulse_SetupShaderDescriptor(WPWarpPulseCore* core);
namespace init_detail {
struct ServiceVtable {
 int (*preInit)(void* service);
 int (*registerLaunchParam)(void* service, uint64_t descPtr, uint32_t descId,
 const char* category, uint64_t flags,
 void** outBlock, uint32_t p7, uint32_t p8,
 uint32_t p9, uint32_t p10);
 int (*finalize)(void* service, void* localSlot);
};
}
constexpr uint32_t kInitSuccess = 1;
constexpr uint32_t kInitFailure = 0xBAD00002;
constexpr uint64_t kLaunchParamFlags = 1;
uint32_t WPWarpPulse_Init(WPWarpPulseCore* core, LaunchService* service) {
 core->service = service;
 auto* vtable = *reinterpret_cast<init_detail::ServiceVtable**>(service);
 if (vtable->preInit(service) != 0) {
 return kInitFailure;
 }
 WPWarpPulse_SetupShaderDescriptor(core);
 if (vtable->registerLaunchParam(service, core->f08, core->f10, "launch",
 kLaunchParamFlags, &core->launchParam0,
 0x10, 0x10, 1, 0) != 0) {
 return kInitFailure;
 }
 if (vtable->registerLaunchParam(service, core->f28, core->f30, "launch",
 kLaunchParamFlags, &core->launchParam2,
 0x10, 0x10, 1, 0) != 0) {
 return kInitFailure;
 }
 if (vtable->registerLaunchParam(service, core->f18, core->f20, "launch",
 kLaunchParamFlags, &core->launchParam1,
 0x10, 0x10, 1, 0) != 0) {
 return kInitFailure;
 }
 if (vtable->registerLaunchParam(service, core->f38,
 *reinterpret_cast<uint32_t*>(&core->f40),
 "launch", kLaunchParamFlags,
 &core->launchParam3, 0x10, 0x10, 1, 0) != 0) {
 return kInitFailure;
 }
 uint64_t localSlot = 0;
 if (vtable->finalize(service, &localSlot) != 0) {
 return kInitFailure;
 }
 return kInitSuccess;
}
}
