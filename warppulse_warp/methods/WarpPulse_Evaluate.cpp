#include <cstdint>
#include <cstring>
#include "warppulse_warp_stubs.h"
namespace sl::warppulse {
namespace {
constexpr const char kSourceFile[] =
 "C:\\JF141tB-J\\0\\warplink\\sdk\\source\\plugins\\wp.warppulse\\eval.cpp";
constexpr const char kFuncName[] = "evaluateWarpPulse";
using PFunPredictGetData = int32_t (*)(PredictInternalSharedData* outData, void* inputs);
using PFunRegisterCameraCb = void (*)(void (*cb)(uint32_t, const void*));
using PFunSetPclStatsMarker = void (*)(uint32_t marker, int32_t frameId);
using PFunErrorCallback = void (*)(const uint32_t* errorCode);
}
Result EvaluateWarpPulse(void* evalCtx,
 uint32_t cmdListCount,
 int32_t frameId,
 void** cmdLists) {
 WarpPulseContext* core = gCore;
 if (core->predictSharedFnA8 == nullptr) {
 const char* key = GetPredictGetDataParamKey();
 void* fnPtr = nullptr;
 const bool found =
 gPluginContext->parameters->getPointerParam(key, &fnPtr);
 if (!found || fnPtr == nullptr) {
 SlLogEmit(ConsoleForeground::eRed, kSourceFile, 0x135u, kFuncName,
 LogType::eError, 1u,
 "Feature kFeaturePredict is not sharing required data");
 WarpPulse_EvaluateCleanup(evalCtx);
 return Result::eErrorInvalidIntegration;
 }
 PredictInternalSharedData sharedData{};
 sharedData.base.next = nullptr;
 sharedData.base.structType = kPredictInternalSharedDataGuid;
 sharedData.base.structVersion = 6u;
 auto predictGetData = reinterpret_cast<PFunPredictGetData>(fnPtr);
 const int32_t status = predictGetData(&sharedData, nullptr);
 if (status != 0) {
 SlLogEmit(ConsoleForeground::eRed, kSourceFile, 0x13Bu, kFuncName,
 LogType::eError, 1u,
 "Feature kFeaturePredict is not sharing required data, status %u",
 static_cast<uint32_t>(status));
 WarpPulse_EvaluateCleanup(evalCtx);
 return Result::eErrorInvalidIntegration;
 }
 if (sharedData.base.structVersion > 1u) {
 core->predictSharedFnA8 = sharedData.fnSlot20;
 }
 if (sharedData.base.structVersion > 2u) {
 core->viewportHook =
 reinterpret_cast<PFunViewportHook>(sharedData.fnSlot28);
 }
 if (sharedData.base.structVersion > 5u) {
 core->predictRegisterCameraCb = sharedData.fnSlot40;
 }
 if (core->predictRegisterCameraCb != nullptr) {
 auto registerCb =
 reinterpret_cast<PFunRegisterCameraCb>(core->predictRegisterCameraCb);
 registerCb(&WarpPulse_OnPredictCameraData);
 }
 }
 auto setPclStats = reinterpret_cast<PFunSetPclStatsMarker>(core->setPclStatsMarker);
 core->compute->setPclMarker(0x10u, frameId);
 setPclStats(0x10u, frameId);
 core->compute->setPclMarker(0x12u, frameId);
 setPclStats(0x12u, frameId);
 VulkanResourceView matrixVkView{};
 void* matrixBufferParam = nullptr;
 if (core->deviceType == RenderAPI::eVulkan) {
 WarpPulse_BuildVulkanResourceView(core, core->asyncMatrixBuffer, &matrixVkView);
 matrixBufferParam = &matrixVkView;
 } else {
 matrixBufferParam = *reinterpret_cast<void**>(
 static_cast<uint8_t*>(core->asyncMatrixBuffer) + 0x28);
 }
 core->wpContext->getParams()->setVoidPointer("WarpPulse.MatrixBuffer",
 matrixBufferParam);
 WarpPulse_PrepareFrameInputs(core, frameId, true, evalCtx);
 for (uint32_t i = 0; i < cmdListCount; ++i) {
 void* cmdList = cmdLists[i];
 if (core->wpContext == nullptr || core->wpFeatureHandle == nullptr) {
 SlLogEmit(ConsoleForeground::eRed, kSourceFile, 0x1AEu, kFuncName,
 LogType::eError, 1u,
 "Error during WarpPulse evaluate");
 if (core->optionV2Field28 != 0u) {
 const uint32_t errCode = 1u;
 auto errCb = reinterpret_cast<PFunErrorCallback>(core->optionV2Field28);
 errCb(&errCode);
 }
 } else {
 VulkanResourceView outputVkView{};
 void* outputParam = nullptr;
 if (core->deviceType == RenderAPI::eVulkan) {
 WarpPulse_BuildVulkanResourceView(core, core->outputResource1150,
 &outputVkView);
 outputParam = &outputVkView;
 } else {
 outputParam = *reinterpret_cast<void**>(
 static_cast<uint8_t*>(core->outputResource1150) + 0x28);
 }
 core->wpContext->getParams()->setVoidPointer("Output", outputParam);
 core->wpContext->evaluateFeature(cmdList, core->wpFeatureHandle,
 "wp.warppulse");
 }
 if (core->asyncMatrixWatchdogPending != 0) {
 const int lockErr = MtxLock(&core->asyncMatrixMutex);
 if (lockErr != 0) {
 ThrowCError(lockErr);
 }
 core->asyncMatrixFencePending = 1u;
 core->asyncMatrixFenceValue = static_cast<uint64_t>(frameId + 1);
 MtxUnlock(&core->asyncMatrixMutex);
 }
 }
 setPclStats(0x13u, frameId);
 core->compute->setPclMarker(0x13u, frameId);
 core->compute->setPclMarker(0x0Fu, frameId + 1);
 setPclStats(0x0Fu, frameId + 1);
 WarpPulse_EvaluateCleanup(evalCtx);
 return Result::eOk;
}
}
