#include <cstdint>
#include <cstring>
#include "warppulse_types.h"
#include "warppulse_params.h"
#include "warppulse_interfaces.h"
namespace warppulse::wp {
namespace dispose_detail {
struct ServiceVtable {
 int (*releaseObject)(void* service, void* object);
};
}
uint32_t WPWarpPulse_DisposeFeatureState(WPWarpPulseCore* core,
 WarpPulseFeatureEntry* entry) {
 auto* vtable =
 *reinterpret_cast<dispose_detail::ServiceVtable**>(core->service);
 if (vtable->releaseObject(core->service, entry->gpuObject) != 0) {
 return static_cast<uint32_t>(WPResult::kResultFail02);
 }
 if (vtable->releaseObject(core->service, entry->scatterBuffer) != 0) {
 return static_cast<uint32_t>(WPResult::kResultFail02);
 }
 std::memset(&entry->kernelBlock, 0, sizeof(WarpPulseKernelParamsBlock));
 return 1;
}
}
