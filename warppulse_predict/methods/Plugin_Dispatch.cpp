#include <cstring>
#include "warppulse_predict_plugin.h"
namespace sl::predict {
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
 if (std::strcmp(functionName, "wpGetData") == 0) {
 return reinterpret_cast<void*>(&wpGetData);
 }
 if (std::strcmp(functionName, "slPredictGetState") == 0) {
 return reinterpret_cast<void*>(&slPredictGetState);
 }
 if (std::strcmp(functionName, "slPredictSetMarker") == 0) {
 return reinterpret_cast<void*>(&slPredictSetMarker);
 }
 if (std::strcmp(functionName, "slPredictSleep") == 0) {
 return reinterpret_cast<void*>(&slPredictSleep);
 }
 if (std::strcmp(functionName, "slPredictSetOptions") == 0) {
 return reinterpret_cast<void*>(&slPredictSetOptions);
 }
 if (std::strcmp(functionName, "slPredictSetCameraData") == 0) {
 return reinterpret_cast<void*>(&slPredictSetCameraData);
 }
 if (std::strcmp(functionName, "slPredictGetPredictedCameraData") == 0) {
 return reinterpret_cast<void*>(&slPredictGetPredictedCameraData);
 }
 return nullptr;
}
}
