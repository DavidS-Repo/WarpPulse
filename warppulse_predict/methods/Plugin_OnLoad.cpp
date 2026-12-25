#include <cstring>
#include "warppulse_predict_plugin.h"
#include "warppulse_predict_stubs.h"
namespace sl::predict {
bool slOnPluginLoad(IParameters* params,
 const char* loaderJSON,
 const char** pluginJSON) {
 if (gPluginLoaded == 0) {
 auto* ctx = static_cast<PluginContext*>(OperatorNew(sizeof(PluginContext)));
 auto* pluginJsonObj = static_cast<JsonValue*>(OperatorNew(0x10));
 JsonInitEmpty(pluginJsonObj, 0);
 auto* loaderJsonObj = static_cast<JsonValue*>(OperatorNew(0x10));
 JsonInitEmpty(loaderJsonObj, 0);
 auto* extConfigObj = static_cast<JsonValue*>(OperatorNew(0x10));
 JsonInitEmpty(extConfigObj, 0);
 MsvcSsoString tempName{};
 tempName.capacity = 0x0Fu;
 SsoStringAssign(&tempName, "wp.predict", 10u);
 std::memset(ctx, 0, sizeof(PluginContext));
 ctx->pluginName.capacity = 0x0Fu;
 ctx->exportedJson.capacity = 0x0Fu;
 if (&ctx->pluginName != &tempName) {
 SsoStringAssign(&ctx->pluginName, tempName.c_str(), tempName.size);
 }
 ctx->apiVersionMajor = 2u;
 ctx->apiVersionMinor = 0x0Cu;
 ctx->apiVersionBuild = 0u;
 ctx->versionFlags54 = 1u;
 ctx->device = nullptr;
 ctx->parameters = nullptr;
 ctx->extConfig = extConfigObj;
 ctx->loaderJSON = loaderJsonObj;
 ctx->pluginJSON = pluginJsonObj;
 gPluginContext = ctx;
 SsoStringFree(&tempName);
 void* coreMem = OperatorNew(sizeof(PredictContext));
 gCore = PredictContext_Ctor(coreMem);
 gPluginContext->parameters = params;
 if (!PluginCore_OnLoad(gPluginContext, loaderJSON, gEmbeddedJsonConfig.c_str())) {
 return false;
 }
 gPluginLoaded = 1u;
 JsonValue* extConfig = gPluginContext->extConfig;
 UpdateEmbeddedJson(extConfig);
 MsvcSsoString dumpedJson{};
 dumpedJson.capacity = 0x0Fu;
 MsvcSsoString* dumped = JsonDump(extConfig, &dumpedJson);
 SsoStringMoveAssign(&gPluginContext->exportedJson, dumped);
 SsoStringFree(&dumpedJson);
 }
 *pluginJSON = gPluginContext->exportedJson.c_str();
 return true;
}
}
