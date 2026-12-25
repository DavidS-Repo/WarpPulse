#include <cstdint>
#include "warppulse_warp_plugin.h"
#include "warppulse_warp_stubs.h"
namespace sl::warppulse {
int32_t WarpPulseDllMain(void* , uint32_t fdwReason) {
 if (fdwReason == 0u && gPluginLoaded != 0u) {
 if (gPluginContext != nullptr) {
 OperatorDelete(gPluginContext);
 gPluginContext = nullptr;
 }
 if (gCore != nullptr) {
 OperatorDelete(gCore);
 gCore = nullptr;
 }
 }
 return 1;
}
}
