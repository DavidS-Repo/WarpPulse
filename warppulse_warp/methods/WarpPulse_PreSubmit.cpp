#include <cstdint>
#include <cstring>
#include "warppulse_warp_plugin.h"
#include "warppulse_warp_stubs.h"
namespace sl::warppulse {
namespace {
constexpr const char kSourceFile[] =
 "C:\\JF141tB-J\\0\\warplink\\sdk\\source\\plugins\\wp.warppulse\\warppulseEntry.cpp";
constexpr const char kFuncName[] = "slWarpPulsePreSubmit";
}
Result slWarpPulsePreSubmit(void* gameCmdQueue) {
 WarpPulseContext* core = gCore;
 MtxStorage* mutex = &core->asyncMatrixMutex;
 const int lockErr = MtxLock(mutex);
 if (lockErr != 0) {
 ThrowCError(lockErr);
 }
 Result result = Result::eOk;
 if (core->asyncMatrixFencePending == 0u) {
 MtxUnlock(mutex);
 return result;
 }
 if (core->gameCmdCtx == nullptr && core->gameCmdQueue == nullptr) {
 if (gameCmdQueue == nullptr) {
 SlLogEmit(ConsoleForeground::eYellow, kSourceFile, 0x55Du, kFuncName,
 LogType::eWarn, 0u,
 "slWarpPulsePreSubmit: No game command queue provided");
 MtxUnlock(mutex);
 return Result::eErrorInvalidParameter;
 }
 void* queueForCtx = gameCmdQueue;
 if (core->deviceType != RenderAPI::eVulkan) {
 core->gameCmdQueue = gameCmdQueue;
 } else {
 VkQueueFamilyInfo vkInfo{};
 const int32_t queryErr =
 core->compute->getVkQueueFamilyInfo(gameCmdQueue, &vkInfo);
 if (queryErr != 0) {
 SlLogEmit(ConsoleForeground::eRed, kSourceFile, 0x567u, kFuncName,
 LogType::eError, 1u,
 "slWarpPulsePreSubmit: Invalid VK app queue - %p!",
 gameCmdQueue);
 MtxUnlock(mutex);
 return Result::eErrorInvalidIntegration;
 }
 auto* desc = static_cast<VkCommandQueueDesc*>(
 OperatorNew(sizeof(VkCommandQueueDesc)));
 std::memset(desc, 0, sizeof(VkCommandQueueDesc));
 desc->base.next = nullptr;
 desc->base.structType = kVkCommandQueueMagicGuid;
 desc->base.structVersion = 1u;
 desc->queueType = 2u;
 desc->nativeQueue = gameCmdQueue;
 desc->field30 = 0u;
 desc->field38 = 0u;
 desc->field40 = 0xFFFFFFFFu;
 desc->invertedFlag00 = (~vkInfo.flags00) & 1u;
 desc->queueFamilyIndex = vkInfo.queueFamilyIndex;
 desc->queueIndex = vkInfo.queueIndex;
 core->gameCmdQueue = desc;
 queueForCtx = desc;
 }
 core->compute->createCommandListContext(
 queueForCtx, 3u, &core->gameCmdCtx, "wp.warppulse.game-ctx");
 }
 if (core->gameCmdCtx != nullptr) {
 const SourceLocation loc{kSourceFile, 0x57Au, 0u};
 core->gameCmdCtx->waitForFence(
 core->asyncMatrixFence, core->asyncMatrixFenceValue, &loc);
 core->asyncMatrixFencePending = 0u;
 core->asyncMatrixFenceValue = 0u;
 result = Result::eOk;
 } else {
 SlLogEmit(ConsoleForeground::eYellow, kSourceFile, 0x577u, kFuncName,
 LogType::eWarn, 0u,
 "slWarpPulsePreSubmit: No game command context available to "
 "wait for async matrix fence");
 result = Result::eErrorInvalidIntegration;
 }
 MtxUnlock(mutex);
 return result;
}
}
