#include <cstdint>
#include <cstring>
#include "warppulse_params.h"
#include "warppulse_types.h"
#include "warppulse_registry.h"
namespace warppulse::wp {
uint32_t WPWarpPulse_DisposeFeatureState(WPWarpPulseCore* core,
 WarpPulseFeatureEntry* entry);
void FeatureRegistry_Clear(RegistryBase* registry);
namespace shutdown_detail {
struct ServiceVtable {
 void* slot00;
 void* slot08;
 int (*onCoreShutdown)(void* service);
};
}
uint32_t WPWarpPulse_ShutdownCore(WPWarpPulseCore* core) {
 auto* sentinel = static_cast<WarpPulseFeatureEntry*>(core->listSentinel);
 for (auto* cur = reinterpret_cast<WarpPulseFeatureEntry*>(sentinel->listLinkA);
 cur != sentinel;
 cur = reinterpret_cast<WarpPulseFeatureEntry*>(cur->listLinkA)) {
 WarpPulseFeatureEntry tempCopy;
 std::memcpy(&tempCopy, cur, sizeof(WarpPulseFeatureEntry));
 (void)WPWarpPulse_DisposeFeatureState(core, &tempCopy);
 }
 FeatureRegistry_Clear(reinterpret_cast<RegistryBase*>(&core->f70));
 auto* vtable =
 *reinterpret_cast<shutdown_detail::ServiceVtable**>(core->service);
 const int svcRet = vtable->onCoreShutdown(core->service);
 return (svcRet == 0) ? 1u
 : static_cast<uint32_t>(WPResult::kResultFail02);
}
}
