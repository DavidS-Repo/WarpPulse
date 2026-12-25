#include <cstdint>
#include "warppulse_types.h"
namespace warppulse::wp {
namespace resource_bind_detail {
struct LaunchParamBlockView {
 WPWarpPulseCore* core;
 uint8_t* stateBase;
 uint8_t* kernelBase;
};
struct ServiceVtable {
 int32_t (*bindSrv)(void* service, void* resource, void* outKernelSlot,
 uint32_t mode);
 int32_t (*onBindSrvFail0)(void* service, void* resource);
 int32_t (*onBindSrvFail)(void* service, void* resource, void* outKernelSlot);
 int32_t (*onBindSrvFailMode)(void* service, void* resource,
 void* outKernelSlot, uint32_t mode);
 int32_t (*bindUav)(void* service, void* resource, void* outKernelSlot);
 int32_t (*onBindUavFail_slotB0)(void* service, void* resource,
 void* outKernelSlot);
};
}
int32_t ReleaseFeatureResources(void* launchParamBlock) {
 auto* blk =
 static_cast<resource_bind_detail::LaunchParamBlockView*>(launchParamBlock);
 void* svc = blk->core->service;
 auto* vt = *reinterpret_cast<resource_bind_detail::ServiceVtable**>(svc);
 uint8_t* state = blk->stateBase;
 uint8_t* kernel = blk->kernelBase;
 auto resAt = [state](size_t stateOffset) -> void* {
 return *reinterpret_cast<void**>(state + stateOffset);
 };
 void* rBackbuffer = resAt(0x1A0);
 if (vt->bindSrv(svc, rBackbuffer, kernel + 0x00, 2) != 0) {
 return vt->onBindSrvFail0(svc, rBackbuffer);
 }
 void* rHudless = resAt(0x1B8);
 if (vt->bindSrv(svc, rHudless, kernel + 0x08, 2) != 0) {
 return vt->onBindSrvFail(svc, rHudless, kernel + 0x08);
 }
 void* rUi = resAt(0x1D0);
 if (vt->bindSrv(svc, rUi, kernel + 0x10, 2) != 0) {
 return vt->onBindSrvFail(svc, rUi, kernel + 0x10);
 }
 void* rMv = resAt(0x1E8);
 if (vt->bindSrv(svc, rMv, kernel + 0x18, 2) != 0) {
 return vt->onBindSrvFail(svc, rMv, kernel + 0x18);
 }
 void* rNoWarp = resAt(0x218);
 if (vt->bindSrv(svc, rNoWarp, kernel + 0x38, 2) != 0) {
 return vt->onBindSrvFail(svc, rNoWarp, kernel + 0x38);
 }
 void* rDepth = resAt(0x200);
 if (vt->bindSrv(svc, rDepth, kernel + 0x20, 2) != 0) {
 return vt->onBindSrvFailMode(svc, rDepth, kernel + 0x20, 2);
 }
 void* rScatter = resAt(0x248);
 if (vt->bindUav(svc, rScatter, kernel + 0x28) != 0) {
 return vt->onBindUavFail_slotB0(svc, rScatter, kernel + 0x28);
 }
 void* rOutput = resAt(0x230);
 if (vt->bindUav(svc, rOutput, kernel + 0x30) != 0) {
 return vt->onBindUavFail_slotB0(svc, rOutput, kernel + 0x30);
 }
 return 0;
}
}
