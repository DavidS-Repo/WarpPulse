#include "warppulse_warp_plugin_exports.h"
#include "warppulse_warp_plugin.h"
#include "warppulse_warp_stubs.h"
namespace {
using FnPredictGetShared = int32_t (*)(void* outSharedData);
using FnWpEvalCallback = uint32_t (*)(void* cmdList, void* handle, const char* name);
struct MockObj { void** vtable; };
struct PredictSharedLayout {
 sl::warppulse::BaseStructure base;
 void* fnSlot20;
 void* fnSlot28;
 void* fnSlot30;
 void* fnSlot38;
 void* fnSlot40;
 void* fnSlot48;
};
struct MockNgxContext {
 void* params;
 void* pad08;
 void* pad10;
 void* evaluateFeature;
};
sl::warppulse::WarpPulseContext g_ctx{};
sl::warppulse::PluginContext g_plug{};
void* g_paramVt[32]{};
MockObj g_paramObj{ g_paramVt };
void* g_computeVt[96]{};
MockObj g_computeObj{ g_computeVt };
void* g_cmdCtxVt[16]{};
MockObj g_cmdCtxObj{ g_cmdCtxVt };
void* g_wpParamVt[8]{};
MockObj g_wpParamObj{ g_wpParamVt };
MockNgxContext g_wpObj{};
uint8_t g_dummyMatrixBuf[0x40]{};
uint8_t g_dummyOutputRes[0x40]{};
FnPredictGetShared g_predictGetShared = nullptr;
FnWpEvalCallback g_wpEvalCb = nullptr;
void* g_wpHandle = nullptr;
int32_t g_pclMarkers = 0;
int32_t g_fenceWaits = 0;
int32_t g_wpEvals = 0;
bool g_initialized = false;
static void MockPclStatsMarker(uint32_t, int32_t) {
 ++g_pclMarkers;
}
static int32_t BridgePredictGetSharedData(sl::warppulse::PredictInternalSharedData* out, void*) {
 if (out == nullptr || g_predictGetShared == nullptr) {
 return 1;
 }
 PredictSharedLayout rShared{};
 rShared.base.next = nullptr;
 rShared.base.structType = sl::warppulse::kPredictInternalSharedDataGuid;
 rShared.base.structVersion = 6u;
 const int32_t status = g_predictGetShared(&rShared);
 if (status != 0) {
 return status;
 }
 out->fnSlot20 = rShared.fnSlot20;
 out->fnSlot28 = rShared.fnSlot28;
 out->fnSlot40 = rShared.fnSlot48;
 return 0;
}
static bool MockGetPointerParam(void*, const char*, void** outPtr) {
 *outPtr = reinterpret_cast<void*>(&BridgePredictGetSharedData);
 return true;
}
static int32_t MockSetPclMarker(void*, uint32_t, int32_t) {
 ++g_pclMarkers;
 return 0;
}
static int32_t MockWaitForFence(void*, void*, uint64_t, const void*) {
 ++g_fenceWaits;
 return 0;
}
static void MockSetVoidPointer(void*, const char*, void*) {}
static uint32_t MockNgxEvaluateFeature(void* cmdList, void*, const char* name) {
 ++g_wpEvals;
 if (g_wpEvalCb != nullptr) {
 return g_wpEvalCb(cmdList, g_wpHandle, name);
 }
 return 1u;
}
}
extern "C" {
WP_WARPPULSE_API void* wpGetPluginFunction(const char* functionName) {
 return sl::warppulse::wpGetPluginFunction(functionName);
}
WP_WARPPULSE_API uint32_t WarpPulse_Warp_InitContext(
 void* predictGetSharedDataFn,
 void* wpEvalCallback,
 void* wpFeatureHandle) {
 g_ctx = sl::warppulse::WarpPulseContext{};
 g_plug = sl::warppulse::PluginContext{};
 g_predictGetShared = reinterpret_cast<FnPredictGetShared>(predictGetSharedDataFn);
 g_wpEvalCb = reinterpret_cast<FnWpEvalCallback>(wpEvalCallback);
 g_wpHandle = wpFeatureHandle;
 g_pclMarkers = 0;
 g_fenceWaits = 0;
 g_wpEvals = 0;
 g_paramVt[0x38 / 8] = reinterpret_cast<void*>(&MockGetPointerParam);
 g_paramObj.vtable = g_paramVt;
 g_plug.parameters = reinterpret_cast<sl::warppulse::IParameters*>(&g_paramObj);
 g_computeVt[0x298 / 8] = reinterpret_cast<void*>(&MockSetPclMarker);
 g_computeObj.vtable = g_computeVt;
 g_cmdCtxVt[0x68 / 8] = reinterpret_cast<void*>(&MockWaitForFence);
 g_cmdCtxObj.vtable = g_cmdCtxVt;
 g_wpParamVt[0] = reinterpret_cast<void*>(&MockSetVoidPointer);
 g_wpParamObj.vtable = g_wpParamVt;
 g_wpObj = MockNgxContext{
 &g_wpParamObj, nullptr, nullptr,
 reinterpret_cast<void*>(&MockNgxEvaluateFeature),
 };
 g_ctx.compute = reinterpret_cast<sl::warppulse::ICompute*>(&g_computeObj);
 g_ctx.gameCmdCtx = reinterpret_cast<sl::warppulse::ICommandListContext*>(&g_cmdCtxObj);
 g_ctx.wpContext = reinterpret_cast<decltype(g_ctx.wpContext)>(&g_wpObj);
 g_ctx.wpFeatureHandle = wpFeatureHandle;
 g_ctx.asyncMatrixBuffer = g_dummyMatrixBuf;
 g_ctx.outputResource1150 = g_dummyOutputRes;
 g_ctx.setPclStatsMarker = reinterpret_cast<void*>(&MockPclStatsMarker);
 g_ctx.asyncMatrixWatchdogPending = 1u;
 sl::warppulse::gCore = &g_ctx;
 sl::warppulse::gPluginContext = &g_plug;
 g_initialized = true;
 return 1u;
}
WP_WARPPULSE_API int32_t WarpPulse_Warp_Evaluate(
 void* cmdList,
 uint32_t frameId) {
 void* cmdListArr[1] = { cmdList };
 return static_cast<int32_t>(
 sl::warppulse::EvaluateWarpPulse(nullptr, 1u, static_cast<int32_t>(frameId), cmdListArr));
}
WP_WARPPULSE_API void WarpPulse_Warp_GetStats(
 int32_t* outPclMarkers,
 int32_t* outFenceWaits,
 int32_t* outWpEvals,
 uint32_t* outHasPredictHandshake) {
 if (outPclMarkers) *outPclMarkers = g_pclMarkers;
 if (outFenceWaits) *outFenceWaits = g_fenceWaits;
 if (outWpEvals) *outWpEvals = g_wpEvals;
 if (outHasPredictHandshake) {
 *outHasPredictHandshake = (g_ctx.predictSharedFnA8 != nullptr) ? 1u : 0u;
 }
}
WP_WARPPULSE_API void WarpPulse_Warp_ShutdownContext(void) {
 if (g_initialized) {
 sl::warppulse::gCore = nullptr;
 sl::warppulse::gPluginContext = nullptr;
 g_initialized = false;
 }
}
}
