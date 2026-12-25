#include <cstdint>
#include "warppulse_predict_plugin.h"
#include "warppulse_predict_stubs.h"
namespace sl::predict {
namespace {
constexpr const char kSourceFile[] =
 "C:\\JF141tB-J\\0\\warplink\\sdk\\source\\plugins\\wp.predict\\predictEntry.cpp";
constexpr const char kFuncName[] = "wpGetData";
}
Result wpGetData(void* cmdList, BaseStructure* outputs, void* params) {
 if (gPluginContext->parameters == nullptr || gPluginContext->device == nullptr) {
 return Result::eErrorNotInitialized;
 }
 PredictContext* core = gCore;
 for (BaseStructure* cur = outputs; cur != nullptr;
 cur = const_cast<BaseStructure*>(cur->next)) {
 if (cur->structType == kPredictStateGuid) {
 auto* state = reinterpret_cast<PredictState*>(cur);
 if (core->compute != nullptr && core->lowLatencyAvailable != 0u) {
 const int32_t latRc = core->compute->getLatencyReport(state);
 core->lowLatencyAvailable = (latRc == 0) ? 1u : 0u;
 const int32_t slpRc = core->compute->getSleepStatus(state);
 core->latencyReportAvailable = (slpRc == 0) ? 1u : 0u;
 }
 state->lowLatencyAvailable = core->lowLatencyAvailable;
 state->latencyReportAvailable = core->latencyReportAvailable;
 state->flashIndicatorDriverControlled = core->flashIndicatorDriverControlled;
 struct PclStateStruct {
 BaseStructure base;
 uint32_t statsWindowMessage;
 uint32_t pad24;
 } pclState{};
 pclState.base.next = nullptr;
 pclState.base.structType = kPclStateGuid;
 pclState.base.structVersion = 1u;
 const int32_t pclRc = core->pclGetData(cmdList, &pclState.base, params);
 if (pclRc == 0) {
 state->statsWindowMessage = pclState.statsWindowMessage;
 return Result::eOk;
 }
 SlLogEmit(ConsoleForeground::eYellow, kSourceFile, 0x1E2u, kFuncName,
 LogType::eWarn, 0u, "Predict-PCL: PCLGetData failed %d", pclRc);
 return static_cast<Result>(pclRc);
 }
 }
 return Result::eErrorInvalidParameter;
}
}
