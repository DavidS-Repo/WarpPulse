#include <cstdint>
#include <cstring>
#include "warppulse_warp_plugin.h"
#include "warppulse_warp_stubs.h"
namespace sl::warppulse {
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
 tempName.size = 0;
 tempName.capacity = 0x0Fu;
 tempName.buf[0] = '\0';
 SsoStringAssign(&tempName, "wp.warppulse", 0x0Cu);
 std::memset(ctx, 0, sizeof(PluginContext));
 ctx->pluginName.capacity = 0x0Fu;
 ctx->exportedJson.capacity = 0x0Fu;
 if (&ctx->pluginName != &tempName) {
 SsoStringAssign(&ctx->pluginName, tempName.c_str(), tempName.size);
 }
 ctx->apiVersionMajor = 2u;
 ctx->apiVersionMinor = 0x0Cu;
 ctx->apiVersionBuild = 0u;
 ctx->reserved4C = 0u;
 ctx->reserved50 = 0u;
 ctx->versionFlags54 = 1u;
 ctx->device = nullptr;
 ctx->parameters = nullptr;
 ctx->extConfig = extConfigObj;
 ctx->loaderJSON = loaderJsonObj;
 ctx->pluginJSON = pluginJsonObj;
 gPluginContext = ctx;
 SsoStringFree(&tempName);
 void* coreMem = OperatorNew(sizeof(WarpPulseContext));
 gCore = WarpPulseContext_Ctor(coreMem);
 gPluginContext->parameters = params;
 const char* embeddedJson = gEmbeddedJsonConfig.c_str();
 if (!PluginCore_OnLoad(gPluginContext, loaderJSON, embeddedJson)) {
 return false;
 }
 gPluginLoaded = 1u;
 JsonValue* extConfig = gPluginContext->extConfig;
 UpdateEmbeddedJson(extConfig);
 MsvcSsoString dumpedJson{};
 dumpedJson.size = 0;
 dumpedJson.capacity = 0x0Fu;
 dumpedJson.buf[0] = '\0';
 MsvcSsoString* dumped = JsonDump(extConfig, &dumpedJson);
 SsoStringMoveAssign(&gPluginContext->exportedJson, dumped);
 SsoStringFree(&dumpedJson);
 }
 *pluginJSON = gPluginContext->exportedJson.c_str();
 return true;
}
}
