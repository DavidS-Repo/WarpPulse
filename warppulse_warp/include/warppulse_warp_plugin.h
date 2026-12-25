#pragma once
#include <cstdint>
#include "warppulse_warp_types.h"
namespace sl::warppulse {
using PFunSlGetPluginFunction = void* (*)(const char* functionName);
using PFunSlOnPluginLoad = bool (*)(IParameters* params,
 const char* loaderJSON,
 const char** pluginJSON);
using PFunSlOnPluginStartup = bool (*)(const char* jsonConfig, void* device);
using PFunSlOnPluginShutdown = void (*)();
using PFunSlSetData = Result (*)(const BaseStructure* inputs);
using PFunSlWarpPulseSetOptions = Result (*)(const ViewportHandle* viewport,
 const WarpPulseOptions* options);
using PFunSlWarpPulsePreSubmit = Result (*)(void* gameCmdQueue);
using PFunSlIsSupported = Result (*)(const void* adapterInfo);
using PFunSlShouldSkipRender = int32_t (*)(bool* outShouldSkip);
using PFunSlFreeResources = Result (*)();
void* wpGetPluginFunction(const char* functionName);
bool slOnPluginLoad(IParameters* params,
 const char* loaderJSON,
 const char** pluginJSON);
bool slOnPluginStartup(const char* jsonConfig, void* device);
void slOnPluginShutdown();
Result slSetData(const BaseStructure* inputs);
Result slWarpPulseSetOptions(const ViewportHandle* viewport,
 const WarpPulseOptions* options);
Result slWarpPulsePreSubmit(void* gameCmdQueue);
Result slIsSupported(const void* adapterInfo);
int32_t slShouldSkipRender(bool* outShouldSkip);
Result slFreeResources();
}
