#include "warppulse_backend_d3d11.h"
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <d3d11.h>
#include <d3d11on12.h>
#include <d3d12.h>
#include <d3d12sdklayers.h>
#include <wrl/client.h>
#include <cstdio>
using Microsoft::WRL::ComPtr;
namespace warppulse::wrapper {
struct D3D11On12WarpPulseBackend::Impl {
 std::unique_ptr<D3D12WarpPulseBackend> d3d12;
 ComPtr<ID3D11Device> d3d11Dev;
 ComPtr<ID3D11DeviceContext> d3d11Ctx;
 ComPtr<ID3D11On12Device> d3d11On12;
 ComPtr<ID3D12CommandAllocator> cmdAlloc;
 ComPtr<ID3D12GraphicsCommandList> cmdList;
 bool available = false;
 bool ownsD3D11 = true;
 std::string lastError;
 std::string emptyStr;
 ~Impl() {
 if (d3d11Ctx) {
 if (ownsD3D11) {
 d3d11Ctx->ClearState();
 }
 d3d11Ctx->Flush();
 }
 if (d3d12 && d3d12->isAvailable()) {
 d3d12->WaitForGpu();
 }
 cmdList.Reset();
 cmdAlloc.Reset();
 d3d11On12.Reset();
 d3d11Ctx.Reset();
 d3d11Dev.Reset();
 d3d12.reset();
 }
 static std::string FormatHr(const char* prefix, HRESULT hr) {
 char buf[128] = {};
 std::snprintf(buf, sizeof(buf), "%s (hr=0x%08lX)", prefix, static_cast<unsigned long>(hr));
 return buf;
 }
 bool Init(const std::string& shaderDir, bool preferWarp) {
 d3d12 = std::make_unique<D3D12WarpPulseBackend>(shaderDir, preferWarp);
 if (!d3d12->isAvailable()) {
 lastError = d3d12->lastError();
 return false;
 }
 ID3D12Device* dev12 = d3d12->device();
 ComPtr<ID3D12InfoQueue> iq;
 if (SUCCEEDED(dev12->QueryInterface(IID_PPV_ARGS(&iq))) && iq) {
 D3D12_MESSAGE_ID denyIds[] = {
 D3D12_MESSAGE_ID_REFLECTSHAREDPROPERTIES_INVALIDOBJECT,
 };
 D3D12_INFO_QUEUE_FILTER filter{};
 filter.DenyList.NumIDs = 1u;
 filter.DenyList.pIDList = denyIds;
 iq->AddStorageFilterEntries(&filter);
 }
 ID3D12CommandQueue* q12 = d3d12->commandQueue();
 IUnknown* queues[1] = { q12 };
 const D3D_FEATURE_LEVEL levels[] = {
 D3D_FEATURE_LEVEL_11_1,
 D3D_FEATURE_LEVEL_11_0,
 };
 D3D_FEATURE_LEVEL chosen = D3D_FEATURE_LEVEL_11_0;
 HRESULT hr = D3D11On12CreateDevice(
 dev12,
 0u,
 levels,
 static_cast<UINT>(sizeof(levels) / sizeof(levels[0])),
 queues,
 1u,
 0u,
 &d3d11Dev,
 &d3d11Ctx,
 &chosen);
 if (FAILED(hr)) {
 lastError = FormatHr("D3D11On12CreateDevice failed", hr);
 return false;
 }
 hr = d3d11Dev.As(&d3d11On12);
 if (FAILED(hr) || !d3d11On12) {
 lastError = FormatHr("QueryInterface(ID3D11On12Device) failed", hr);
 return false;
 }
 hr = dev12->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&cmdAlloc));
 if (FAILED(hr)) {
 lastError = FormatHr("CreateCommandAllocator failed", hr);
 return false;
 }
 hr = dev12->CreateCommandList(0u, D3D12_COMMAND_LIST_TYPE_DIRECT, cmdAlloc.Get(), nullptr,
 IID_PPV_ARGS(&cmdList));
 if (FAILED(hr)) {
 lastError = FormatHr("CreateCommandList failed", hr);
 return false;
 }
 cmdList->Close();
 available = true;
 return true;
 }
 bool InitExternal(ID3D12Device* dev12,
 ID3D12CommandQueue* q12,
 ID3D11Device* dev11,
 ID3D11DeviceContext* ctx11,
 const std::string& shaderDir) {
 if (!dev12 || !q12 || !dev11 || !ctx11 || shaderDir.empty()) {
 lastError = "InitExternal: null device, queue, context, or shaderDir";
 return false;
 }
 d3d12 = std::make_unique<D3D12WarpPulseBackend>(dev12, q12, shaderDir);
 if (!d3d12->isAvailable()) {
 lastError = d3d12->lastError();
 return false;
 }
 ComPtr<ID3D12InfoQueue> iq;
 if (SUCCEEDED(dev12->QueryInterface(IID_PPV_ARGS(&iq))) && iq) {
 D3D12_MESSAGE_ID denyIds[] = {
 D3D12_MESSAGE_ID_REFLECTSHAREDPROPERTIES_INVALIDOBJECT,
 };
 D3D12_INFO_QUEUE_FILTER filter{};
 filter.DenyList.NumIDs = 1u;
 filter.DenyList.pIDList = denyIds;
 iq->AddStorageFilterEntries(&filter);
 }
 ownsD3D11 = false;
 d3d11Dev = dev11;
 d3d11Ctx = ctx11;
 HRESULT hr = d3d11Dev.As(&d3d11On12);
 if (FAILED(hr) || !d3d11On12) {
 lastError = FormatHr("QueryInterface(ID3D11On12Device) failed", hr);
 return false;
 }
 hr = dev12->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&cmdAlloc));
 if (FAILED(hr)) {
 lastError = FormatHr("CreateCommandAllocator failed", hr);
 return false;
 }
 hr = dev12->CreateCommandList(0u, D3D12_COMMAND_LIST_TYPE_DIRECT, cmdAlloc.Get(), nullptr,
 IID_PPV_ARGS(&cmdList));
 if (FAILED(hr)) {
 lastError = FormatHr("CreateCommandList failed", hr);
 return false;
 }
 cmdList->Close();
 available = true;
 return true;
 }
};
D3D11On12WarpPulseBackend::D3D11On12WarpPulseBackend(const std::string& shaderDir, bool preferWarp)
 : impl_(std::make_unique<Impl>()) {
 impl_->Init(shaderDir, preferWarp);
}
D3D11On12WarpPulseBackend::D3D11On12WarpPulseBackend(ID3D12Device* externalD3D12Device,
 ID3D12CommandQueue* externalD3D12Queue,
 ID3D11Device* externalD3D11Device,
 ID3D11DeviceContext* externalD3D11Context,
 const std::string& shaderDir)
 : impl_(std::make_unique<Impl>()) {
 impl_->InitExternal(externalD3D12Device, externalD3D12Queue,
 externalD3D11Device, externalD3D11Context, shaderDir);
}
D3D11On12WarpPulseBackend::~D3D11On12WarpPulseBackend() = default;
bool D3D11On12WarpPulseBackend::isAvailable() const noexcept {
 return impl_ && impl_->available;
}
bool D3D11On12WarpPulseBackend::isRdna4() const noexcept { return impl_ && impl_->d3d12 && impl_->d3d12->isRdna4(); }
WarpPulseGpuArch D3D11On12WarpPulseBackend::arch() const noexcept { return (impl_ && impl_->d3d12) ? impl_->d3d12->arch() : WarpPulseGpuArch::Unknown; }
const char* D3D11On12WarpPulseBackend::archName() const noexcept { return ::warppulse::wrapper::archName(arch()); }
bool D3D11On12WarpPulseBackend::deviceRemoved() const noexcept {
 return impl_ && impl_->d3d12 && impl_->d3d12->deviceRemoved();
}
uint32_t D3D11On12WarpPulseBackend::debugErrorCount() const noexcept {
 return (impl_ && impl_->d3d12) ? impl_->d3d12->debugErrorCount() : 0u;
}
const std::string& D3D11On12WarpPulseBackend::adapterName() const noexcept {
 return (impl_ && impl_->d3d12) ? impl_->d3d12->adapterName() : impl_->emptyStr;
}
const std::string& D3D11On12WarpPulseBackend::lastError() const noexcept {
 return impl_->lastError;
}
ID3D11Device* D3D11On12WarpPulseBackend::d3d11Device() const noexcept {
 return impl_ ? impl_->d3d11Dev.Get() : nullptr;
}
ID3D11DeviceContext* D3D11On12WarpPulseBackend::d3d11Context() const noexcept {
 return impl_ ? impl_->d3d11Ctx.Get() : nullptr;
}
ID3D11On12Device* D3D11On12WarpPulseBackend::d3d11On12Device() const noexcept {
 return impl_ ? impl_->d3d11On12.Get() : nullptr;
}
D3D12WarpPulseBackend* D3D11On12WarpPulseBackend::d3d12Backend() const noexcept {
 return impl_ ? impl_->d3d12.get() : nullptr;
}
bool D3D11On12WarpPulseBackend::WrapD3D12Resource(ID3D12Resource* d3d12Res,
 uint32_t d3d11BindFlags,
 uint32_t inStateD3D12,
 uint32_t outStateD3D12,
 ID3D11Resource** outD3D11Res) {
 if (!impl_ || !impl_->available || !d3d12Res || !outD3D11Res) {
 return false;
 }
 *outD3D11Res = nullptr;
 D3D11_RESOURCE_FLAGS flags{};
 flags.BindFlags = d3d11BindFlags;
 const HRESULT hr = impl_->d3d11On12->CreateWrappedResource(
 d3d12Res,
 &flags,
 static_cast<D3D12_RESOURCE_STATES>(inStateD3D12),
 static_cast<D3D12_RESOURCE_STATES>(outStateD3D12),
 IID_PPV_ARGS(outD3D11Res));
 if (FAILED(hr)) {
 impl_->lastError = Impl::FormatHr("CreateWrappedResource failed", hr);
 return false;
 }
 return true;
}
void D3D11On12WarpPulseBackend::AcquireWrapped(ID3D11Resource* const* resources, uint32_t count) {
 if (impl_ && impl_->d3d11On12 && resources && count > 0u) {
 impl_->d3d11On12->AcquireWrappedResources(resources, count);
 }
}
void D3D11On12WarpPulseBackend::ReleaseWrappedAndFlush(ID3D11Resource* const* resources, uint32_t count) {
 if (impl_ && impl_->d3d11On12 && impl_->d3d11Ctx && resources && count > 0u) {
 impl_->d3d11On12->ReleaseWrappedResources(resources, count);
 impl_->d3d11Ctx->Flush();
 }
}
bool D3D11On12WarpPulseBackend::ExecuteNativePass(WarpPass pass,
 warp_ref::Grid2D grid,
 const WarpPulseGpuConstants& constants,
 const D3D12NativeResourceBindings& resources) {
 if (!impl_ || !impl_->available) {
 return false;
 }
 if (FAILED(impl_->cmdAlloc->Reset()) ||
 FAILED(impl_->cmdList->Reset(impl_->cmdAlloc.Get(), nullptr))) {
 impl_->lastError = "ExecuteNativePass: Reset command list failed";
 return false;
 }
 if (!impl_->d3d12->RecordDispatch(impl_->cmdList.Get(), pass, grid, constants, resources)) {
 impl_->cmdList->Close();
 impl_->lastError = impl_->d3d12->lastError();
 return false;
 }
 if (FAILED(impl_->cmdList->Close())) {
 impl_->lastError = "ExecuteNativePass: Close command list failed";
 return false;
 }
 ID3D12CommandList* lists[1] = { impl_->cmdList.Get() };
 impl_->d3d12->commandQueue()->ExecuteCommandLists(1u, lists);
 if (!impl_->d3d12->WaitForGpu()) {
 impl_->lastError = impl_->d3d12->lastError();
 return false;
 }
 return true;
}
bool D3D11On12WarpPulseBackend::ExecuteNativeScatterGather(warp_ref::Grid2D scatterGrid,
 warp_ref::Grid2D outGrid,
 const WarpPulseGpuConstants& constants,
 const D3D12NativeResourceBindings& resources) {
 if (!impl_ || !impl_->available) {
 return false;
 }
 const uint32_t sw = (resources.scatterW != 0u) ? resources.scatterW : constants.outAndDepthDim[2];
 const uint32_t sh = (resources.scatterH != 0u) ? resources.scatterH : constants.outAndDepthDim[3];
 if (!impl_->d3d12->EnsureScatterBuffer(sw, sh)) {
 impl_->lastError = impl_->d3d12->lastError();
 return false;
 }
 if (FAILED(impl_->cmdAlloc->Reset()) ||
 FAILED(impl_->cmdList->Reset(impl_->cmdAlloc.Get(), nullptr))) {
 impl_->lastError = "ExecuteNativeScatterGather: Reset command list failed";
 return false;
 }
 if (!impl_->d3d12->RecordDispatch(impl_->cmdList.Get(), WarpPass::Pass0_DepthScatter,
 scatterGrid, constants, resources)) {
 impl_->cmdList->Close();
 impl_->lastError = impl_->d3d12->lastError();
 return false;
 }
 impl_->d3d12->RecordScatterBarrier(impl_->cmdList.Get());
 if (!impl_->d3d12->RecordDispatch(impl_->cmdList.Get(), WarpPass::Pass1_GatherInpaintComposite,
 outGrid, constants, resources)) {
 impl_->cmdList->Close();
 impl_->lastError = impl_->d3d12->lastError();
 return false;
 }
 if (FAILED(impl_->cmdList->Close())) {
 impl_->lastError = "ExecuteNativeScatterGather: Close command list failed";
 return false;
 }
 ID3D12CommandList* lists[1] = { impl_->cmdList.Get() };
 impl_->d3d12->commandQueue()->ExecuteCommandLists(1u, lists);
 if (!impl_->d3d12->WaitForGpu()) {
 impl_->lastError = impl_->d3d12->lastError();
 return false;
 }
 return true;
}
void D3D11On12WarpPulseBackend::Dispatch(WarpPass pass,
 warp_ref::Grid2D grid,
 const WarpPulseGpuConstants& constants,
 const WarpPulseResourceBindings& resources) {
 if (impl_ && impl_->d3d12) {
 impl_->d3d12->Dispatch(pass, grid, constants, resources);
 }
}
void D3D11On12WarpPulseBackend::ScatterBarrier() {
 if (impl_ && impl_->d3d12) {
 impl_->d3d12->ScatterBarrier();
 }
}
}
