#include "warppulse_predict_plugin.h"
#include "warppulse_predict_stubs.h"
namespace sl::predict {
void slOnPluginShutdown() {
 gCore->registerEvaluateCallbacks(kFeaturePredict, nullptr, nullptr);
 PluginContext* pluginCtx = gPluginContext;
 SlLogEmit(ConsoleForeground::eWhite,
 "C:\\JF141tB-J\\0\\warplink\\sdk\\source\\core\\wp.plugin\\plugin.cpp",
 0x158u, "onShutdown", LogType::eInfo, 0u,
 "Shutting down plugin %s", pluginCtx->pluginName.c_str());
 OperatorDelete(pluginCtx->extConfig);
 OperatorDelete(pluginCtx->loaderJSON);
 OperatorDelete(pluginCtx->pluginJSON);
 pluginCtx->extConfig = nullptr;
 pluginCtx->loaderJSON = nullptr;
 pluginCtx->pluginJSON = nullptr;
}
}
