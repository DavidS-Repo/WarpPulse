#include <cstring>
#include "warppulse_warp_plugin.h"
namespace sl::warppulse {
void* wpGetPluginFunction(const char* functionName) {
 if (std::strcmp(functionName, "slOnPluginLoad") == 0) {
 return reinterpret_cast<void*>(&slOnPluginLoad);
 }
 if (std::strcmp(functionName, "slOnPluginShutdown") == 0) {
 return reinterpret_cast<void*>(&slOnPluginShutdown);
 }
 if (std::strcmp(functionName, "slOnPluginStartup") == 0) {
 return reinterpret_cast<void*>(&slOnPluginStartup);
 }
 if (std::strcmp(functionName, "slSetData") == 0) {
 return reinterpret_cast<void*>(&slSetData);
 }
 if (std::strcmp(functionName, "slWarpPulseSetOptions") == 0) {
 return reinterpret_cast<void*>(&slWarpPulseSetOptions);
 }
 if (std::strcmp(functionName, "slWarpPulsePreSubmit") == 0) {
 return reinterpret_cast<void*>(&slWarpPulsePreSubmit);
 }
 if (std::strcmp(functionName, "slIsSupported") == 0) {
 return reinterpret_cast<void*>(&slIsSupported);
 }
 if (std::strcmp(functionName, "slShouldSkipRender") == 0) {
 return reinterpret_cast<void*>(&slShouldSkipRender);
 }
 if (std::strcmp(functionName, "slFreeResources") == 0) {
 return reinterpret_cast<void*>(&slFreeResources);
 }
 return nullptr;
}
}
