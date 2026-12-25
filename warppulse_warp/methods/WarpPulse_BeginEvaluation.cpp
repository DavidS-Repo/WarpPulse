#include <cstdint>
#include "warppulse_warp_stubs.h"
namespace sl::warppulse {
namespace {
constexpr const char kSourceFile[] =
 "C:\\JF141tB-J\\0\\warplink\\sdk\\source\\plugins\\wp.warppulse\\warppulseEntry.cpp";
constexpr const char kFuncName[] = "warppulseBeginEvaluation";
constexpr uint32_t kWpFeatureWarpPulse = 0x0Fu;
}
uint32_t WarpPulse_BeginEvaluation(void* cmdList,
 const void* frameToken,
 const void* params) {
 WarpPulseContext* core = gCore;
 if (core->wpContext == nullptr) {
 return static_cast<uint32_t>(Result::eOk);
 }
 const uint32_t viewportId = core->currentViewport.ptr->value;
 const uint32_t frameIndex = *reinterpret_cast<const uint32_t*>(
 static_cast<const uint8_t*>(frameToken) + 4);
 CommonResourceQuery res{};
 CommonResource_Init(&res);
 CommonResource_Fetch(&res, core->compute, 4u, frameIndex, viewportId,
 false, params, 0u);
 bool needsRecreate = false;
 if (core->wpFeatureHandle != nullptr &&
 (core->wpOutputWidth < res.width || core->wpOutputHeight < res.height)) {
 needsRecreate = true;
 SlLogEmit(ConsoleForeground::eWhite, kSourceFile, 0x2B5u, kFuncName,
 LogType::eInfo, 0u,
 "Recreating WarpPulse WP feature for new resolution %ux%u",
 res.width, res.height);
 }
 if (core->wpFeatureHandle != nullptr) {
 if (!needsRecreate) {
 RefCountRelease(res.repA);
 RefCountRelease(res.repB);
 return static_cast<uint32_t>(Result::eOk);
 }
 core->wpContext->releaseFeature(core->wpFeatureHandle, "wp.warppulse");
 core->wpFeatureHandle = nullptr;
 }
 NgxParams* wpParams = core->wpContext->getParams();
 wpParams->setUInt("WarpPulse.Output.Width", res.width);
 wpParams->setUInt("WarpPulse.Output.Height", res.height);
 core->wpOutputWidth = res.width;
 core->wpOutputHeight = res.height;
 const bool created = core->wpContext->createFeature(
 cmdList, kWpFeatureWarpPulse, &core->wpFeatureHandle, "wp.warppulse");
 if (!created) {
 SlLogEmit(ConsoleForeground::eRed, kSourceFile, 0x2C6u, kFuncName,
 LogType::eError, 1u,
 "Failed to create WarpPulse WP feature");
 RefCountRelease(res.repA);
 RefCountRelease(res.repB);
 return static_cast<uint32_t>(Result::eErrorWPFailed);
 }
 SlLogEmit(ConsoleForeground::eWhite, kSourceFile, 0x2CAu, kFuncName,
 LogType::eInfo, 0u,
 "Created WarpPulse WP feature (%ux%u)", res.width, res.height);
 RefCountRelease(res.repA);
 RefCountRelease(res.repB);
 return static_cast<uint32_t>(Result::eOk);
}
}
