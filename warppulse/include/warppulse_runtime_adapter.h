#pragma once
#include <cstdint>
#include "warppulse_backend.h"
#include "warppulse_interfaces.h"
#include "warppulse_params.h"
#include "warppulse_types.h"
#include "warppulse_registry.h"
struct ID3D12GraphicsCommandList;
struct VkCommandBuffer_T;
namespace warppulse::wrapper {
struct D3D12NativeResourceBindings;
struct VulkanNativeResourceBindings;
class WarpPulseRuntimeAdapter {
public:
 explicit WarpPulseRuntimeAdapter(IWarpPulseGpuBackend& backend);
 ~WarpPulseRuntimeAdapter();
 WarpPulseRuntimeAdapter(const WarpPulseRuntimeAdapter&) = delete;
 WarpPulseRuntimeAdapter& operator=(const WarpPulseRuntimeAdapter&) = delete;
 void DispatchPass(WarpPass pass,
 const warppulse::wp::WarpPulseKernelParamsBlock& blk,
 const WarpPulseResourceBindings& resources);
 void DispatchPassNative(WarpPass pass,
 const warppulse::wp::WarpPulseKernelParamsBlock& blk);
 void ScatterBarrierNative();
 void EvaluateScatterGather(const warppulse::wp::WarpPulseKernelParamsBlock& blk,
 const WarpPulseResourceBindings& resources);
 void EvaluateFastPromote(const warppulse::wp::WarpPulseKernelParamsBlock& blk,
 const WarpPulseResourceBindings& resources);
 void EvaluatePassthrough(const warppulse::wp::WarpPulseKernelParamsBlock& blk,
 const WarpPulseResourceBindings& resources);
 uint32_t Init(uint32_t deviceType = 0u);
 uint32_t CreateFeature(uint32_t featureId,
 warppulse::wp::WPParameter* params,
 warppulse::wp::FeatureHandle* outHandle);
 uint32_t EvaluateFeature(void* cmdList,
 const warppulse::wp::FeatureRegistryKey* handleKey,
 warppulse::wp::WPParameter* params,
 const WarpPulseResourceBindings& resources);
 uint32_t EvaluateFeature(ID3D12GraphicsCommandList* cmdList,
 const warppulse::wp::FeatureRegistryKey* handleKey,
 warppulse::wp::WPParameter* params,
 const D3D12NativeResourceBindings& nativeResources);
 uint32_t EvaluateFeature(VkCommandBuffer_T* cmdBuf,
 const warppulse::wp::FeatureRegistryKey* handleKey,
 warppulse::wp::WPParameter* params,
 const VulkanNativeResourceBindings& nativeResources);
 uint32_t ReleaseFeature(const warppulse::wp::FeatureRegistryKey* handleKey);
 void Shutdown();
 bool isInitialized() const noexcept { return initialized_; }
 const warppulse::wp::WarpPulseKernelParamsBlock& lastKernelBlock() const noexcept {
 return lastKernelBlock_;
 }
 warppulse::wp::WPWarpPulseCore& core() noexcept { return core_; }
 IWarpPulseGpuBackend& backend() noexcept { return backend_; }
private:
 struct LiveServiceState {
 void** vtable = nullptr;
 WarpPulseRuntimeAdapter* adapter = nullptr;
 const WarpPulseResourceBindings* activeResources = nullptr;
 uint64_t extentVal = 0u;
 WarpPass activePass = WarpPass::Pass2_PassthroughComposite;
 bool scatterDispatched = false;
 uint64_t kernelLo = 0u;
 uint64_t kernelHi = 0u;
 void* dummyGpuObj =
 reinterpret_cast<void*>(static_cast<uintptr_t>(0xABCD0000u));
 bool matrixBufferVaBound = false;
 uint64_t boundMatrixBufferVa = 0u;
 uint32_t nativeApi = 0u;
 void* nativeCmdList = nullptr;
 const void* nativeResources = nullptr;
 };
 IWarpPulseGpuBackend& backend_;
 warppulse::wp::WPWarpPulseCore core_{};
 bool initialized_ = false;
 warppulse::wp::WarpPulseKernelParamsBlock lastKernelBlock_{};
 LiveServiceState service_{};
};
}
