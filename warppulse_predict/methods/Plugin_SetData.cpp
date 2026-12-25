#include <cstdint>
#include "warppulse_predict_plugin.h"
#include "warppulse_predict_stubs.h"
namespace sl::predict {
namespace {
constexpr const char kSourceFile[] =
 "C:\\JF141tB-J\\0\\warplink\\sdk\\source\\plugins\\wp.predict\\predictEntry.cpp";
constexpr const char kFuncName[] = "slSetData";
struct PclMarkerStruct {
 BaseStructure base;
 uint32_t marker;
 uint32_t pad24;
};
}
Result slSetData(const BaseStructure* inputs, void* cmdList) {
 PredictContext* core = gCore;
 ICompute* compute = core->compute;
 if (compute == nullptr) {
 SlLogEmit(ConsoleForeground::eYellow, kSourceFile, 0x13Cu, kFuncName,
 LogType::eWarn, 1u, "Predict: no compute interface");
 return Result::eErrorInvalidCall;
 }
 const PredictMarkerStruct* markerNode = nullptr;
 const PredictOptions* optionsNode = nullptr;
 IFrameToken* frameToken = nullptr;
 for (const BaseStructure* cur = inputs; cur != nullptr; cur = cur->next) {
 if (cur->structType == kPredictMarkerGuid && markerNode == nullptr) {
 markerNode = reinterpret_cast<const PredictMarkerStruct*>(cur);
 }
 if (cur->structType == kPredictOptionsGuid && optionsNode == nullptr) {
 optionsNode = reinterpret_cast<const PredictOptions*>(cur);
 }
 if (cur->structType == kFrameTokenGuid && frameToken == nullptr) {
 frameToken = reinterpret_cast<IFrameToken*>(
 const_cast<BaseStructure*>(cur) - 0);
 frameToken = reinterpret_cast<IFrameToken*>(
 const_cast<uint8_t*>(reinterpret_cast<const uint8_t*>(cur) - 8));
 }
 }
 if (markerNode == nullptr || frameToken == nullptr) {
 if (optionsNode == nullptr) {
 SlLogEmit(ConsoleForeground::eYellow, kSourceFile, 0x18Au, kFuncName,
 LogType::eWarn, 1u, "Predict: no consts");
 return Result::eErrorInvalidParameter;
 }
 if (core->lowLatencyAvailable == 0u &&
 (optionsNode->mode == 1u || optionsNode->mode == 2u)) {
 if ((gNonNvidiaWarnedOnce & 1u) == 0u) {
 gNonNvidiaWarnedOnce |= 1u;
 SlLogEmit(ConsoleForeground::eYellow, kSourceFile, 0x192u, kFuncName,
 LogType::eWarn, 0u,
 "Low-latency modes are only supported on WarpPulse Labs hardware through Predict, collecting latency stats only");
 }
 }
 uint16_t vk = 0u;
 if (optionsNode->virtualKey != 0u) {
 if (optionsNode->virtualKey == 0x7Cu ||
 optionsNode->virtualKey == 0x7Du ||
 optionsNode->virtualKey == 0x7Eu) {
 vk = optionsNode->virtualKey;
 } else {
 SlLogEmit(ConsoleForeground::eRed, kSourceFile, 0x1A0u, kFuncName,
 LogType::eError, 1u,
 "Latency virtual key can only be assigned to VK_F13, VK_F14 or VK_F15");
 return Result::eErrorInvalidKey;
 }
 }
 struct PclOptionsStruct {
 BaseStructure base;
 uint16_t virtualKey;
 uint16_t pad22;
 uint32_t idThread;
 } pclOpts{};
 pclOpts.base.next = nullptr;
 pclOpts.base.structType = kPclOptionsGuid;
 pclOpts.base.structVersion = 1u;
 pclOpts.virtualKey = vk;
 pclOpts.idThread = optionsNode->idThread;
 const int32_t pclStatus = core->pclSetData(&pclOpts.base, cmdList);
 if (pclStatus != 0) {
 SlLogEmit(ConsoleForeground::eYellow, kSourceFile, 0x1A9u, kFuncName,
 LogType::eWarn, 0u, "Predict-PCL: PCLSetData failed %d", pclStatus);
 return static_cast<Result>(pclStatus);
 }
 core->constants = *optionsNode;
 core->lowLatencyActive = (optionsNode->mode != 0u) ? 1u : 0u;
 if (core->lowLatencyAvailable != 0u) {
 const int32_t sleepRc = compute->setSleepMode(&core->constants);
 if (sleepRc != 0) {
 SlLogEmit(ConsoleForeground::eRed, kSourceFile, 0x1BEu, kFuncName,
 LogType::eError, 1u, "%s failed %d (%s)",
 "ctx.compute->setSleepMode(ctx.constants)",
 sleepRc, ComputeStatusToStr(sleepRc));
 }
 }
 return Result::eOk;
 }
 const uint32_t marker = markerNode->marker;
 if (marker == 0x1000u) {
 if (core->lowLatencyAvailable != 0u) {
 const int32_t sleepRc = compute->sleep();
 core->lowLatencyAvailable = (sleepRc == 0) ? 1u : 0u;
 }
 return Result::eOk;
 }
 if (core->lowLatencyAvailable != 0u) {
 if (marker != 8u && (marker != 7u || core->flashIndicatorDriverControlled != 0u)) {
 const uint32_t frameId = frameToken->getFrameIndex();
 const int32_t mrkRc = compute->setPredictMarker(marker, frameId);
 if (mrkRc != 0) {
 SlLogEmit(ConsoleForeground::eRed, kSourceFile, 0x161u, kFuncName,
 LogType::eError, 1u, "%s failed %d (%s)",
 "ctx.compute->setPredictMarker(pcl_marker, *frame)",
 mrkRc, ComputeStatusToStr(mrkRc));
 }
 }
 }
 if (marker == 4u || (core->engineType == 2u && marker == 3u)) {
 IParameters* params = gPluginContext->parameters;
 params->setUIntParam("wp.param.latency.markerPresentFrame",
 frameToken->getFrameIndex());
 if (core->lowLatencyActive != 0u) {
 uint32_t finishedFrame = 0u;
 const int32_t fiRc = compute->getFinishedFrameIndex(&finishedFrame);
 if (fiRc != 0) {
 SlLogEmit(ConsoleForeground::eRed, kSourceFile, 0x176u, kFuncName,
 LogType::eError, 1u, "%s failed %d (%s)",
 "ctx.compute->getFinishedFrameIndex(frame)",
 fiRc, ComputeStatusToStr(fiRc));
 }
 params->setUIntParam("wp.param.latency.frame", finishedFrame + 1u);
 }
 }
 PclMarkerStruct pclMarker{};
 pclMarker.base.next = frameToken->asBaseStructure();
 pclMarker.base.structType = kPclMarkerGuid;
 pclMarker.base.structVersion = 1u;
 pclMarker.marker = marker;
 const int32_t pclRc = core->pclSetData(&pclMarker.base, cmdList);
 if (pclRc != 0) {
 SlLogEmit(ConsoleForeground::eYellow, kSourceFile, 0x181u, kFuncName,
 LogType::eWarn, 0u, "Predict-PCL: PCLSetData failed %d", pclRc);
 return static_cast<Result>(pclRc);
 }
 return Result::eOk;
}
}
