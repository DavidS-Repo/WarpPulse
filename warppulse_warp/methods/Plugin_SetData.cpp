#include <cstdint>
#include "warppulse_warp_plugin.h"
#include "warppulse_warp_stubs.h"
namespace sl::warppulse {
namespace {
constexpr const char kSourceFile[] =
 "C:\\JF141tB-J\\0\\warplink\\sdk\\source\\plugins\\wp.warppulse\\warppulseEntry.cpp";
}
Result slSetData(const BaseStructure* inputs) {
 WarpPulseContext* core = gCore;
 const BaseStructure* optionsNode = inputs;
 while (optionsNode != nullptr && optionsNode->structType != kWarpPulseOptionsGuid) {
 optionsNode = optionsNode->next;
 }
 const BaseStructure* viewportNode = inputs;
 while (viewportNode != nullptr && viewportNode->structType != kViewportHandleGuid) {
 viewportNode = viewportNode->next;
 }
 if (optionsNode == nullptr || viewportNode == nullptr) {
 SlLogEmit(ConsoleForeground::eRed, kSourceFile, 0x517u, "slSetData",
 LogType::eError, 1u, "Invalid parameter");
 return Result::eErrorInvalidParameter;
 }
 auto* refBlock = static_cast<RefCountedViewportHandle*>(
 OperatorNew(sizeof(RefCountedViewportHandle)));
 refBlock->control.vftable = gViewportRefCountVftable;
 refBlock->control.uses = 1;
 refBlock->control.weaks = 1;
 refBlock->storage = *reinterpret_cast<const ViewportHandle*>(viewportNode);
 SharedViewportPtr tempViewport{&refBlock->storage, &refBlock->control};
 SharedViewportMoveAssign(&core->currentViewport, &tempViewport);
 RefCountRelease(tempViewport.rep);
 if (core->evalCmdCtx == nullptr &&
 core->presentCmdCtx == nullptr &&
 core->viewportHook != nullptr) {
 core->viewportHook(core->currentViewport.ptr, nullptr, nullptr, nullptr);
 }
 const auto* opts = reinterpret_cast<const WarpPulseOptions*>(optionsNode);
 const uint8_t active = opts->warppulseActive;
 core->options.warppulseActive = active;
 if (opts->base.structVersion > 1u) {
 core->optionV2Field28 = opts->optionV2Field28;
 }
 if (opts->base.structVersion > 2u) {
 core->options.optionV3Field30 = opts->optionV3Field30;
 }
 if (active != 0u) {
 ImGuiInterface* ui = core->ui;
 core->activeFlag110C = 1u;
 if (ui != nullptr) {
 const bool wantEnabled = (core->field20 == nullptr);
 if (ui->isEnabled() != wantEnabled) {
 ui->setEnabled(wantEnabled);
 if (ui->getCurrentContext() != nullptr) {
 ui->setCurrentContext(nullptr);
 }
 }
 }
 }
 return Result::eOk;
}
}
