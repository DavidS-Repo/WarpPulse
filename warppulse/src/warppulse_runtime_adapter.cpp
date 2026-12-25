#include "warppulse_runtime_adapter.h"
#include <algorithm>
#include <cstring>
#include "warppulse_backend_d3d11.h"
#include "warppulse_backend_d3d12.h"
#include "warppulse_backend_vulkan.h"
namespace warppulse::wp {
WPWarpPulseCore* WPWarpPulseCore_ctor(WPWarpPulseCore* core, uint32_t deviceType);
uint32_t WPWarpPulse_Init(WPWarpPulseCore* core, LaunchService* service);
uint32_t WPWarpPulse_CreateFeature(WPWarpPulseCore* core,
 uint32_t appField48,
 uint32_t featureId,
 void* hostParameters,
 WPParameter* pParams,
 FeatureHandle* outHandle);
uint32_t WPWarpPulse_EvaluateFeature(WPWarpPulseCore* core,
 void* hostParams,
 const FeatureRegistryKey* handleKey,
 WPParameter* params);
uint32_t WPWarpPulse_ReleaseFeature(WPWarpPulseCore* core,
 const FeatureRegistryKey* key);
void FeatureRegistry_Clear(RegistryBase* registry);
void FeatureRegistry_Destroy(RegistryBase* registry);
}
namespace warppulse::wrapper {
namespace {
constexpr uint64_t kLaunchSentinel0 = 0x1A0u;
constexpr uint64_t kLaunchSentinel1 = 0x1A1u;
constexpr uint64_t kLaunchSentinel2 = 0x1A2u;
constexpr uint64_t kLaunchSentinel3 = 0x1A3u;
struct ServiceAccess {
 void** vtable;
 WarpPulseRuntimeAdapter* adapter;
 const WarpPulseResourceBindings* activeResources;
 uint64_t extentVal;
 WarpPass activePass;
 bool scatterDispatched;
 uint64_t kernelLo;
 uint64_t kernelHi;
 void* dummyGpuObj;
 bool matrixBufferVaBound;
 uint64_t boundMatrixBufferVa;
 uint32_t nativeApi;
 void* nativeCmdList;
 const void* nativeResources;
};
static D3D12WarpPulseBackend* ResolveD3D12Backend(IWarpPulseGpuBackend* backend) noexcept {
 if (auto* d3d = dynamic_cast<D3D12WarpPulseBackend*>(backend)) return d3d;
 if (auto* d3d11 = dynamic_cast<D3D11On12WarpPulseBackend*>(backend)) return d3d11->d3d12Backend();
 return nullptr;
}
static bool InKernelSpan(const ServiceAccess* s, uint64_t addr) noexcept {
 return s->kernelLo != 0u && addr >= s->kernelLo && addr < s->kernelHi;
}
static int InitPreInit(void* ) {
 return 0;
}
static int InitRegisterLaunchParam(void* self,
 uint64_t ,
 uint32_t ,
 const char* ,
 uint64_t ,
 void** outBlock,
 uint32_t ,
 uint32_t ,
 uint32_t ,
 uint32_t ) {
 auto* s = static_cast<ServiceAccess*>(self);
 auto* c = &s->adapter->core();
 if (outBlock == &c->launchParam0) {
 *outBlock = reinterpret_cast<void*>(static_cast<uintptr_t>(kLaunchSentinel0));
 } else if (outBlock == &c->launchParam1) {
 *outBlock = reinterpret_cast<void*>(static_cast<uintptr_t>(kLaunchSentinel1));
 } else if (outBlock == &c->launchParam2) {
 *outBlock = reinterpret_cast<void*>(static_cast<uintptr_t>(kLaunchSentinel2));
 } else if (outBlock == &c->launchParam3) {
 *outBlock = reinterpret_cast<void*>(static_cast<uintptr_t>(kLaunchSentinel3));
 }
 return 0;
}
static int InitFinalize(void* , void* ) {
 return 0;
}
static void* g_initVtable[3] = {
 reinterpret_cast<void*>(&InitPreInit),
 reinterpret_cast<void*>(&InitRegisterLaunchParam),
 reinterpret_cast<void*>(&InitFinalize),
};
static int CreateRelease(void* , void* ) {
 return 0;
}
static int CreateOnCreate(void* , void* ) {
 return 0;
}
static int CreateEnsureGpuObj(void* self, void** outObj) {
 auto* s = static_cast<ServiceAccess*>(self);
 if (outObj != nullptr) {
 *outObj = s->dummyGpuObj;
 }
 return 0;
}
static void* g_createVtable[3] = {
 reinterpret_cast<void*>(&CreateRelease),
 reinterpret_cast<void*>(&CreateOnCreate),
 reinterpret_cast<void*>(&CreateEnsureGpuObj),
};
static int EvalSlot0(void* self, void* a2, void* a3, void* ) {
 auto* s = static_cast<ServiceAccess*>(self);
 if (a3 == reinterpret_cast<void*>(static_cast<uintptr_t>(1))) {
 return 0;
 }
 const uint64_t a2u = reinterpret_cast<uint64_t>(a2);
 if (a2u == kLaunchSentinel0) {
 s->activePass = WarpPass::Pass0_DepthScatter;
 return 0;
 }
 if (a2u == kLaunchSentinel1) {
 s->activePass = WarpPass::Pass1_GatherInpaintComposite;
 return 0;
 }
 if (a2u == kLaunchSentinel2) {
 s->activePass = WarpPass::Pass2_PassthroughComposite;
 return 0;
 }
 if (a2u == kLaunchSentinel3) {
 s->activePass = WarpPass::Pass3_FastSingleGather;
 return 0;
 }
 const uint64_t a3u = reinterpret_cast<uint64_t>(a3);
 if (InKernelSpan(s, a3u)) {
 *static_cast<void**>(a3) = a2;
 return 0;
 }
 if (a3u >= 0x10000u && a3u < (uint64_t{1} << 47)) {
 *static_cast<uint64_t*>(a3) = s->extentVal;
 return 0;
 }
 return 0;
}
static int EvalCheckGpuObject(void* , void* , int32_t , void* ) {
 return 0;
}
static int EvalQueryExtent(void* self, void* , void* outExtent) {
 auto* s = static_cast<ServiceAccess*>(self);
 if (outExtent != nullptr) {
 *static_cast<uint64_t*>(outExtent) = s->extentVal;
 }
 return 0;
}
static int EvalReportState(void* self,
 void* field268,
 void* hostParams,
 int32_t ,
 int32_t ,
 int32_t ) {
 auto* s = static_cast<ServiceAccess*>(self);
 const uint64_t f268 = reinterpret_cast<uint64_t>(field268);
 const uint64_t a3u = reinterpret_cast<uint64_t>(hostParams);
 if (s->kernelLo != 0u && a3u == (s->kernelLo - 0x10u)) {
 *static_cast<void**>(hostParams) =
 (s->dummyGpuObj != nullptr)
 ? s->dummyGpuObj
 : reinterpret_cast<void*>(static_cast<uintptr_t>(0x5CA77E2u));
 return 0;
 }
 if (s->kernelLo != 0u && f268 != (s->kernelLo - 0x08u)) {
 return 0;
 }
 if (s->adapter != nullptr && field268 != nullptr) {
 const auto* blk = reinterpret_cast<const warppulse::wp::WarpPulseKernelParamsBlock*>(
 static_cast<const uint8_t*>(field268) + 8);
 if (s->nativeApi != 0u) {
 s->adapter->DispatchPassNative(s->activePass, *blk);
 if (s->activePass == WarpPass::Pass0_DepthScatter) {
 s->scatterDispatched = true;
 }
 } else if (s->activeResources != nullptr) {
 s->adapter->DispatchPass(s->activePass, *blk, *s->activeResources);
 if (s->activePass == WarpPass::Pass0_DepthScatter) {
 s->scatterDispatched = true;
 }
 }
 }
 return 0;
}
static int EvalSlot4(void* self, void* a2, void* a3) {
 auto* s = static_cast<ServiceAccess*>(self);
 const uint64_t a3u = reinterpret_cast<uint64_t>(a3);
 if (InKernelSpan(s, a3u)) {
 *static_cast<void**>(a3) = a2;
 return 0;
 }
 if (s->scatterDispatched && s->adapter != nullptr) {
 s->scatterDispatched = false;
 if (s->nativeApi != 0u) {
 s->adapter->ScatterBarrierNative();
 } else {
 s->adapter->backend().ScatterBarrier();
 }
 }
 return 0;
}
static int EvalPrepareScatterLaunch(void* , void* , void* , void* out) {
 if (out != nullptr) {
 *static_cast<uint64_t*>(out) = 0u;
 }
 return 0;
}
static int EvalSlot6(void* self, uint64_t a2, uint64_t a3) {
 auto* s = static_cast<ServiceAccess*>(self);
 if (s->kernelHi != 0u && a3 == (s->kernelHi - 8u)) {
 *reinterpret_cast<uint64_t*>(static_cast<uintptr_t>(a3)) = a2;
 s->matrixBufferVaBound = (a2 != 0u);
 s->boundMatrixBufferVa = a2;
 return 0;
 }
 if (a2 >= 0x10000u && a2 < (uint64_t{1} << 47)) {
 *reinterpret_cast<uint32_t*>(static_cast<uintptr_t>(a2)) = 0u;
 }
 return 0;
}
static int EvalQuerySeedScale(void* , double ) {
 return 0;
}
static int EvalQuerySeedPair(void* , uint64_t* outA, uint64_t* outB) {
 if (outA != nullptr) *outA = 5000000u;
 if (outB != nullptr) *outB = 0x5678u;
 return 0;
}
static int EvalEndEvaluate(void* , void* ) {
 return 0;
}
static void* g_evalVtable[10] = {
 reinterpret_cast<void*>(&EvalSlot0),
 reinterpret_cast<void*>(&EvalCheckGpuObject),
 reinterpret_cast<void*>(&EvalQueryExtent),
 reinterpret_cast<void*>(&EvalReportState),
 reinterpret_cast<void*>(&EvalSlot4),
 reinterpret_cast<void*>(&EvalPrepareScatterLaunch),
 reinterpret_cast<void*>(&EvalSlot6),
 reinterpret_cast<void*>(&EvalQuerySeedScale),
 reinterpret_cast<void*>(&EvalQuerySeedPair),
 reinterpret_cast<void*>(&EvalEndEvaluate),
};
}
WarpPulseRuntimeAdapter::WarpPulseRuntimeAdapter(IWarpPulseGpuBackend& backend)
 : backend_(backend) {
 service_.adapter = this;
}
WarpPulseRuntimeAdapter::~WarpPulseRuntimeAdapter() {
 Shutdown();
}
void WarpPulseRuntimeAdapter::DispatchPass(WarpPass pass,
 const warppulse::wp::WarpPulseKernelParamsBlock& blk,
 const WarpPulseResourceBindings& resources) {
 lastKernelBlock_ = blk;
 WarpPulseResourceBindings effectiveRes = resources;
 if (effectiveRes.matrixBuffer == nullptr &&
 service_.matrixBufferVaBound &&
 service_.boundMatrixBufferVa != 0u) {
 effectiveRes.matrixBuffer =
 reinterpret_cast<const WarpPulseMatrixBufferGpu*>(
 static_cast<uintptr_t>(service_.boundMatrixBufferVa));
 }
 WarpPulseGpuConstants constants = PackKernelParamsToGpuConstants(
 blk,
 effectiveRes.noWarpMask != nullptr,
 effectiveRes.motionVectors != nullptr,
 effectiveRes.matrixBuffer != nullptr);
 auto sanitizeSubrect = [](int32_t sr[4], uint32_t fallbackW, uint32_t fallbackH) {
 if (sr[2] <= 0 || sr[3] <= 0 || sr[2] > 16384 || sr[3] > 16384) {
 sr[0] = 0;
 sr[1] = 0;
 sr[2] = static_cast<int32_t>(fallbackW);
 sr[3] = static_cast<int32_t>(fallbackH);
 }
 };
 const uint32_t outW = effectiveRes.output ? effectiveRes.output->width() : blk.outDimA;
 const uint32_t outH = effectiveRes.output ? effectiveRes.output->height() : blk.outDimB;
 const uint32_t depW = effectiveRes.depth ? effectiveRes.depth->width() : outW;
 const uint32_t depH = effectiveRes.depth ? effectiveRes.depth->height() : outH;
 sanitizeSubrect(constants.outputSubrect, outW, outH);
 sanitizeSubrect(constants.backbufferSubrect, effectiveRes.backbuffer ? effectiveRes.backbuffer->width() : outW,
 effectiveRes.backbuffer ? effectiveRes.backbuffer->height() : outH);
 sanitizeSubrect(constants.hudlessSubrect, effectiveRes.hudless ? effectiveRes.hudless->width() : outW,
 effectiveRes.hudless ? effectiveRes.hudless->height() : outH);
 sanitizeSubrect(constants.uiSubrect, effectiveRes.ui ? effectiveRes.ui->width() : outW,
 effectiveRes.ui ? effectiveRes.ui->height() : outH);
 sanitizeSubrect(constants.depthSubrect, depW, depH);
 sanitizeSubrect(constants.mvSubrect, effectiveRes.motionVectors ? effectiveRes.motionVectors->width() : outW,
 effectiveRes.motionVectors ? effectiveRes.motionVectors->height() : outH);
 sanitizeSubrect(constants.noWarpSubrect, effectiveRes.noWarpMask ? effectiveRes.noWarpMask->width() : outW,
 effectiveRes.noWarpMask ? effectiveRes.noWarpMask->height() : outH);
 if (constants.outAndDepthDim[2] == 0u || constants.outAndDepthDim[2] > 16384u) {
 constants.outAndDepthDim[2] = depW;
 }
 if (constants.outAndDepthDim[3] == 0u || constants.outAndDepthDim[3] > 16384u) {
 constants.outAndDepthDim[3] = depH;
 }
 const warp_ref::Grid2D grid =
 (pass == WarpPass::Pass0_DepthScatter)
 ? warp_ref::ComputeScatterGrid(constants.outAndDepthDim[2], constants.outAndDepthDim[3])
 : warp_ref::ComputeOutputGrid(outW, outH);
 backend_.Dispatch(pass, grid, constants, effectiveRes);
}
void WarpPulseRuntimeAdapter::EvaluateScatterGather(
 const warppulse::wp::WarpPulseKernelParamsBlock& blk,
 const WarpPulseResourceBindings& resources) {
 DispatchPass(WarpPass::Pass0_DepthScatter, blk, resources);
 backend_.ScatterBarrier();
 DispatchPass(WarpPass::Pass1_GatherInpaintComposite, blk, resources);
}
void WarpPulseRuntimeAdapter::EvaluateFastPromote(
 const warppulse::wp::WarpPulseKernelParamsBlock& blk,
 const WarpPulseResourceBindings& resources) {
 DispatchPass(WarpPass::Pass3_FastSingleGather, blk, resources);
}
void WarpPulseRuntimeAdapter::EvaluatePassthrough(
 const warppulse::wp::WarpPulseKernelParamsBlock& blk,
 const WarpPulseResourceBindings& resources) {
 DispatchPass(WarpPass::Pass2_PassthroughComposite, blk, resources);
}
uint32_t WarpPulseRuntimeAdapter::Init(uint32_t deviceType) {
 if (initialized_) {
 Shutdown();
 }
 std::memset(&core_, 0, sizeof(core_));
 warppulse::wp::WPWarpPulseCore_ctor(&core_, deviceType);
 service_.adapter = this;
 service_.activeResources = nullptr;
 service_.scatterDispatched = false;
 service_.vtable = g_initVtable;
 const uint32_t rc = warppulse::wp::WPWarpPulse_Init(
 &core_, reinterpret_cast<warppulse::wp::LaunchService*>(&service_));
 if (rc == 1u) {
 initialized_ = true;
 }
 return rc;
}
uint32_t WarpPulseRuntimeAdapter::CreateFeature(uint32_t featureId,
 warppulse::wp::WPParameter* params,
 warppulse::wp::FeatureHandle* outHandle) {
 if (!initialized_) {
 return static_cast<uint32_t>(warppulse::wp::WPResult::kResultFail02);
 }
 service_.vtable = g_createVtable;
 return warppulse::wp::WPWarpPulse_CreateFeature(
 &core_, 0u, featureId, nullptr, params, outHandle);
}
uint32_t WarpPulseRuntimeAdapter::EvaluateFeature(void* cmdList,
 const warppulse::wp::FeatureRegistryKey* handleKey,
 warppulse::wp::WPParameter* params,
 const WarpPulseResourceBindings& resources) {
 if (!initialized_) {
 return static_cast<uint32_t>(warppulse::wp::WPResult::kResultFail02);
 }
 uint32_t extW = 0u;
 uint32_t extH = 0u;
 if (resources.output != nullptr) {
 extW = resources.output->width();
 extH = resources.output->height();
 } else if (resources.hudless != nullptr) {
 extW = resources.hudless->width();
 extH = resources.hudless->height();
 }
 service_.extentVal = (static_cast<uint64_t>(extH) << 32) | static_cast<uint64_t>(extW);
 service_.activeResources = &resources;
 service_.scatterDispatched = false;
 service_.activePass = WarpPass::Pass2_PassthroughComposite;
 service_.matrixBufferVaBound = false;
 service_.boundMatrixBufferVa = 0u;
 service_.nativeApi = 0u;
 service_.nativeCmdList = nullptr;
 service_.nativeResources = nullptr;
 service_.kernelLo = 0u;
 service_.kernelHi = 0u;
 if (handleKey != nullptr) {
 const auto entryAddr =
 reinterpret_cast<uint64_t>(handleKey) - 0x10u;
 service_.kernelLo = entryAddr + 0x270u;
 service_.kernelHi = entryAddr + 0x408u;
 }
 service_.vtable = g_evalVtable;
 void* effectiveCmdList = (cmdList != nullptr) ? cmdList : reinterpret_cast<void*>(this);
 const uint32_t rc = warppulse::wp::WPWarpPulse_EvaluateFeature(
 &core_, effectiveCmdList, handleKey, params);
 service_.activeResources = nullptr;
 service_.scatterDispatched = false;
 service_.matrixBufferVaBound = false;
 service_.boundMatrixBufferVa = 0u;
 return rc;
}
void WarpPulseRuntimeAdapter::DispatchPassNative(WarpPass pass,
 const warppulse::wp::WarpPulseKernelParamsBlock& blk) {
 lastKernelBlock_ = blk;
 if (service_.nativeCmdList == nullptr || service_.nativeResources == nullptr) {
 return;
 }
 auto sanitizeSubrect = [](int32_t sr[4], uint32_t fallbackW, uint32_t fallbackH) {
 if (sr[2] <= 0 || sr[3] <= 0 || sr[2] > 16384 || sr[3] > 16384) {
 sr[0] = 0;
 sr[1] = 0;
 sr[2] = static_cast<int32_t>(fallbackW);
 sr[3] = static_cast<int32_t>(fallbackH);
 }
 };
 const uint32_t outW = (blk.outDimA > 0u && blk.outDimA <= 16384u) ? blk.outDimA : 1u;
 const uint32_t outH = (blk.outDimB > 0u && blk.outDimB <= 16384u) ? blk.outDimB : 1u;
 if (service_.nativeApi == 1u) {
 auto* d3d = ResolveD3D12Backend(&backend_);
 if (d3d == nullptr) return;
 const auto& nb = *static_cast<const D3D12NativeResourceBindings*>(service_.nativeResources);
 const bool hasMask = (nb.noWarpMask != nullptr);
 const bool hasMv = (nb.motionVecs != nullptr);
 const bool hasMat = (nb.matrixBuf != nullptr);
 WarpPulseGpuConstants constants = PackKernelParamsToGpuConstants(blk, hasMask, hasMv, hasMat);
 const uint32_t subDepW = (constants.depthSubrect[2] > 0 && constants.depthSubrect[2] <= 16384)
 ? static_cast<uint32_t>(constants.depthSubrect[2]) : 0u;
 const uint32_t subDepH = (constants.depthSubrect[3] > 0 && constants.depthSubrect[3] <= 16384)
 ? static_cast<uint32_t>(constants.depthSubrect[3]) : 0u;
 const uint32_t depW = (subDepW > 0u) ? subDepW :
 ((nb.scatterW > 0u) ? nb.scatterW :
 ((constants.outAndDepthDim[2] > 0u && constants.outAndDepthDim[2] <= 16384u) ? constants.outAndDepthDim[2] : outW));
 const uint32_t depH = (subDepH > 0u) ? subDepH :
 ((nb.scatterH > 0u) ? nb.scatterH :
 ((constants.outAndDepthDim[3] > 0u && constants.outAndDepthDim[3] <= 16384u) ? constants.outAndDepthDim[3] : outH));
 constants.outAndDepthDim[0] = outW;
 constants.outAndDepthDim[1] = outH;
 constants.outAndDepthDim[2] = depW;
 constants.outAndDepthDim[3] = depH;
 sanitizeSubrect(constants.outputSubrect, outW, outH);
 sanitizeSubrect(constants.backbufferSubrect, outW, outH);
 sanitizeSubrect(constants.hudlessSubrect, outW, outH);
 sanitizeSubrect(constants.uiSubrect, outW, outH);
 sanitizeSubrect(constants.depthSubrect, depW, depH);
 sanitizeSubrect(constants.mvSubrect, outW, outH);
 sanitizeSubrect(constants.noWarpSubrect, outW, outH);
 const uint32_t gridOutW = static_cast<uint32_t>(constants.outputSubrect[2]);
 const uint32_t gridOutH = static_cast<uint32_t>(constants.outputSubrect[3]);
 const warp_ref::Grid2D grid = (pass == WarpPass::Pass0_DepthScatter)
 ? warp_ref::ComputeScatterGrid(depW, depH)
 : warp_ref::ComputeOutputGrid(gridOutW, gridOutH);
 d3d->RecordDispatch(static_cast<ID3D12GraphicsCommandList*>(service_.nativeCmdList),
 pass, grid, constants, nb);
 } else if (service_.nativeApi == 2u) {
 auto* vk = dynamic_cast<VulkanWarpPulseBackend*>(&backend_);
 if (vk == nullptr) return;
 const auto& nb = *static_cast<const VulkanNativeResourceBindings*>(service_.nativeResources);
 const bool hasMask = (nb.noWarpMaskView != VK_NULL_HANDLE);
 const bool hasMv = (nb.motionVecsView != VK_NULL_HANDLE);
 const bool hasMat = (nb.matrixBuffer != VK_NULL_HANDLE);
 WarpPulseGpuConstants constants = PackKernelParamsToGpuConstants(blk, hasMask, hasMv, hasMat);
 const uint32_t subDepW = (constants.depthSubrect[2] > 0 && constants.depthSubrect[2] <= 16384)
 ? static_cast<uint32_t>(constants.depthSubrect[2]) : 0u;
 const uint32_t subDepH = (constants.depthSubrect[3] > 0 && constants.depthSubrect[3] <= 16384)
 ? static_cast<uint32_t>(constants.depthSubrect[3]) : 0u;
 const uint32_t depW = (subDepW > 0u) ? subDepW :
 ((nb.scatterW > 0u) ? nb.scatterW :
 ((constants.outAndDepthDim[2] > 0u && constants.outAndDepthDim[2] <= 16384u) ? constants.outAndDepthDim[2] : outW));
 const uint32_t depH = (subDepH > 0u) ? subDepH :
 ((nb.scatterH > 0u) ? nb.scatterH :
 ((constants.outAndDepthDim[3] > 0u && constants.outAndDepthDim[3] <= 16384u) ? constants.outAndDepthDim[3] : outH));
 constants.outAndDepthDim[0] = outW;
 constants.outAndDepthDim[1] = outH;
 constants.outAndDepthDim[2] = depW;
 constants.outAndDepthDim[3] = depH;
 sanitizeSubrect(constants.outputSubrect, outW, outH);
 sanitizeSubrect(constants.backbufferSubrect, outW, outH);
 sanitizeSubrect(constants.hudlessSubrect, outW, outH);
 sanitizeSubrect(constants.uiSubrect, outW, outH);
 sanitizeSubrect(constants.depthSubrect, depW, depH);
 sanitizeSubrect(constants.mvSubrect, outW, outH);
 sanitizeSubrect(constants.noWarpSubrect, outW, outH);
 const uint32_t gridOutW = static_cast<uint32_t>(constants.outputSubrect[2]);
 const uint32_t gridOutH = static_cast<uint32_t>(constants.outputSubrect[3]);
 const warp_ref::Grid2D grid = (pass == WarpPass::Pass0_DepthScatter)
 ? warp_ref::ComputeScatterGrid(depW, depH)
 : warp_ref::ComputeOutputGrid(gridOutW, gridOutH);
 vk->RecordDispatch(static_cast<VkCommandBuffer>(service_.nativeCmdList),
 pass, grid, constants, nb);
 }
}
void WarpPulseRuntimeAdapter::ScatterBarrierNative() {
 if (service_.nativeCmdList == nullptr) {
 return;
 }
 if (service_.nativeApi == 1u) {
 if (auto* d3d = ResolveD3D12Backend(&backend_)) {
 d3d->RecordScatterBarrier(static_cast<ID3D12GraphicsCommandList*>(service_.nativeCmdList));
 }
 } else if (service_.nativeApi == 2u) {
 if (auto* vk = dynamic_cast<VulkanWarpPulseBackend*>(&backend_)) {
 vk->RecordScatterBarrier(static_cast<VkCommandBuffer>(service_.nativeCmdList));
 }
 }
}
uint32_t WarpPulseRuntimeAdapter::EvaluateFeature(ID3D12GraphicsCommandList* cmdList,
 const warppulse::wp::FeatureRegistryKey* handleKey,
 warppulse::wp::WPParameter* params,
 const D3D12NativeResourceBindings& nativeResources) {
 if (!initialized_) {
 return static_cast<uint32_t>(warppulse::wp::WPResult::kResultFail02);
 }
 if (cmdList == nullptr || ResolveD3D12Backend(&backend_) == nullptr) {
 return static_cast<uint32_t>(warppulse::wp::WPResult::kResultFail05);
 }
 int32_t extW = static_cast<int32_t>(nativeResources.scatterW);
 int32_t extH = static_cast<int32_t>(nativeResources.scatterH);
 if (params != nullptr) {
 int32_t paramW = 0, paramH = 0;
 if (params->GetByName("WarpPulse.Output.Width", &paramW) == 1) {
 extW = std::max(extW, paramW);
 }
 if (params->GetByName("WarpPulse.Output.Height", &paramH) == 1) {
 extH = std::max(extH, paramH);
 }
 }
 service_.extentVal = (static_cast<uint64_t>(static_cast<uint32_t>(extH)) << 32) |
 static_cast<uint64_t>(static_cast<uint32_t>(extW));
 service_.activeResources = nullptr;
 service_.scatterDispatched = false;
 service_.activePass = WarpPass::Pass2_PassthroughComposite;
 service_.matrixBufferVaBound = false;
 service_.boundMatrixBufferVa = 0u;
 service_.nativeApi = 1u;
 service_.nativeCmdList = cmdList;
 service_.nativeResources = &nativeResources;
 service_.kernelLo = 0u;
 service_.kernelHi = 0u;
 if (handleKey != nullptr) {
 const auto entryAddr = reinterpret_cast<uint64_t>(handleKey) - 0x10u;
 service_.kernelLo = entryAddr + 0x270u;
 service_.kernelHi = entryAddr + 0x408u;
 }
 service_.vtable = g_evalVtable;
 const uint32_t rc = warppulse::wp::WPWarpPulse_EvaluateFeature(
 &core_, cmdList, handleKey, params);
 service_.nativeApi = 0u;
 service_.nativeCmdList = nullptr;
 service_.nativeResources = nullptr;
 service_.scatterDispatched = false;
 service_.matrixBufferVaBound = false;
 service_.boundMatrixBufferVa = 0u;
 return rc;
}
uint32_t WarpPulseRuntimeAdapter::EvaluateFeature(VkCommandBuffer_T* cmdBuf,
 const warppulse::wp::FeatureRegistryKey* handleKey,
 warppulse::wp::WPParameter* params,
 const VulkanNativeResourceBindings& nativeResources) {
 if (!initialized_) {
 return static_cast<uint32_t>(warppulse::wp::WPResult::kResultFail02);
 }
 if (cmdBuf == nullptr || dynamic_cast<VulkanWarpPulseBackend*>(&backend_) == nullptr) {
 return static_cast<uint32_t>(warppulse::wp::WPResult::kResultFail05);
 }
 int32_t extW = static_cast<int32_t>(nativeResources.scatterW);
 int32_t extH = static_cast<int32_t>(nativeResources.scatterH);
 if (params != nullptr) {
 int32_t paramW = 0, paramH = 0;
 if (params->GetByName("WarpPulse.Output.Width", &paramW) == 1) {
 extW = std::max(extW, paramW);
 }
 if (params->GetByName("WarpPulse.Output.Height", &paramH) == 1) {
 extH = std::max(extH, paramH);
 }
 }
 service_.extentVal = (static_cast<uint64_t>(static_cast<uint32_t>(extH)) << 32) |
 static_cast<uint64_t>(static_cast<uint32_t>(extW));
 service_.activeResources = nullptr;
 service_.scatterDispatched = false;
 service_.activePass = WarpPass::Pass2_PassthroughComposite;
 service_.matrixBufferVaBound = false;
 service_.boundMatrixBufferVa = 0u;
 service_.nativeApi = 2u;
 service_.nativeCmdList = cmdBuf;
 service_.nativeResources = &nativeResources;
 service_.kernelLo = 0u;
 service_.kernelHi = 0u;
 if (handleKey != nullptr) {
 const auto entryAddr = reinterpret_cast<uint64_t>(handleKey) - 0x10u;
 service_.kernelLo = entryAddr + 0x270u;
 service_.kernelHi = entryAddr + 0x408u;
 }
 service_.vtable = g_evalVtable;
 const uint32_t rc = warppulse::wp::WPWarpPulse_EvaluateFeature(
 &core_, cmdBuf, handleKey, params);
 service_.nativeApi = 0u;
 service_.nativeCmdList = nullptr;
 service_.nativeResources = nullptr;
 service_.scatterDispatched = false;
 service_.matrixBufferVaBound = false;
 service_.boundMatrixBufferVa = 0u;
 return rc;
}
uint32_t WarpPulseRuntimeAdapter::ReleaseFeature(const warppulse::wp::FeatureRegistryKey* handleKey) {
 if (!initialized_) {
 return static_cast<uint32_t>(warppulse::wp::WPResult::kResultFail02);
 }
 service_.kernelLo = 0u;
 service_.kernelHi = 0u;
 service_.vtable = g_evalVtable;
 return warppulse::wp::WPWarpPulse_ReleaseFeature(&core_, handleKey);
}
void WarpPulseRuntimeAdapter::Shutdown() {
 if (!initialized_) {
 return;
 }
 auto* reg = reinterpret_cast<warppulse::wp::RegistryBase*>(&core_.f70);
 warppulse::wp::FeatureRegistry_Clear(reg);
 warppulse::wp::FeatureRegistry_Destroy(reg);
 std::memset(&core_, 0, sizeof(core_));
 initialized_ = false;
}
}
