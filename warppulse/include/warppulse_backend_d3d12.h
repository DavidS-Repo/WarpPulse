#pragma once
#include <cstdint>
#include <memory>
#include <string>
#include "warppulse_backend.h"
#include "warppulse_arch.h"
struct ID3D12Device;
struct ID3D12CommandQueue;
struct ID3D12GraphicsCommandList;
struct ID3D12Resource;
namespace warppulse::wrapper {
struct D3D12NativeResourceBindings {
 ID3D12Resource* backbuffer = nullptr;
 ID3D12Resource* hudless = nullptr;
 ID3D12Resource* ui = nullptr;
 ID3D12Resource* motionVecs = nullptr;
 ID3D12Resource* depth = nullptr;
 ID3D12Resource* noWarpMask = nullptr;
 ID3D12Resource* matrixBuf = nullptr;
 ID3D12Resource* output = nullptr;
 uint32_t scatterW = 0u;
 uint32_t scatterH = 0u;
};
#if __has_include("warppulse_warp_ref.h")
class D3D12WarpPulseBackend final : public IWarpPulseGpuBackend {
public:
 explicit D3D12WarpPulseBackend(const std::string& shaderDir, bool preferWarp = false);
 D3D12WarpPulseBackend(ID3D12Device* externalDevice,
 ID3D12CommandQueue* externalQueue,
 const std::string& shaderDir);
 ~D3D12WarpPulseBackend() override;
 D3D12WarpPulseBackend(const D3D12WarpPulseBackend&) = delete;
 D3D12WarpPulseBackend& operator=(const D3D12WarpPulseBackend&) = delete;
 bool isAvailable() const noexcept;
 bool isRdna4() const noexcept;
 WarpPulseGpuArch arch() const noexcept;
 const char* archName() const noexcept;
 const WarpPulseArchFeatures& archFeatures() const noexcept;
 bool deviceRemoved() const noexcept;
 uint32_t debugErrorCount() const noexcept;
 const std::string& adapterName() const noexcept;
 const std::string& lastError() const noexcept;
 ID3D12Device* device() const noexcept;
 ID3D12CommandQueue* commandQueue() const noexcept;
 ID3D12Resource* scatterBuffer() const noexcept;
 bool EnsureScatterBuffer(uint32_t width, uint32_t height);
 bool RecordDispatch(ID3D12GraphicsCommandList* cmdList,
 WarpPass pass,
 warp_ref::Grid2D grid,
 const WarpPulseGpuConstants& constants,
 const D3D12NativeResourceBindings& resources,
 bool emitOutputBarrier = true);
 void RecordScatterBarrier(ID3D12GraphicsCommandList* cmdList);
 bool WaitForGpu();
 void Dispatch(WarpPass pass,
 warp_ref::Grid2D grid,
 const WarpPulseGpuConstants& constants,
 const WarpPulseResourceBindings& resources) override;
 void ScatterBarrier() override;
private:
 struct Impl;
 std::unique_ptr<Impl> impl_;
};
#endif
}
