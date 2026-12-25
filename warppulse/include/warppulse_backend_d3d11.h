#pragma once
#include <cstdint>
#include <memory>
#include <string>
#include "warppulse_backend_d3d12.h"
#include "warppulse_arch.h"
struct ID3D11Device;
struct ID3D11DeviceContext;
struct ID3D11On12Device;
struct ID3D11Resource;
struct ID3D12CommandQueue;
struct ID3D12Device;
struct ID3D12Resource;
namespace warppulse::wrapper {
#if __has_include("warppulse_warp_ref.h")
class D3D11On12WarpPulseBackend final : public IWarpPulseGpuBackend {
public:
 explicit D3D11On12WarpPulseBackend(const std::string& shaderDir, bool preferWarp = false);
 D3D11On12WarpPulseBackend(ID3D12Device* externalD3D12Device,
 ID3D12CommandQueue* externalD3D12Queue,
 ID3D11Device* externalD3D11Device,
 ID3D11DeviceContext* externalD3D11Context,
 const std::string& shaderDir);
 ~D3D11On12WarpPulseBackend() override;
 D3D11On12WarpPulseBackend(const D3D11On12WarpPulseBackend&) = delete;
 D3D11On12WarpPulseBackend& operator=(const D3D11On12WarpPulseBackend&) = delete;
 bool isAvailable() const noexcept;
 bool isRdna4() const noexcept;
 WarpPulseGpuArch arch() const noexcept;
 const char* archName() const noexcept;
 bool deviceRemoved() const noexcept;
 uint32_t debugErrorCount() const noexcept;
 const std::string& adapterName() const noexcept;
 const std::string& lastError() const noexcept;
 ID3D11Device* d3d11Device() const noexcept;
 ID3D11DeviceContext* d3d11Context() const noexcept;
 ID3D11On12Device* d3d11On12Device() const noexcept;
 D3D12WarpPulseBackend* d3d12Backend() const noexcept;
 bool WrapD3D12Resource(ID3D12Resource* d3d12Res,
 uint32_t d3d11BindFlags,
 uint32_t inStateD3D12,
 uint32_t outStateD3D12,
 ID3D11Resource** outD3D11Res);
 void AcquireWrapped(ID3D11Resource* const* resources, uint32_t count);
 void ReleaseWrappedAndFlush(ID3D11Resource* const* resources, uint32_t count);
 bool ExecuteNativePass(WarpPass pass,
 warp_ref::Grid2D grid,
 const WarpPulseGpuConstants& constants,
 const D3D12NativeResourceBindings& resources);
 bool ExecuteNativeScatterGather(warp_ref::Grid2D scatterGrid,
 warp_ref::Grid2D outGrid,
 const WarpPulseGpuConstants& constants,
 const D3D12NativeResourceBindings& resources);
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
