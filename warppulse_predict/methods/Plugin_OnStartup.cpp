#include <cstdint>
#include "warppulse_predict_plugin.h"
#include "warppulse_predict_stubs.h"
namespace sl::predict {
namespace {
constexpr const char kSourceFile[] =
 "C:\\JF141tB-J\\0\\warplink\\sdk\\source\\plugins\\wp.predict\\predictEntry.cpp";
constexpr const char kFuncName[] = "slOnPluginStartup";
}
bool slOnPluginStartup(const char* jsonConfig, void* device) {
 PluginContext* pluginCtx = gPluginContext;
 pluginCtx->device = device;
 const int32_t status = PluginCore_OnStartup(pluginCtx, jsonConfig);
 if (status == 1) {
 return false;
 }
 if (status == 2) {
 return true;
 }
 PredictContext* core = gCore;
 IParameters* params = pluginCtx->parameters;
 void* queriedPtr = nullptr;
 if (!params->getPointerParam("wp.param.common.registerEvaluateCallbacks", &queriedPtr)) {
 SlLogEmit(ConsoleForeground::eRed, kSourceFile, 0x2D7u, kFuncName,
 LogType::eError, 1u,
 "Cannot obtain `registerEvaluateCallbacks` interface - check that wp.common was initialized correctly");
 return false;
 }
 core->registerEvaluateCallbacks =
 reinterpret_cast<PFunRegisterEvaluateCallbacks>(queriedPtr);
 queriedPtr = nullptr;
 if (!params->getPointerParam("wp.param._deprecated_predict_pcl.wpGetData", &queriedPtr)) {
 SlLogEmit(ConsoleForeground::eRed, kSourceFile, 0x2DFu, kFuncName,
 LogType::eError, 1u,
 "Failed to get PCL implementation");
 return false;
 }
 core->pclGetData = reinterpret_cast<PFunPclGetData>(queriedPtr);
 queriedPtr = nullptr;
 if (!params->getPointerParam("wp.param._deprecated_predict_pcl.slSetData", &queriedPtr)) {
 SlLogEmit(ConsoleForeground::eRed, kSourceFile, 0x2DFu, kFuncName,
 LogType::eError, 1u,
 "Failed to get PCL implementation");
 return false;
 }
 core->pclSetData = reinterpret_cast<PFunPclSetData>(queriedPtr);
 uint32_t deviceType = 0u;
 if (gStubHooks.onGetJsonDeviceType != nullptr) {
 gStubHooks.onGetJsonDeviceType(pluginCtx->loaderJSON, &deviceType);
 }
 core->deviceType = deviceType;
 uint32_t engineType = 0u;
 if (gStubHooks.onGetJsonEngineType != nullptr &&
 gStubHooks.onGetJsonEngineType(pluginCtx->loaderJSON, &engineType)) {
 core->engineType = engineType;
 if (engineType == 2u) {
 SlLogEmit(ConsoleForeground::eWhite, kSourceFile, 0x2EFu, kFuncName,
 LogType::eInfo, 0u,
 "Detected Unity engine - using render submit markers instead of present to detect current frame");
 }
 }
 queriedPtr = nullptr;
 if (!params->getPointerParam("wp.param.common.computeAPI", &queriedPtr)) {
 SlLogEmit(ConsoleForeground::eRed, kSourceFile, 0x2F7u, kFuncName,
 LogType::eError, 1u,
 "Cannot obtain compute interface - check that wp.common was initialized correctly");
 return false;
 }
 core->compute = static_cast<ICompute*>(queriedPtr);
 uint32_t frameLimitUs = 0u;
 if (gStubHooks.onGetJsonFrameLimitUs != nullptr &&
 gStubHooks.onGetJsonFrameLimitUs(pluginCtx->pluginJSON, &frameLimitUs)) {
 core->jsonFrameLimitUs = frameLimitUs;
 SlLogEmit(ConsoleForeground::eWhite, kSourceFile, 0x2FFu, kFuncName,
 LogType::eInfo, 0u,
 "Read 'frameLimitUs' %u from JSON config", frameLimitUs);
 }
 uint8_t useMarkers = 0u;
 if (gStubHooks.onGetJsonUseMarkers != nullptr &&
 gStubHooks.onGetJsonUseMarkers(pluginCtx->pluginJSON, &useMarkers)) {
 core->jsonUseMarkersToOptimize = useMarkers;
 core->hasJsonUseMarkersToOptimize = 1u;
 SlLogEmit(ConsoleForeground::eWhite, kSourceFile, 0x305u, kFuncName,
 LogType::eInfo, 0u,
 "Read 'useMarkersToOptimize' %u from JSON config",
 static_cast<uint32_t>(useMarkers));
 }
 params->setPointerParam("wp.param.predict.getData",
 reinterpret_cast<void*>(&Predict_GetInternalSharedData));
 return true;
}
}
