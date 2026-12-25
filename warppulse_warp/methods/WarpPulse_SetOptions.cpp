#include "warppulse_warp_plugin.h"
namespace sl::warppulse {
Result slWarpPulseSetOptions(const ViewportHandle* viewport,
 const WarpPulseOptions* options) {
 ViewportHandle linkedViewport = *viewport;
 linkedViewport.base.next = &options->base;
 return slSetData(&linkedViewport.base);
}
}
