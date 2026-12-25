#include <cstdint>
#include <cstring>
#include "warppulse_warp_plugin.h"
#include "warppulse_warp_stubs.h"
namespace sl::warppulse {
namespace {
constexpr const char kSourceFile[] =
 "C:\\JF141tB-J\\0\\warplink\\sdk\\source\\plugins\\wp.warppulse\\warppulseEntry.cpp";
constexpr const char kFuncName[] = "slOnPluginStartup";
}
bool slOnPluginStartup(const char* jsonConfig, void* device) {
 PluginContext* pluginCtx = gPluginContext;
 pluginCtx->device = device;
 const int32_t coreStartupStatus = PluginCore_OnStartup(pluginCtx, jsonConfig);
 if (coreStartupStatus == 1) {
 return false;
 }
 if (coreStartupStatus == 2) {
 return true;
 }
 SlLogEmit(ConsoleForeground::eWhite, kSourceFile, 0x439u, kFuncName,
 LogType::eInfo, 0u, "WarpPulse on plugin startup called");
 WarpPulseContext* core = gCore;
 ViewportHandle defaultViewport{};
 defaultViewport.base.next = nullptr;
 defaultViewport.base.structType = kViewportHandleGuid;
 defaultViewport.base.structVersion = 1u;
 defaultViewport.value = 0u;
 defaultViewport.padding24 = 0u;
 auto* refBlock = static_cast<RefCountedViewportHandle*>(
 OperatorNew(sizeof(RefCountedViewportHandle)));
 refBlock->control.vftable = gViewportRefCountVftable;
 refBlock->control.uses = 1;
 refBlock->control.weaks = 1;
 refBlock->storage = defaultViewport;
 SharedViewportPtr tempViewport{&refBlock->storage, &refBlock->control};
 SharedViewportMoveAssign(&core->currentViewport, &tempViewport);
 RefCountRelease(tempViewport.rep);
 IParameters* params = gPluginContext->parameters;
 void* queriedPtr = nullptr;
 if (params->getPointerParam("wp.param.global.wpContext", &queriedPtr)) {
 core->wpContext = static_cast<NgxContext*>(queriedPtr);
 }
 if (core->wpContext == nullptr) {
 SlLogEmit(ConsoleForeground::eRed, kSourceFile, 0x441u, kFuncName,
 LogType::eError, 1u,
 "WP context is missing, please make sure WarpPulseContext "
 "feature is enabled and supported on the platform");
 return false;
 }
 queriedPtr = nullptr;
 if (!params->getPointerParam("wp.param.pcl.setPCLStatsMarker", &queriedPtr)) {
 SlLogEmit(ConsoleForeground::eRed, kSourceFile, 0x447u, kFuncName,
 LogType::eError, 1u,
 "Cannot obtain `setStatsMarkerFunc` interface - check that "
 "wp.pcl was initialized correctly");
 return false;
 }
 core->setPclStatsMarker = queriedPtr;
 const JsonValue* loaderJson = gPluginContext->loaderJSON;
 const uint8_t* typeNode = JsonAtKey(loaderJson, "deviceType");
 switch (*typeNode) {
 case 4u:
 case 5u:
 case 6u:
 case 7u:
 break;
 default: {
 const char* actualType = JsonTypeName(typeNode);
 ThrowJsonTypeError(0x12E, "type must be number, but is ", actualType);
 }
 }
 uint32_t deviceTypeRaw = 0u;
 const uint8_t* deviceTypeNode = JsonAtKeyChecked(loaderJson, "deviceType");
 JsonGetUInt32(deviceTypeNode, &deviceTypeRaw);
 core->deviceType = static_cast<RenderAPI>(deviceTypeRaw);
 queriedPtr = nullptr;
 if (!params->getPointerParam("wp.param.common.computeAPI", &queriedPtr)) {
 SlLogEmit(ConsoleForeground::eRed, kSourceFile, 0x454u, kFuncName,
 LogType::eError, 1u,
 "Cannot obtain compute interface - check that wp.common was "
 "initialized correctly");
 return false;
 }
 core->compute = static_cast<ICompute*>(queriedPtr);
 queriedPtr = nullptr;
 if (!params->getPointerParam("wp.param.common.registerEvaluateCallbacks", &queriedPtr)) {
 SlLogEmit(ConsoleForeground::eRed, kSourceFile, 0x45Du, kFuncName,
 LogType::eError, 1u,
 "Cannot obtain `registerEvaluateCallbacks` interface - check "
 "that wp.common was initialized correctly");
 return false;
 }
 core->registerEvaluateCallbacks =
 reinterpret_cast<PFunRegisterEvaluateCallbacks>(queriedPtr);
 core->registerEvaluateCallbacks(kFeatureWarpPulse,
 &WarpPulse_BeginEvaluation,
 &WarpPulse_EndEvaluation);
 if (core->deviceType != RenderAPI::eD3D11) {
 const ComputeStatus fenceStatus = core->compute->createFence(
 0u, 0u, &core->asyncMatrixFence, "wp.warppulse.asyncMatrix.fence");
 if (fenceStatus != ComputeStatus::eOk) {
 SlLogEmit(ConsoleForeground::eRed, kSourceFile, 0x474u, kFuncName,
 LogType::eError, 1u, "%s failed %d (%s)",
 "ctx.compute->createFence(sl::chi::eFenceFlagsNone, 0, "
 "ctx.asyncMatrixFence, \"wp.warppulse.asyncMatrix.fence\")",
 static_cast<int32_t>(fenceStatus),
 ComputeStatusToStr(fenceStatus));
 return false;
 }
 ResourceDescription bufferDesc{};
 bufferDesc.width = kAsyncMatrixBufferSize;
 bufferDesc.height = 1u;
 bufferDesc.nativeFormat = 0u;
 bufferDesc.format = 0u;
 bufferDesc.mips = 1u;
 bufferDesc.depth = 1u;
 bufferDesc.heapType = 2u;
 bufferDesc.creationMask = 1u;
 bufferDesc.visibilityMask = 0u;
 bufferDesc.state = 1u;
 bufferDesc.reserved28 = 0u;
 bufferDesc.flags = 4u;
 bufferDesc.debugName.size = 0u;
 bufferDesc.debugName.capacity = 0x0Fu;
 bufferDesc.debugName.buf[0] = '\0';
 const ComputeStatus bufStatus = core->compute->createBuffer(
 &bufferDesc, &core->asyncMatrixBuffer, "wp.warppulse.asyncMatrix.buffer");
 if (bufStatus != ComputeStatus::eOk) {
 SlLogEmit(ConsoleForeground::eRed, kSourceFile, 0x478u, kFuncName,
 LogType::eError, 1u, "%s failed %d (%s)",
 "ctx.compute->createBuffer(bufferDesc, ctx.asyncMatrixBuffer, "
 "\"wp.warppulse.asyncMatrix.buffer\")",
 static_cast<int32_t>(bufStatus),
 ComputeStatusToStr(bufStatus));
 ResourceDescription_Dtor(&bufferDesc);
 return false;
 }
 const ComputeStatus mapStatus = core->compute->mapResource(
 nullptr, core->asyncMatrixBuffer, &core->asyncMatrixMappedPtr,
 0u, 0u, kAsyncMatrixBufferSize);
 if (mapStatus != ComputeStatus::eOk) {
 SlLogEmit(ConsoleForeground::eRed, kSourceFile, 0x479u, kFuncName,
 LogType::eError, 1u, "%s failed %d (%s)",
 "ctx.compute->mapResource(nullptr, ctx.asyncMatrixBuffer, "
 "ctx.asyncMatrixMappedPtr, 0, 0, kAsyncMatrixBufferSize)",
 static_cast<int32_t>(mapStatus),
 ComputeStatusToStr(mapStatus));
 ResourceDescription_Dtor(&bufferDesc);
 return false;
 }
 auto* mappedRows = static_cast<Float4*>(core->asyncMatrixMappedPtr);
 Float4 row{};
 mappedRows[0] = *MakeFloat4(&row, 1.0f, 0.0f, 0.0f, 0.0f);
 mappedRows[1] = *MakeFloat4(&row, 0.0f, 1.0f, 0.0f, 0.0f);
 mappedRows[2] = *MakeFloat4(&row, 0.0f, 0.0f, 1.0f, 0.0f);
 mappedRows[3] = *MakeFloat4(&row, 0.0f, 0.0f, 0.0f, 1.0f);
 mappedRows[4] = *MakeFloat4(&row, 1.0f, 0.0f, 0.0f, 0.0f);
 mappedRows[5] = *MakeFloat4(&row, 0.0f, 1.0f, 0.0f, 0.0f);
 mappedRows[6] = *MakeFloat4(&row, 0.0f, 0.0f, 1.0f, 0.0f);
 mappedRows[7] = *MakeFloat4(&row, 0.0f, 0.0f, 0.0f, 1.0f);
 void* watcherMem = OperatorNew(0x138u);
 WorkerThread* watcher = AsyncMatrixWatcher_Ctor(watcherMem);
 WorkerThreadUniqueReset(&core->asyncMatrixWatcher, watcher);
 WorkerThread_QueueWatchdog(core->asyncMatrixWatcher,
 &AsyncMatrixWatchdog_Tick, core, true);
 ResourceDescription_Dtor(&bufferDesc);
 }
 QueryImGuiInterface(params, &core->ui);
 if (core->ui != nullptr) {
 core->ui->setEnabled(false);
 }
 DebugHotkeyEntry hotkeyDefs[3]{};
 hotkeyDefs[0].keyName = "show-debug-ui";
 hotkeyDefs[0].description = "Show Debug UI (ctrl shift home)";
 hotkeyDefs[0].toggleFlag = &core->showDebugUi;
 MakeVirtKey(&hotkeyDefs[0].key, 0x24u , 1u, 0u);
 hotkeyDefs[1].keyName = "warppulse-active";
 hotkeyDefs[1].description = "WarpPulse Active (shift alt 1)";
 hotkeyDefs[1].toggleFlag = &core->warppulseActive;
 MakeVirtKey(&hotkeyDefs[1].key, 0x31u , 0u, 1u);
 hotkeyDefs[2].keyName = "present-render";
 hotkeyDefs[2].description = "Present Render (shift alt 2)";
 hotkeyDefs[2].toggleFlag = &core->presentRender;
 MakeVirtKey(&hotkeyDefs[2].key, 0x32u , 0u, 1u);
 HotkeyVectorAssign(&core->hotkeys, hotkeyDefs, hotkeyDefs + 3);
 for (DebugHotkeyEntry* it = core->hotkeys.first; it != core->hotkeys.last; ++it) {
 gKeyboardInterface->registerKey(it->keyName, &it->key);
 }
 return true;
}
}
