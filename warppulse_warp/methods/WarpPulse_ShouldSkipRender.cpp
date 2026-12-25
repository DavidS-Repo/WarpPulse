#include <cstdint>
#include "warppulse_warp_plugin.h"
#include "warppulse_warp_stubs.h"
namespace sl::warppulse {
int32_t slShouldSkipRender(bool* outShouldSkip) {
 *outShouldSkip = (gCore->presentRender == 0u);
 return 0;
}
}
