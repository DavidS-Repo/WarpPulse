#include <cstdint>
#include "warppulse_types.h"
namespace warppulse::wp {
int32_t ReleaseFeatureResources(void* launchParamBlock);
namespace prelaunch_detail {
struct LaunchStructView {
 WPWarpPulseCore* core;
 void* paramBlock;
};
struct ServiceVtable {
 int32_t (*selectLaunchKernel)(void* service, void* launchParamHandle);
};
}
int32_t PreLaunchStep(void* launchStruct, void* const* launchParamSlot) {
 auto* ls = static_cast<prelaunch_detail::LaunchStructView*>(launchStruct);
 void* svc = ls->core->service;
 auto* vt = *reinterpret_cast<prelaunch_detail::ServiceVtable**>(svc);
 const int32_t r = vt->selectLaunchKernel(svc, *launchParamSlot);
 if (r == 0 && ls->core->deviceType == 0) {
 return ReleaseFeatureResources(ls->paramBlock);
 }
 return r;
}
}
