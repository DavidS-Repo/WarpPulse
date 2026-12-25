#include <cstdint>
#include "warppulse_warp_plugin.h"
#include "warppulse_warp_stubs.h"
namespace sl::warppulse {
void slOnPluginShutdown() {
 WarpPulseContext* core = gCore;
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
 core->registerEvaluateCallbacks(kFeatureWarpPulse, nullptr, nullptr);
 FlushThreads(core);
 ClearBuffers(core);
 core->compute->releaseObject80(core->computeObject80);
 core->computeObject80 = nullptr;
 core->compute->destroyFence(&core->fence1158);
 if (core->asyncMatrixWatcher != nullptr) {
 WorkerThread* watcher = core->asyncMatrixWatcher;
 WorkerThread_Flush(watcher);
 WorkerThread* toDelete = core->asyncMatrixWatcher;
 core->asyncMatrixWatcher = nullptr;
 if (toDelete != nullptr) {
 WorkerThread_Delete(watcher, toDelete);
 }
 }
 if (core->asyncMatrixFence != nullptr) {
 core->compute->signalCPUFence(core->asyncMatrixFence, 0xFFFFFFFFFFFFFFFFULL);
 core->compute->destroyFence(&core->asyncMatrixFence);
 core->asyncMatrixFence = nullptr;
 }
 if (core->asyncMatrixBuffer != nullptr) {
 if (core->asyncMatrixMappedPtr != nullptr) {
 core->compute->unmapResource(nullptr, core->asyncMatrixBuffer, 0u);
 core->asyncMatrixMappedPtr = nullptr;
 }
 core->compute->destroyResource(core->asyncMatrixBuffer, 3u);
 core->asyncMatrixBuffer = nullptr;
 }
 if (core->compute != nullptr) {
 if (core->gameCmdCtx != nullptr) {
 core->gameCmdCtx->flushAll();
 core->compute->destroyCommandListContext(core->gameCmdCtx);
 }
 core->gameCmdCtx = nullptr;
 if (core->evalCmdCtx == nullptr) {
 if (core->presentCmdCtx == nullptr && core->viewportHook != nullptr) {
 core->viewportHook(core->currentViewport.ptr, nullptr, nullptr, nullptr);
 }
 }
 if (core->evalCmdCtx != nullptr) {
 core->evalCmdCtx->flushAll();
 core->compute->destroyCommandListContext(core->evalCmdCtx);
 core->evalCmdCtx = nullptr;
 }
 if (core->presentCmdCtx != nullptr) {
 core->presentCmdCtx->flushAll();
 core->compute->destroyCommandListContext(core->presentCmdCtx);
 core->presentCmdCtx = nullptr;
 }
 if (core->evalCmdQueue != nullptr) {
 core->compute->destroyCommandQueue(core->evalCmdQueue);
 core->evalCmdQueue = nullptr;
 }
 if (core->presentCmdQueue != nullptr) {
 core->compute->destroyCommandQueue(core->presentCmdQueue);
 core->presentCmdQueue = nullptr;
 }
 if (core->deviceType == RenderAPI::eVulkan) {
 core->compute->destroyCommandQueue(core->gameCmdQueue);
 core->gameCmdQueue = nullptr;
 }
 }
 if (core->wpFeatureHandle != nullptr) {
 core->wpContext->releaseFeature(core->wpFeatureHandle, "wp.warppulse");
 core->wpFeatureHandle = nullptr;
 }
 core->presentThread = nullptr;
 core->evalThread = nullptr;
}
}
