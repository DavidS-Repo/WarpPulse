#include "warppulse_types.h"
#include "warppulse_registry.h"
namespace warppulse::wp {
void FeatureRegistry_Destroy(RegistryBase* registry);
void WPWarpPulseCore_dtor(WPWarpPulseCore* core) {
 FeatureRegistry_Destroy(reinterpret_cast<RegistryBase*>(&core->f70));
}
}
