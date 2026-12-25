#include <cstdint>
namespace warppulse::wp {
uint32_t WPWarpPulse_GetFeatureRequirements_Impl(void* adapterOrDevice,
 void* vkInstance,
 void* vkPhysicalDevice,
 const void* featureDiscoveryInfo,
 uint32_t* outSupported);
uint32_t NVSDK_WP_D3D11_GetFeatureRequirements(void* adapter,
 const void* discoveryInfo,
 uint32_t* outSupported) {
 return WPWarpPulse_GetFeatureRequirements_Impl(
 adapter, nullptr, nullptr, discoveryInfo, outSupported);
}
}
