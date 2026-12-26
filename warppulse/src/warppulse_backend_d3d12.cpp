#include "warppulse_backend_d3d12.h"
#include "warppulse_arch.h"
#include "warppulse_thread_pool.h"
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <d3d12.h>
#include <dxgi1_4.h>
#include <wrl/client.h>
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <immintrin.h>
#include <thread>
#include <vector>
using Microsoft::WRL::ComPtr;
namespace warppulse::wrapper {
namespace {
UINT AlignUp(UINT value, UINT alignment) noexcept {
 return (value + alignment - 1u) & ~(alignment - 1u);
}
std::string WideToUtf8(const wchar_t* wstr) {
 if (wstr == nullptr || wstr[0] == L'\0') {
 return {};
 }
 const int needed = WideCharToMultiByte(CP_UTF8, 0, wstr, -1, nullptr, 0, nullptr, nullptr);
 if (needed <= 1) {
 return {};
 }
 std::string out(static_cast<size_t>(needed - 1), '\0');
 WideCharToMultiByte(CP_UTF8, 0, wstr, -1, out.data(), needed, nullptr, nullptr);
 return out;
}
bool LoadBinaryFile(const std::string& path, std::vector<uint8_t>& outBytes) {
 std::ifstream ifs(path, std::ios::binary | std::ios::ate);
 if (!ifs) {
 return false;
 }
 const std::streamsize size = ifs.tellg();
 if (size <= 0) {
 return false;
 }
 outBytes.resize(static_cast<size_t>(size));
 ifs.seekg(0, std::ios::beg);
 return ifs.read(reinterpret_cast<char*>(outBytes.data()), size).good();
}
}
struct D3D12WarpPulseBackend::Impl {
 bool available = false;
 bool rdna4 = false;
 WarpPulseGpuArch gpuArch = WarpPulseGpuArch::Unknown;
 WarpPulseArchFeatures archFeatures;
 bool deviceLost = false;
 bool ownsDevice = true;
 bool debugLayerEnabled = false;
 std::string adapterName;
 std::string lastError;
 ComPtr<ID3D12Device> device;
 ComPtr<ID3D12CommandQueue> queue;
 ComPtr<ID3D12InfoQueue> infoQueue;
 ComPtr<ID3D12CommandAllocator> allocator;
 ComPtr<ID3D12GraphicsCommandList> cmdList;
 ComPtr<ID3D12Fence> fence;
 UINT64 fenceValue = 0;
 HANDLE fenceEvent = nullptr;
 static constexpr UINT kRingSlots = 8u;
 static constexpr UINT kDescsPerSlot = 10u;
 static constexpr UINT kClearUavDescIndex = kRingSlots * kDescsPerSlot;
 static constexpr UINT kCbStride = 512u;
 ComPtr<ID3D12RootSignature> rootSig;
 ComPtr<ID3D12PipelineState> psos[4];
 ComPtr<ID3D12DescriptorHeap> gpuHeap;
 ComPtr<ID3D12DescriptorHeap> cpuHeap;
 UINT descInc = 0;
 D3D12_CPU_DESCRIPTOR_HANDLE gpuHeapCpuStart{};
 D3D12_GPU_DESCRIPTOR_HANDLE gpuHeapGpuStart{};
 D3D12_CPU_DESCRIPTOR_HANDLE cpuHeapStart{};
 UINT ringCursor = 0;
 ComPtr<ID3D12Resource> cbUpload;
 uint8_t* cbMapped = nullptr;
 ComPtr<ID3D12Resource> scatterBuf;
 D3D12_RESOURCE_STATES scatterState = D3D12_RESOURCE_STATE_UNORDERED_ACCESS;
 uint32_t scatterW = 0;
 uint32_t scatterH = 0;
 uint32_t scatterElemsCount = 0;
 uint32_t scatterGen = 0;
 bool scatterNeedsClear = true;
 ComPtr<ID3D12Resource> dummyRgba32f;
 ComPtr<ID3D12Resource> dummyOutputRgba32f;
 ComPtr<ID3D12Resource> dummyRg32f;
 ComPtr<ID3D12Resource> dummyR32f;
 ComPtr<ID3D12Resource> dummyR8ui;
 ComPtr<ID3D12Resource> dummyMatrixBuf;
 ComPtr<ID3D12Resource> dummyScatterBuf;
 ID3D12GraphicsCommandList* lastP0Cmd = nullptr;
 UINT lastP0Slot = 0;
 D3D12NativeResourceBindings lastP0Res{};
 WarpPulseGpuConstants lastP0Const{};
 uint32_t lastP0DispX = 0;
 uint32_t lastP0DispY = 0;
 bool pass0Pending = false;
 const void* pendingMaskPtr = nullptr;
 struct PooledTex {
  ComPtr<ID3D12Resource> tex;
  ComPtr<ID3D12Resource> stg;
  uint8_t* stgMapped = nullptr;
  uint32_t w = 0;
  uint32_t h = 0;
  UINT pitch = 0;
  D3D12_RESOURCE_STATES state = D3D12_RESOURCE_STATE_COMMON;
  void Reset() {
   if (stg && stgMapped != nullptr) { stg->Unmap(0, nullptr); stgMapped = nullptr; }
   stg.Reset(); tex.Reset(); w = 0; h = 0; pitch = 0; state = D3D12_RESOURCE_STATE_COMMON;
  }
 };
 PooledTex dispSrvs[6];
 PooledTex dispOut;
 ComPtr<ID3D12Resource> dispMatBuf;
 ComPtr<ID3D12Resource> dispMatStg;
 uint8_t* dispMatMapped = nullptr;
 D3D12_RESOURCE_STATES dispMatState = D3D12_RESOURCE_STATE_COMMON;
 void ResetDispatchPool() {
  for (int i = 0; i < 6; ++i) dispSrvs[i].Reset();
  dispOut.Reset();
  if (dispMatStg && dispMatMapped != nullptr) { dispMatStg->Unmap(0, nullptr); dispMatMapped = nullptr; }
  dispMatStg.Reset(); dispMatBuf.Reset(); dispMatState = D3D12_RESOURCE_STATE_COMMON;
 }

 void FlushPendingPass0() {
  if (!pass0Pending) return;
  pass0Pending = false;
  pendingMaskPtr = nullptr;
  if (FAILED(cmdList->Close())) {
   lastError = "ID3D12GraphicsCommandList::Close failed";
   return;
  }
  ID3D12CommandList* lists[1] = {cmdList.Get()};
  queue->ExecuteCommandLists(1, lists);
  WaitForGpu();
 }
 ~Impl() {
 if (available && !deviceLost && queue && fence && fenceEvent != nullptr) {
 FlushPendingPass0();
 WaitForGpu();
 }
 if (cbUpload && cbMapped != nullptr) {
 cbUpload->Unmap(0, nullptr);
 cbMapped = nullptr;
 }
 ResetDispatchPool();
 dummyScatterBuf.Reset();
 dummyMatrixBuf.Reset();
 dummyR8ui.Reset();
 dummyR32f.Reset();
 dummyRg32f.Reset();
 dummyOutputRgba32f.Reset();
 dummyRgba32f.Reset();
 scatterBuf.Reset();
 cbUpload.Reset();
 cpuHeap.Reset();
 gpuHeap.Reset();
 for (int i = 0; i < 4; ++i) {
 psos[i].Reset();
 }
 rootSig.Reset();
 cmdList.Reset();
 allocator.Reset();
 fence.Reset();
 infoQueue.Reset();
 if (fenceEvent != nullptr) {
 CloseHandle(fenceEvent);
 fenceEvent = nullptr;
 }
 queue.Reset();
 device.Reset();
 }
 uint32_t CountDebugErrors() const noexcept {
 if (!infoQueue) {
 return 0u;
 }
 const UINT64 num = infoQueue->GetNumStoredMessages();
 uint32_t errCount = 0u;
 for (UINT64 i = 0; i < num; ++i) {
 SIZE_T msgLen = 0;
 if (FAILED(infoQueue->GetMessage(i, nullptr, &msgLen)) || msgLen == 0) {
 continue;
 }
 std::vector<uint8_t> buf(msgLen);
 auto* msg = reinterpret_cast<D3D12_MESSAGE*>(buf.data());
 if (SUCCEEDED(infoQueue->GetMessage(i, msg, &msgLen))) {
 if (msg->Severity == D3D12_MESSAGE_SEVERITY_CORRUPTION ||
 msg->Severity == D3D12_MESSAGE_SEVERITY_ERROR) {
 ++errCount;
 std::fprintf(stderr, "[D3D12 DEBUG ERROR] %s\n",
 msg->pDescription ? msg->pDescription : "(null)");
 }
 }
 }
 return errCount;
 }
 void MaybeEnableDebugLayer() {
 char envBuf[16]{};
 const DWORD len = GetEnvironmentVariableA("WARPPULSE_D3D12_DEBUG", envBuf, sizeof(envBuf));
 if (len > 0 && envBuf[0] == '1') {
 ComPtr<ID3D12Debug> dbg;
 const HRESULT hr = D3D12GetDebugInterface(IID_PPV_ARGS(&dbg));
 if (SUCCEEDED(hr) && dbg) {
 dbg->EnableDebugLayer();
 debugLayerEnabled = true;
 } else {
 char buf[96]{};
 std::snprintf(buf, sizeof(buf),
 "D3D12GetDebugInterface failed (hr=0x%08lX)",
 static_cast<unsigned long>(hr));
 std::fprintf(stderr, "[D3D12 DEBUG] %s\n", buf);
 }
 }
 }
 bool WaitForGpu() {
 const UINT64 val = ++fenceValue;
 const HRESULT sigHr = queue->Signal(fence.Get(), val);
 if (FAILED(sigHr)) {
 deviceLost = true;
 available = false;
 lastError = "ID3D12CommandQueue::Signal failed";
 return false;
 }
 if (fence->GetCompletedValue() < val) {
  const auto spinDeadline = std::chrono::steady_clock::now() + std::chrono::microseconds(400);
  int spinCount = 0;
  while (fence->GetCompletedValue() < val) {
   if ((++spinCount & 15) == 0 && std::chrono::steady_clock::now() >= spinDeadline) break;
   _mm_pause();
  }
 }
 if (fence->GetCompletedValue() < val) {
 const HRESULT evHr = fence->SetEventOnCompletion(val, fenceEvent);
 if (FAILED(evHr)) {
 deviceLost = true;
 available = false;
 lastError = "ID3D12Fence::SetEventOnCompletion failed";
 return false;
 }
 const DWORD wr = WaitForSingleObject(fenceEvent, 5000u);
 if (wr != WAIT_OBJECT_0) {
 deviceLost = true;
 available = false;
 char buf[96]{};
 std::snprintf(buf, sizeof(buf),
 "D3D12 GPU fence timeout (wr=%lu, reason=0x%08lX)",
 wr, static_cast<unsigned long>(device->GetDeviceRemovedReason()));
 lastError = buf;
 return false;
 }
 }
 const HRESULT removedHr = device->GetDeviceRemovedReason();
 if (FAILED(removedHr)) {
 deviceLost = true;
 available = false;
 char buf[96]{};
 std::snprintf(buf, sizeof(buf),
 "D3D12 device removed (0x%08lX)",
 static_cast<unsigned long>(removedHr));
 lastError = buf;
 return false;
 }
 return true;
 }
 bool CreateTexture2D(uint32_t w, uint32_t h, DXGI_FORMAT fmt, D3D12_RESOURCE_FLAGS flags,
 D3D12_RESOURCE_STATES initState, ComPtr<ID3D12Resource>& outTex) {
 D3D12_HEAP_PROPERTIES heap{};
 heap.Type = D3D12_HEAP_TYPE_DEFAULT;
 D3D12_RESOURCE_DESC desc{};
 desc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
 desc.Width = std::max(1u, w);
 desc.Height = std::max(1u, h);
 desc.DepthOrArraySize = 1;
 desc.MipLevels = 1;
 desc.Format = fmt;
 desc.SampleDesc.Count = 1;
 desc.Layout = D3D12_TEXTURE_LAYOUT_UNKNOWN;
 desc.Flags = flags;
 return SUCCEEDED(device->CreateCommittedResource(
 &heap, D3D12_HEAP_FLAG_NONE, &desc, initState, nullptr, IID_PPV_ARGS(&outTex)));
 }
 bool CreateBuffer(UINT64 size, D3D12_HEAP_TYPE heapType, D3D12_RESOURCE_STATES initState,
 ComPtr<ID3D12Resource>& outBuf) {
 D3D12_HEAP_PROPERTIES heap{};
 heap.Type = heapType;
 D3D12_RESOURCE_DESC desc{};
 desc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
 desc.Width = size;
 desc.Height = 1;
 desc.DepthOrArraySize = 1;
 desc.MipLevels = 1;
 desc.Format = DXGI_FORMAT_UNKNOWN;
 desc.SampleDesc.Count = 1;
 desc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
 return SUCCEEDED(device->CreateCommittedResource(
 &heap, D3D12_HEAP_FLAG_NONE, &desc, initState, nullptr, IID_PPV_ARGS(&outBuf)));
 }
 void Transition(ID3D12Resource* res, D3D12_RESOURCE_STATES before, D3D12_RESOURCE_STATES after) {
 if (before == after) {
 return;
 }
 D3D12_RESOURCE_BARRIER b{};
 b.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
 b.Transition.pResource = res;
 b.Transition.StateBefore = before;
 b.Transition.StateAfter = after;
 b.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
 cmdList->ResourceBarrier(1, &b);
 }
 bool UploadTexture(ID3D12Resource* dstTex, uint32_t w, uint32_t h, DXGI_FORMAT fmt,
 const void* srcData, uint32_t bytesPerPixel,
 ComPtr<ID3D12Resource>& stagingOut) {
 const UINT rowBytes = w * bytesPerPixel;
 const UINT pitch = AlignUp(rowBytes, D3D12_TEXTURE_DATA_PITCH_ALIGNMENT);
 const UINT64 totalSize = static_cast<UINT64>(pitch) * static_cast<UINT64>(h);
 if (!CreateBuffer(totalSize, D3D12_HEAP_TYPE_UPLOAD, D3D12_RESOURCE_STATE_GENERIC_READ, stagingOut)) {
 return false;
 }
 uint8_t* mapped = nullptr;
 if (FAILED(stagingOut->Map(0, nullptr, reinterpret_cast<void**>(&mapped)))) {
 return false;
 }
 if (srcData != nullptr) {
 const auto* srcBytes = static_cast<const uint8_t*>(srcData);
 for (uint32_t y = 0; y < h; ++y) {
 std::memcpy(mapped + static_cast<size_t>(y) * pitch,
 srcBytes + static_cast<size_t>(y) * rowBytes,
 rowBytes);
 }
 } else {
 std::memset(mapped, 0, static_cast<size_t>(totalSize));
 }
 stagingOut->Unmap(0, nullptr);
 D3D12_TEXTURE_COPY_LOCATION dst{};
 dst.pResource = dstTex;
 dst.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
 dst.SubresourceIndex = 0;
 D3D12_TEXTURE_COPY_LOCATION src{};
 src.pResource = stagingOut.Get();
 src.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
 src.PlacedFootprint.Offset = 0;
 src.PlacedFootprint.Footprint.Format = fmt;
 src.PlacedFootprint.Footprint.Width = w;
 src.PlacedFootprint.Footprint.Height = h;
 src.PlacedFootprint.Footprint.Depth = 1;
 src.PlacedFootprint.Footprint.RowPitch = pitch;
 cmdList->CopyTextureRegion(&dst, 0, 0, 0, &src, nullptr);
 return true;
 }
 bool CreateUavBuffer(UINT64 size, D3D12_RESOURCE_STATES initState,
 ComPtr<ID3D12Resource>& outBuf) {
 D3D12_HEAP_PROPERTIES heap{};
 heap.Type = D3D12_HEAP_TYPE_DEFAULT;
 D3D12_RESOURCE_DESC desc{};
 desc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
 desc.Width = size;
 desc.Height = 1;
 desc.DepthOrArraySize = 1;
 desc.MipLevels = 1;
 desc.Format = DXGI_FORMAT_UNKNOWN;
 desc.SampleDesc.Count = 1;
 desc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
 desc.Flags = D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS;
 return SUCCEEDED(device->CreateCommittedResource(
 &heap, D3D12_HEAP_FLAG_NONE, &desc, initState, nullptr, IID_PPV_ARGS(&outBuf)));
 }
 void CreateStructuredUav(ID3D12Resource* buf, UINT numElements, UINT stride, UINT uavSlot, UINT ringSlot = 0u) {
 D3D12_UNORDERED_ACCESS_VIEW_DESC desc{};
 desc.Format = DXGI_FORMAT_UNKNOWN;
 desc.ViewDimension = D3D12_UAV_DIMENSION_BUFFER;
 desc.Buffer.FirstElement = 0;
 desc.Buffer.NumElements = numElements;
 desc.Buffer.StructureByteStride = stride;
 desc.Buffer.CounterOffsetInBytes = 0;
 desc.Buffer.Flags = D3D12_BUFFER_UAV_FLAG_NONE;
 D3D12_CPU_DESCRIPTOR_HANDLE gh = gpuHeapCpuStart;
 gh.ptr += static_cast<SIZE_T>(ringSlot * kDescsPerSlot + 8u + uavSlot) * descInc;
 device->CreateUnorderedAccessView(buf, nullptr, &desc, gh);
 }
 void CreateStructuredSrv(ID3D12Resource* buf, UINT numElements, UINT stride, UINT srvSlot, UINT ringSlot = 0u) {
 D3D12_SHADER_RESOURCE_VIEW_DESC desc{};
 desc.Format = DXGI_FORMAT_UNKNOWN;
 desc.ViewDimension = D3D12_SRV_DIMENSION_BUFFER;
 desc.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
 desc.Buffer.FirstElement = 0;
 desc.Buffer.NumElements = numElements;
 desc.Buffer.StructureByteStride = stride;
 desc.Buffer.Flags = D3D12_BUFFER_SRV_FLAG_NONE;
 D3D12_CPU_DESCRIPTOR_HANDLE gh = gpuHeapCpuStart;
 gh.ptr += static_cast<SIZE_T>(ringSlot * kDescsPerSlot + srvSlot) * descInc;
 device->CreateShaderResourceView(buf, &desc, gh);
 }
 bool EnsureScatter(uint32_t targetScatterW, uint32_t targetScatterH) {
 if (targetScatterW < 1u) targetScatterW = 1u;
 if (targetScatterH < 1u) targetScatterH = 1u;
 const UINT tilesX = (targetScatterW + 7u) >> 3;
 const UINT tilesY = (targetScatterH + 7u) >> 3;
 const UINT scatterElems = tilesX * tilesY * 64u;
 const UINT64 scatterBytes = static_cast<UINT64>(scatterElems) * sizeof(uint64_t);
 if (!scatterBuf || scatterW != targetScatterW || scatterH != targetScatterH) {
 lastP0Cmd = nullptr;
 scatterBuf.Reset();
 if (!CreateUavBuffer(scatterBytes, D3D12_RESOURCE_STATE_UNORDERED_ACCESS, scatterBuf)) {
 lastError = "Failed to allocate linear uint64 scatter buffer";
 available = false;
 return false;
 }
 D3D12_UNORDERED_ACCESS_VIEW_DESC clearDesc{};
 clearDesc.Format = DXGI_FORMAT_R32_TYPELESS;
 clearDesc.ViewDimension = D3D12_UAV_DIMENSION_BUFFER;
 clearDesc.Buffer.FirstElement = 0;
 clearDesc.Buffer.NumElements = scatterElems * 2u;
 clearDesc.Buffer.StructureByteStride = 0;
 clearDesc.Buffer.CounterOffsetInBytes = 0;
 clearDesc.Buffer.Flags = D3D12_BUFFER_UAV_FLAG_RAW;
 D3D12_CPU_DESCRIPTOR_HANDLE gh = gpuHeapCpuStart;
 gh.ptr += static_cast<SIZE_T>(kClearUavDescIndex) * descInc;
 device->CreateUnorderedAccessView(scatterBuf.Get(), nullptr, &clearDesc, gh);
 D3D12_CPU_DESCRIPTOR_HANDLE ch = cpuHeapStart;
 device->CreateUnorderedAccessView(scatterBuf.Get(), nullptr, &clearDesc, ch);
 scatterW = targetScatterW;
 scatterH = targetScatterH;
 scatterElemsCount = scatterElems;
 scatterState = D3D12_RESOURCE_STATE_UNORDERED_ACCESS;
 scatterNeedsClear = true;
 }
 return true;
 }
 void ClearScatterUav(ID3D12GraphicsCommandList* cl) {
 if (scatterState != D3D12_RESOURCE_STATE_UNORDERED_ACCESS) {
  D3D12_RESOURCE_BARRIER tb{};
  tb.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
  tb.Transition.pResource = scatterBuf.Get();
  tb.Transition.StateBefore = scatterState;
  tb.Transition.StateAfter = D3D12_RESOURCE_STATE_UNORDERED_ACCESS;
  tb.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
  cl->ResourceBarrier(1, &tb);
  scatterState = D3D12_RESOURCE_STATE_UNORDERED_ACCESS;
 }
 D3D12_GPU_DESCRIPTOR_HANDLE gpuClear = gpuHeapGpuStart;
 gpuClear.ptr += static_cast<SIZE_T>(kClearUavDescIndex) * descInc;
 D3D12_CPU_DESCRIPTOR_HANDLE cpuClear = cpuHeapStart;
 const UINT zeroVals[4] = {0u, 0u, 0u, 0u};
 cl->ClearUnorderedAccessViewUint(gpuClear, cpuClear, scatterBuf.Get(), zeroVals, 0, nullptr);
 D3D12_RESOURCE_BARRIER uavBarrier{};
 uavBarrier.Type = D3D12_RESOURCE_BARRIER_TYPE_UAV;
 uavBarrier.UAV.pResource = scatterBuf.Get();
 cl->ResourceBarrier(1, &uavBarrier);
 }
 bool TryCreateDevice(IDXGIAdapter1* adapter, const char* fallbackName) {
 ComPtr<ID3D12Device> dev;
 if (FAILED(D3D12CreateDevice(adapter, D3D_FEATURE_LEVEL_12_0, IID_PPV_ARGS(&dev)))) {
 return false;
 }
 D3D12_FEATURE_DATA_SHADER_MODEL sm{};
 sm.HighestShaderModel = D3D_SHADER_MODEL_6_6;
 if (FAILED(dev->CheckFeatureSupport(D3D12_FEATURE_SHADER_MODEL, &sm, sizeof(sm))) ||
 sm.HighestShaderModel < D3D_SHADER_MODEL_6_6) {
 return false;
 }
 D3D12_FEATURE_DATA_D3D12_OPTIONS1 opt1{};
 if (FAILED(dev->CheckFeatureSupport(D3D12_FEATURE_D3D12_OPTIONS1, &opt1, sizeof(opt1))) ||
 !opt1.Int64ShaderOps) {
 return false;
 }
 DXGI_ADAPTER_DESC1 desc{};
 if (adapter != nullptr && SUCCEEDED(adapter->GetDesc1(&desc))) {
 adapterName = WideToUtf8(desc.Description);
 rdna4 = (desc.VendorId == 0x1002u && desc.DeviceId >= 0x7550u && desc.DeviceId <= 0x759Fu);
 gpuArch = classifyArch(static_cast<uint16_t>(desc.VendorId), static_cast<uint16_t>(desc.DeviceId));
 archFeatures.int64ShaderOps = true; archFeatures.highestShaderModel = 0x6600u;
 archFeatures.subgroupSize = opt1.WaveLaneCountMin;
 if (const char* emu = std::getenv("WARPPULSE_EMULATE_GFX")) {
  if (std::strcmp(emu, "gfx9") == 0) { gpuArch = WarpPulseGpuArch::Rdna1_Gfx9; archFeatures.subgroupSize = 32; }
  else if (std::strcmp(emu, "gfx10") == 0) { gpuArch = WarpPulseGpuArch::Rdna2_Gfx10; archFeatures.subgroupSize = 32; }
  else if (std::strcmp(emu, "gfx11") == 0) { gpuArch = WarpPulseGpuArch::Rdna3_Gfx11; archFeatures.subgroupSize = 32; }
  else if (std::strcmp(emu, "gfx12") == 0) { gpuArch = WarpPulseGpuArch::Rdna4_Gfx12; archFeatures.subgroupSize = 64; }
  else if (std::strcmp(emu, "generic") == 0) { gpuArch = WarpPulseGpuArch::NonAmd; archFeatures.subgroupSize = 32; }
 }
 } else {
 adapterName = fallbackName;
 rdna4 = false;
 }
 device = dev;
 return true;
 }
 bool InitOwned(const std::string& shaderDir, bool preferWarp) {
 ownsDevice = true;
 MaybeEnableDebugLayer();
 ComPtr<IDXGIFactory4> factory;
 if (FAILED(CreateDXGIFactory1(IID_PPV_ARGS(&factory)))) {
 lastError = "CreateDXGIFactory1 failed";
 return false;
 }
 if (preferWarp) {
 ComPtr<IDXGIAdapter1> warp;
 if (SUCCEEDED(factory->EnumWarpAdapter(IID_PPV_ARGS(&warp)))) {
 TryCreateDevice(warp.Get(), "WARP");
 }
 }
 if (!device) {
 for (UINT i = 0;; ++i) {
 ComPtr<IDXGIAdapter1> adapter;
 if (factory->EnumAdapters1(i, &adapter) == DXGI_ERROR_NOT_FOUND) {
 break;
 }
 DXGI_ADAPTER_DESC1 desc{};
 adapter->GetDesc1(&desc);
 if (desc.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) {
 continue;
 }
 if (TryCreateDevice(adapter.Get(), "Hardware")) {
 break;
 }
 }
 }
 if (!device && !preferWarp) {
 ComPtr<IDXGIAdapter1> warp;
 if (SUCCEEDED(factory->EnumWarpAdapter(IID_PPV_ARGS(&warp)))) {
 TryCreateDevice(warp.Get(), "WARP");
 }
 }
 if (!device) {
 lastError = "No D3D12 SM 6.6 + Int64ShaderOps adapter found";
 return false;
 }
 device.As(&infoQueue);
 D3D12_COMMAND_QUEUE_DESC qd{};
 qd.Type = D3D12_COMMAND_LIST_TYPE_DIRECT;
 if (FAILED(device->CreateCommandQueue(&qd, IID_PPV_ARGS(&queue)))) {
 lastError = "CreateCommandQueue failed";
 return false;
 }
 return InitPipelineAndResources(shaderDir);
 }
 bool InitExternal(ID3D12Device* extDev, ID3D12CommandQueue* extQueue, const std::string& shaderDir) {
 ownsDevice = false;
 if (extDev == nullptr || extQueue == nullptr) {
 lastError = "External D3D12 device or queue is null";
 return false;
 }
 D3D12_FEATURE_DATA_SHADER_MODEL sm{};
 sm.HighestShaderModel = D3D_SHADER_MODEL_6_6;
 if (FAILED(extDev->CheckFeatureSupport(D3D12_FEATURE_SHADER_MODEL, &sm, sizeof(sm))) ||
 sm.HighestShaderModel < D3D_SHADER_MODEL_6_6) {
 lastError = "External D3D12 device does not support Shader Model 6.6";
 return false;
 }
 D3D12_FEATURE_DATA_D3D12_OPTIONS1 opt1{};
 if (FAILED(extDev->CheckFeatureSupport(D3D12_FEATURE_D3D12_OPTIONS1, &opt1, sizeof(opt1))) ||
 !opt1.Int64ShaderOps) {
 lastError = "External D3D12 device does not support Int64ShaderOps";
 return false;
 }
 device = extDev;
 queue = extQueue;
 device.As(&infoQueue);
 adapterName = "External D3D12 Device";
 rdna4 = false; gpuArch = WarpPulseGpuArch::Unknown;
 ComPtr<IDXGIFactory4> factory;
 if (SUCCEEDED(CreateDXGIFactory1(IID_PPV_ARGS(&factory)))) {
 const LUID luid = extDev->GetAdapterLuid();
 ComPtr<IDXGIAdapter1> adapter;
 if (SUCCEEDED(factory->EnumAdapterByLuid(luid, IID_PPV_ARGS(&adapter)))) {
 DXGI_ADAPTER_DESC1 desc{};
 if (SUCCEEDED(adapter->GetDesc1(&desc))) {
 adapterName = WideToUtf8(desc.Description);
 rdna4 = (desc.VendorId == 0x1002u && desc.DeviceId >= 0x7550u && desc.DeviceId <= 0x759Fu);
 gpuArch = classifyArch(static_cast<uint16_t>(desc.VendorId), static_cast<uint16_t>(desc.DeviceId));
 archFeatures.int64ShaderOps = true; archFeatures.highestShaderModel = 0x6600u;
 D3D12_FEATURE_DATA_D3D12_OPTIONS1 extOpts1{};
 if (SUCCEEDED(device->CheckFeatureSupport(D3D12_FEATURE_D3D12_OPTIONS1, &extOpts1, sizeof(extOpts1)))) {
  archFeatures.subgroupSize = extOpts1.WaveLaneCountMin;
 }
 if (const char* emu = std::getenv("WARPPULSE_EMULATE_GFX")) {
  if (std::strcmp(emu, "gfx9") == 0) { gpuArch = WarpPulseGpuArch::Rdna1_Gfx9; archFeatures.subgroupSize = 32; }
  else if (std::strcmp(emu, "gfx10") == 0) { gpuArch = WarpPulseGpuArch::Rdna2_Gfx10; archFeatures.subgroupSize = 32; }
  else if (std::strcmp(emu, "gfx11") == 0) { gpuArch = WarpPulseGpuArch::Rdna3_Gfx11; archFeatures.subgroupSize = 32; }
  else if (std::strcmp(emu, "gfx12") == 0) { gpuArch = WarpPulseGpuArch::Rdna4_Gfx12; archFeatures.subgroupSize = 64; }
  else if (std::strcmp(emu, "generic") == 0) { gpuArch = WarpPulseGpuArch::NonAmd; archFeatures.subgroupSize = 32; }
 }
 }
 }
 }
 return InitPipelineAndResources(shaderDir);
 }
 bool InitPipelineAndResources(const std::string& shaderDir) {
 if (FAILED(device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&allocator)))) {
 lastError = "CreateCommandAllocator failed";
 return false;
 }
 if (FAILED(device->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, allocator.Get(),
 nullptr, IID_PPV_ARGS(&cmdList)))) {
 lastError = "CreateCommandList failed";
 return false;
 }
 cmdList->Close();
 if (FAILED(device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&fence)))) {
 lastError = "CreateFence failed";
 return false;
 }
 fenceEvent = CreateEventW(nullptr, FALSE, FALSE, nullptr);
 if (fenceEvent == nullptr) {
 lastError = "CreateEventW failed";
 return false;
 }
 D3D12_DESCRIPTOR_RANGE srvRange{};
 srvRange.RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
 srvRange.NumDescriptors = 8;
 srvRange.BaseShaderRegister = 0;
 srvRange.OffsetInDescriptorsFromTableStart = 0;
 D3D12_DESCRIPTOR_RANGE uavRange{};
 uavRange.RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_UAV;
 uavRange.NumDescriptors = 2;
 uavRange.BaseShaderRegister = 0;
 uavRange.OffsetInDescriptorsFromTableStart = 0;
 D3D12_ROOT_PARAMETER params[3]{};
 params[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV;
 params[0].Descriptor.ShaderRegister = 0;
 params[0].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;
 params[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
 params[1].DescriptorTable.NumDescriptorRanges = 1;
 params[1].DescriptorTable.pDescriptorRanges = &srvRange;
 params[1].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;
 params[2].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
 params[2].DescriptorTable.NumDescriptorRanges = 1;
 params[2].DescriptorTable.pDescriptorRanges = &uavRange;
 params[2].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;
 D3D12_ROOT_SIGNATURE_DESC rsDesc{};
 rsDesc.NumParameters = 3;
 rsDesc.pParameters = params;
 rsDesc.Flags = D3D12_ROOT_SIGNATURE_FLAG_NONE;
 ComPtr<ID3DBlob> sigBlob, errBlob;
 if (FAILED(D3D12SerializeRootSignature(&rsDesc, D3D_ROOT_SIGNATURE_VERSION_1, &sigBlob, &errBlob))) {
 lastError = "D3D12SerializeRootSignature failed";
 return false;
 }
 if (FAILED(device->CreateRootSignature(0, sigBlob->GetBufferPointer(),
 sigBlob->GetBufferSize(), IID_PPV_ARGS(&rootSig)))) {
 lastError = "CreateRootSignature failed";
 return false;
 }
 static const char* kDxilNames[4] = {
 "pass0_depth_scatter.dxil",
 "pass1_gather_inpaint_composite.dxil",
 "pass2_passthrough_composite.dxil",
 "pass3_fast_single_gather.dxil",
 };
 for (int i = 0; i < 4; ++i) {
 std::vector<uint8_t> bytecode;
 const std::string variantDir = shaderDir + "/" + shaderVariantFor(gpuArch);
 const std::string fullPath = (std::ifstream(variantDir + "/" + kDxilNames[0]).good() ? variantDir : shaderDir) + "/" + kDxilNames[i];
 if (!LoadBinaryFile(fullPath, bytecode)) {
 lastError = "Failed to load DXIL shader: " + fullPath;
 return false;
 }
 D3D12_COMPUTE_PIPELINE_STATE_DESC psoDesc{};
 psoDesc.pRootSignature = rootSig.Get();
 psoDesc.CS.pShaderBytecode = bytecode.data();
 psoDesc.CS.BytecodeLength = bytecode.size();
 if (FAILED(device->CreateComputePipelineState(&psoDesc, IID_PPV_ARGS(&psos[i])))) {
 lastError = "CreateComputePipelineState failed for " + fullPath;
 return false;
 }
 }
 D3D12_DESCRIPTOR_HEAP_DESC gpuHeapDesc{};
 gpuHeapDesc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
 gpuHeapDesc.NumDescriptors = kRingSlots * kDescsPerSlot + 1u;
 gpuHeapDesc.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
 if (FAILED(device->CreateDescriptorHeap(&gpuHeapDesc, IID_PPV_ARGS(&gpuHeap)))) {
 lastError = "CreateDescriptorHeap (GPU) failed";
 return false;
 }
 D3D12_DESCRIPTOR_HEAP_DESC cpuHeapDesc{};
 cpuHeapDesc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
 cpuHeapDesc.NumDescriptors = 2;
 cpuHeapDesc.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_NONE;
 if (FAILED(device->CreateDescriptorHeap(&cpuHeapDesc, IID_PPV_ARGS(&cpuHeap)))) {
 lastError = "CreateDescriptorHeap (CPU) failed";
 return false;
 }
 descInc = device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
 gpuHeapCpuStart = gpuHeap->GetCPUDescriptorHandleForHeapStart();
 gpuHeapGpuStart = gpuHeap->GetGPUDescriptorHandleForHeapStart();
 cpuHeapStart = cpuHeap->GetCPUDescriptorHandleForHeapStart();
 if (!CreateBuffer(static_cast<UINT64>(kRingSlots) * kCbStride,
 D3D12_HEAP_TYPE_UPLOAD, D3D12_RESOURCE_STATE_GENERIC_READ, cbUpload)) {
 lastError = "CreateBuffer (CBV upload) failed";
 return false;
 }
 if (FAILED(cbUpload->Map(0, nullptr, reinterpret_cast<void**>(&cbMapped)))) {
 lastError = "Map (CBV upload) failed";
 return false;
 }
 allocator->Reset();
 cmdList->Reset(allocator.Get(), nullptr);
 ComPtr<ID3D12Resource> dStg0, dStg1, dStg2, dStg3, dStgMat;
 auto initDummyTex = [&](DXGI_FORMAT fmt, UINT bpp, ComPtr<ID3D12Resource>& tex, ComPtr<ID3D12Resource>& stg) {
 CreateTexture2D(1u, 1u, fmt, D3D12_RESOURCE_FLAG_NONE, D3D12_RESOURCE_STATE_COPY_DEST, tex);
 UploadTexture(tex.Get(), 1u, 1u, fmt, nullptr, bpp, stg);
 Transition(tex.Get(), D3D12_RESOURCE_STATE_COPY_DEST,
 D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
 };
 initDummyTex(DXGI_FORMAT_R32G32B32A32_FLOAT, 16u, dummyRgba32f, dStg0);
 initDummyTex(DXGI_FORMAT_R32G32_FLOAT, 8u, dummyRg32f, dStg1);
 initDummyTex(DXGI_FORMAT_R32_FLOAT, 4u, dummyR32f, dStg2);
 initDummyTex(DXGI_FORMAT_R8_UINT, 1u, dummyR8ui, dStg3);
 CreateTexture2D(1u, 1u, DXGI_FORMAT_R32G32B32A32_FLOAT,
 D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS,
 D3D12_RESOURCE_STATE_UNORDERED_ACCESS, dummyOutputRgba32f);
 CreateBuffer(128u, D3D12_HEAP_TYPE_DEFAULT, D3D12_RESOURCE_STATE_COPY_DEST, dummyMatrixBuf);
 CreateUavBuffer(64u, D3D12_RESOURCE_STATE_UNORDERED_ACCESS, dummyScatterBuf);
 CreateBuffer(128u, D3D12_HEAP_TYPE_UPLOAD, D3D12_RESOURCE_STATE_GENERIC_READ, dStgMat);
 void* mPtr = nullptr;
 if (SUCCEEDED(dStgMat->Map(0, nullptr, &mPtr))) {
 std::memset(mPtr, 0, 128u);
 dStgMat->Unmap(0, nullptr);
 }
 cmdList->CopyBufferRegion(dummyMatrixBuf.Get(), 0, dStgMat.Get(), 0, 128u);
 Transition(dummyMatrixBuf.Get(), D3D12_RESOURCE_STATE_COPY_DEST,
 D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
 cmdList->Close();
 ID3D12CommandList* initLists[1] = {cmdList.Get()};
 queue->ExecuteCommandLists(1, initLists);
 if (!WaitForGpu()) {
 return false;
 }
 available = true;
 return true;
 }
 void CreateSrv2D(ID3D12Resource* tex, DXGI_FORMAT fmt, UINT slot, UINT ringSlot = 0u) {
 D3D12_SHADER_RESOURCE_VIEW_DESC desc{};
 desc.Format = fmt;
 desc.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
 desc.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
 desc.Texture2D.MipLevels = 1;
 D3D12_CPU_DESCRIPTOR_HANDLE h = gpuHeapCpuStart;
 h.ptr += static_cast<SIZE_T>(ringSlot * kDescsPerSlot + slot) * descInc;
 device->CreateShaderResourceView(tex, &desc, h);
 }
 void CreateUav2D(ID3D12Resource* tex, DXGI_FORMAT fmt, UINT uavSlot, UINT ringSlot = 0u) {
 D3D12_UNORDERED_ACCESS_VIEW_DESC desc{};
 desc.Format = fmt;
 desc.ViewDimension = D3D12_UAV_DIMENSION_TEXTURE2D;
 desc.Texture2D.MipSlice = 0;
 D3D12_CPU_DESCRIPTOR_HANDLE gh = gpuHeapCpuStart;
 gh.ptr += static_cast<SIZE_T>(ringSlot * kDescsPerSlot + 8u + uavSlot) * descInc;
 device->CreateUnorderedAccessView(tex, nullptr, &desc, gh);
 }
};
D3D12WarpPulseBackend::D3D12WarpPulseBackend(const std::string& shaderDir, bool preferWarp)
 : impl_(std::make_unique<Impl>()) {
 AcquireThreadPool();
 impl_->InitOwned(shaderDir, preferWarp);
}
D3D12WarpPulseBackend::D3D12WarpPulseBackend(ID3D12Device* externalDevice,
 ID3D12CommandQueue* externalQueue,
 const std::string& shaderDir)
 : impl_(std::make_unique<Impl>()) {
 AcquireThreadPool();
 impl_->InitExternal(externalDevice, externalQueue, shaderDir);
}
D3D12WarpPulseBackend::~D3D12WarpPulseBackend() {
 impl_.reset();
 ReleaseThreadPool();
}
bool D3D12WarpPulseBackend::isAvailable() const noexcept {
 return impl_->available;
}
bool D3D12WarpPulseBackend::isRdna4() const noexcept { return impl_ && impl_->rdna4; }
WarpPulseGpuArch D3D12WarpPulseBackend::arch() const noexcept { return impl_ ? impl_->gpuArch : WarpPulseGpuArch::Unknown; }
const char* D3D12WarpPulseBackend::archName() const noexcept { return ::warppulse::wrapper::archName(arch()); }
const WarpPulseArchFeatures& D3D12WarpPulseBackend::archFeatures() const noexcept { static const WarpPulseArchFeatures kEmpty{}; return impl_ ? impl_->archFeatures : kEmpty; }
bool D3D12WarpPulseBackend::deviceRemoved() const noexcept {
 return impl_->deviceLost;
}
uint32_t D3D12WarpPulseBackend::debugErrorCount() const noexcept {
 return impl_->CountDebugErrors();
}
const std::string& D3D12WarpPulseBackend::adapterName() const noexcept {
 return impl_->adapterName;
}
const std::string& D3D12WarpPulseBackend::lastError() const noexcept {
 return impl_->lastError;
}
ID3D12Device* D3D12WarpPulseBackend::device() const noexcept {
 return impl_->device.Get();
}
ID3D12CommandQueue* D3D12WarpPulseBackend::commandQueue() const noexcept {
 return impl_->queue.Get();
}
ID3D12Resource* D3D12WarpPulseBackend::scatterBuffer() const noexcept {
 return impl_->scatterBuf.Get();
}
bool D3D12WarpPulseBackend::EnsureScatterBuffer(uint32_t width, uint32_t height) {
 return impl_->available && impl_->EnsureScatter(width, height);
}
bool D3D12WarpPulseBackend::WaitForGpu() {
 if (!impl_->available) return false;
 impl_->FlushPendingPass0();
 impl_->lastP0Cmd = nullptr;
 return impl_->WaitForGpu();
}
void D3D12WarpPulseBackend::RecordScatterBarrier(ID3D12GraphicsCommandList* cmdList) {
 if (!impl_->available || cmdList == nullptr || !impl_->scatterBuf) {
 return;
 }
 if (impl_->scatterState == D3D12_RESOURCE_STATE_UNORDERED_ACCESS) {
  D3D12_RESOURCE_BARRIER tb{};
  tb.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
  tb.Transition.pResource = impl_->scatterBuf.Get();
  tb.Transition.StateBefore = D3D12_RESOURCE_STATE_UNORDERED_ACCESS;
  tb.Transition.StateAfter = D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE;
  tb.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
  cmdList->ResourceBarrier(1, &tb);
  impl_->scatterState = D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE;
 } else {
  D3D12_RESOURCE_BARRIER uavBarrier{};
  uavBarrier.Type = D3D12_RESOURCE_BARRIER_TYPE_UAV;
  uavBarrier.UAV.pResource = impl_->scatterBuf.Get();
  cmdList->ResourceBarrier(1, &uavBarrier);
 }
}
bool D3D12WarpPulseBackend::RecordDispatch(ID3D12GraphicsCommandList* cmdList,
 WarpPass pass,
 warp_ref::Grid2D grid,
 const WarpPulseGpuConstants& constants,
 const D3D12NativeResourceBindings& res,
 bool emitOutputBarrier) {
 if (!impl_->available || cmdList == nullptr) {
 return false;
 }
 impl_->FlushPendingPass0();
 const bool usesScatter = (pass == WarpPass::Pass0_DepthScatter || pass == WarpPass::Pass1_GatherInpaintComposite);
 if (usesScatter) {
  const uint32_t rawSW = (res.scatterW > 0u) ? res.scatterW : constants.outAndDepthDim[2];
  const uint32_t rawSH = (res.scatterH > 0u) ? res.scatterH : constants.outAndDepthDim[3];
  const uint32_t targetSW = (rawSW >= 1u && rawSW <= 16384u) ? rawSW : 1u;
  const uint32_t targetSH = (rawSH >= 1u && rawSH <= 16384u) ? rawSH : 1u;
  if (!impl_->EnsureScatter(targetSW, targetSH)) {
   return false;
  }
 }
 uint32_t dispX = std::max(1u, grid.x);
 uint32_t dispY = std::max(1u, grid.y);
 if (pass == WarpPass::Pass0_DepthScatter) {
  const uint32_t wg = warp_ref::workgroupSize();
  dispX = std::min(dispX, std::max(1u, (constants.outAndDepthDim[2] + wg - 1u) / wg));
  dispY = std::min(dispY, std::max(1u, (constants.outAndDepthDim[3] + wg - 1u) / wg));
 }
 const bool reuseP0Slot =
  (pass == WarpPass::Pass1_GatherInpaintComposite &&
   cmdList == impl_->lastP0Cmd &&
   dispX == impl_->lastP0DispX &&
   dispY == impl_->lastP0DispY &&
   res.backbuffer == impl_->lastP0Res.backbuffer &&
   res.hudless == impl_->lastP0Res.hudless &&
   res.ui == impl_->lastP0Res.ui &&
   res.motionVecs == impl_->lastP0Res.motionVecs &&
   res.depth == impl_->lastP0Res.depth &&
   res.noWarpMask == impl_->lastP0Res.noWarpMask &&
   res.matrixBuf == impl_->lastP0Res.matrixBuf &&
   res.output == impl_->lastP0Res.output &&
   std::memcmp(&constants, &impl_->lastP0Const, sizeof(constants)) == 0);
 UINT slot = 0u;
 if (reuseP0Slot) {
  slot = impl_->lastP0Slot;
  impl_->lastP0Cmd = nullptr;
 } else {
  slot = impl_->ringCursor;
  impl_->ringCursor = (impl_->ringCursor + 1u) % Impl::kRingSlots;
  if (pass == WarpPass::Pass0_DepthScatter) {
   impl_->scatterGen++;
   if (impl_->scatterGen >= 32768u || impl_->scatterGen == 0u) {
    impl_->scatterGen = 1u;
    impl_->scatterNeedsClear = true;
   }
   impl_->lastP0Cmd = cmdList;
   impl_->lastP0Slot = slot;
   impl_->lastP0Res = res;
   impl_->lastP0Const = constants;
   impl_->lastP0DispX = dispX;
   impl_->lastP0DispY = dispY;
  } else {
   impl_->lastP0Cmd = nullptr;
  }
  WarpPulseGpuConstants patched = constants;
  const uint32_t hasMv = (patched.extentPad[2] & 9u);
  const uint32_t hasUi = (res.ui != nullptr) ? 2u : 0u;
  patched.extentPad[0] = dispX;
  patched.extentPad[1] = dispY;
  patched.extentPad[2] = hasMv | hasUi | 4u | (impl_->scatterGen << 16);
  std::memcpy(impl_->cbMapped + static_cast<size_t>(slot) * Impl::kCbStride,
  &patched, sizeof(patched));
  ID3D12Resource* scRes = impl_->scatterBuf ? impl_->scatterBuf.Get() : impl_->dummyScatterBuf.Get();
  const UINT scatterElems = impl_->scatterBuf ? impl_->scatterElemsCount : 8u;
  ID3D12Resource* key[7] = {
   res.backbuffer ? res.backbuffer : impl_->dummyRgba32f.Get(),
   res.hudless ? res.hudless : impl_->dummyRgba32f.Get(),
   res.ui ? res.ui : impl_->dummyRgba32f.Get(),
   res.motionVecs ? res.motionVecs : impl_->dummyRg32f.Get(),
   res.depth ? res.depth : impl_->dummyR32f.Get(),
   res.noWarpMask ? res.noWarpMask : impl_->dummyR8ui.Get(),
   res.matrixBuf ? res.matrixBuf : impl_->dummyMatrixBuf.Get(),
  };
  ID3D12Resource* outRes = res.output ? res.output : impl_->dummyOutputRgba32f.Get();
  DXGI_FORMAT outFmt = res.output ? res.output->GetDesc().Format : DXGI_FORMAT_R32G32B32A32_FLOAT;
  if (outFmt == DXGI_FORMAT_R8G8B8A8_UNORM_SRGB) outFmt = DXGI_FORMAT_R8G8B8A8_UNORM;
  else if (outFmt == DXGI_FORMAT_B8G8R8A8_UNORM_SRGB) outFmt = DXGI_FORMAT_B8G8R8A8_UNORM;
  impl_->CreateSrv2D(key[0], DXGI_FORMAT_R32G32B32A32_FLOAT, 0u, slot);
  impl_->CreateSrv2D(key[1], DXGI_FORMAT_R32G32B32A32_FLOAT, 1u, slot);
  impl_->CreateSrv2D(key[2], DXGI_FORMAT_R32G32B32A32_FLOAT, 2u, slot);
  impl_->CreateSrv2D(key[3], DXGI_FORMAT_R32G32_FLOAT, 3u, slot);
  impl_->CreateSrv2D(key[4], DXGI_FORMAT_R32_FLOAT, 4u, slot);
  impl_->CreateSrv2D(key[5], DXGI_FORMAT_R8_UINT, 5u, slot);
  impl_->CreateStructuredSrv(key[6], 1u, sizeof(WarpPulseMatrixBufferGpu), 6u, slot);
  impl_->CreateStructuredSrv(scRes, scatterElems, sizeof(uint64_t), 7u, slot);
  impl_->CreateStructuredUav(scRes, scatterElems, sizeof(uint64_t), 0u, slot);
  impl_->CreateUav2D(outRes, outFmt, 1u, slot);
 }
 ID3D12DescriptorHeap* heaps[1] = {impl_->gpuHeap.Get()};
 cmdList->SetDescriptorHeaps(1, heaps);
 if (pass == WarpPass::Pass0_DepthScatter) {
  if (impl_->scatterNeedsClear) {
   impl_->ClearScatterUav(cmdList);
   impl_->scatterNeedsClear = false;
  } else if (impl_->scatterState != D3D12_RESOURCE_STATE_UNORDERED_ACCESS) {
   D3D12_RESOURCE_BARRIER tb{};
   tb.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
   tb.Transition.pResource = impl_->scatterBuf.Get();
   tb.Transition.StateBefore = impl_->scatterState;
   tb.Transition.StateAfter = D3D12_RESOURCE_STATE_UNORDERED_ACCESS;
   tb.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
   cmdList->ResourceBarrier(1, &tb);
   impl_->scatterState = D3D12_RESOURCE_STATE_UNORDERED_ACCESS;
  }
 } else if (pass == WarpPass::Pass1_GatherInpaintComposite &&
            impl_->scatterState != D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE) {
  D3D12_RESOURCE_BARRIER tb{};
  tb.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
  tb.Transition.pResource = impl_->scatterBuf.Get();
  tb.Transition.StateBefore = impl_->scatterState;
  tb.Transition.StateAfter = D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE;
  tb.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
  cmdList->ResourceBarrier(1, &tb);
  impl_->scatterState = D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE;
 }
 cmdList->SetComputeRootSignature(impl_->rootSig.Get());
 cmdList->SetPipelineState(impl_->psos[static_cast<uint32_t>(pass)].Get());
 cmdList->SetComputeRootConstantBufferView(
 0, impl_->cbUpload->GetGPUVirtualAddress() + static_cast<UINT64>(slot) * Impl::kCbStride);
 D3D12_GPU_DESCRIPTOR_HANDLE srvBase = impl_->gpuHeapGpuStart;
 srvBase.ptr += static_cast<SIZE_T>(slot * Impl::kDescsPerSlot) * impl_->descInc;
 cmdList->SetComputeRootDescriptorTable(1, srvBase);
 D3D12_GPU_DESCRIPTOR_HANDLE uavBase = srvBase;
 uavBase.ptr += static_cast<SIZE_T>(8u) * impl_->descInc;
 cmdList->SetComputeRootDescriptorTable(2, uavBase);
 cmdList->Dispatch(dispX, dispY, 1u);
 if (emitOutputBarrier && pass != WarpPass::Pass0_DepthScatter && res.output != nullptr) {
 D3D12_RESOURCE_BARRIER outUavBarrier{};
 outUavBarrier.Type = D3D12_RESOURCE_BARRIER_TYPE_UAV;
 outUavBarrier.UAV.pResource = res.output;
 cmdList->ResourceBarrier(1, &outUavBarrier);
 }
 return true;
}
void D3D12WarpPulseBackend::ScatterBarrier() {
}
void D3D12WarpPulseBackend::Dispatch(WarpPass pass,
 warp_ref::Grid2D grid,
 const WarpPulseGpuConstants& constants,
 const WarpPulseResourceBindings& res) {
 if (!impl_->available) {
 return;
 }
 const UINT slot = impl_->ringCursor;
 impl_->ringCursor = (impl_->ringCursor + 1u) % Impl::kRingSlots;
 if (pass == WarpPass::Pass0_DepthScatter) {
  impl_->scatterGen++;
  if (impl_->scatterGen >= 32768u || impl_->scatterGen == 0u) {
   impl_->scatterGen = 1u;
   impl_->scatterNeedsClear = true;
  }
 }
 uint32_t dispX = std::max(1u, grid.x);
 uint32_t dispY = std::max(1u, grid.y);
 if (pass == WarpPass::Pass0_DepthScatter) {
  const uint32_t wg = warp_ref::workgroupSize();
  dispX = std::min(dispX, std::max(1u, (constants.outAndDepthDim[2] + wg - 1u) / wg));
  dispY = std::min(dispY, std::max(1u, (constants.outAndDepthDim[3] + wg - 1u) / wg));
 }
 WarpPulseGpuConstants patched = constants;
 const uint32_t hasMv = (patched.extentPad[2] & 9u);
 const uint32_t hasUi = (res.ui != nullptr) ? 2u : 0u;
 patched.extentPad[0] = dispX;
 patched.extentPad[1] = dispY;
 patched.extentPad[2] = hasMv | hasUi | 4u | (impl_->scatterGen << 16);
 std::memcpy(impl_->cbMapped + static_cast<size_t>(slot) * Impl::kCbStride,
 &patched, sizeof(patched));
 const UINT scatterElems = impl_->scatterElemsCount;
 impl_->allocator->Reset();
 impl_->cmdList->Reset(impl_->allocator.Get(), nullptr);
 auto bindSrv = [&](const auto* img, DXGI_FORMAT fmt, UINT bpp, UINT srvIdx, ID3D12Resource* dummyTex) {
  if (img == nullptr || img->width() == 0u || img->height() == 0u || img->raw().empty()) {
   impl_->CreateSrv2D(dummyTex, fmt, srvIdx, slot);
   return;
  }
  const uint32_t w = img->width();
  const uint32_t h = img->height();
  const UINT rowBytes = w * bpp;
  const UINT pitch = AlignUp(rowBytes, D3D12_TEXTURE_DATA_PITCH_ALIGNMENT);
  const UINT64 totalSize = static_cast<UINT64>(pitch) * h;
  Impl::PooledTex& pt = impl_->dispSrvs[srvIdx];
  if (!pt.tex || pt.w != w || pt.h != h) {
   pt.Reset();
   impl_->CreateTexture2D(w, h, fmt, D3D12_RESOURCE_FLAG_NONE, D3D12_RESOURCE_STATE_COPY_DEST, pt.tex);
   impl_->CreateBuffer(totalSize, D3D12_HEAP_TYPE_UPLOAD, D3D12_RESOURCE_STATE_GENERIC_READ, pt.stg);
   pt.stg->Map(0, nullptr, reinterpret_cast<void**>(&pt.stgMapped));
   pt.w = w; pt.h = h; pt.pitch = pitch; pt.state = D3D12_RESOURCE_STATE_COPY_DEST;
  }
 if (pt.stgMapped) {
  const auto* srcBytes = reinterpret_cast<const uint8_t*>(img->raw().data());
  ParallelForRows(h, static_cast<size_t>(w) * h, [&](uint32_t y0, uint32_t y1) {
   for (uint32_t y = y0; y < y1; ++y) {
    std::memcpy(pt.stgMapped + static_cast<size_t>(y) * pt.pitch,
                srcBytes + static_cast<size_t>(y) * rowBytes, rowBytes);
   }
  });
 }
  if (pt.state != D3D12_RESOURCE_STATE_COPY_DEST) {
   impl_->Transition(pt.tex.Get(), pt.state, D3D12_RESOURCE_STATE_COPY_DEST);
   pt.state = D3D12_RESOURCE_STATE_COPY_DEST;
  }
  D3D12_TEXTURE_COPY_LOCATION dst{};
  dst.pResource = pt.tex.Get();
  dst.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
  dst.SubresourceIndex = 0;
  D3D12_TEXTURE_COPY_LOCATION src{};
  src.pResource = pt.stg.Get();
  src.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
  src.PlacedFootprint.Offset = 0;
  src.PlacedFootprint.Footprint.Format = fmt;
  src.PlacedFootprint.Footprint.Width = w;
  src.PlacedFootprint.Footprint.Height = h;
  src.PlacedFootprint.Footprint.Depth = 1;
  src.PlacedFootprint.Footprint.RowPitch = pt.pitch;
  impl_->cmdList->CopyTextureRegion(&dst, 0, 0, 0, &src, nullptr);
  impl_->Transition(pt.tex.Get(), D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
  pt.state = D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE;
  impl_->CreateSrv2D(pt.tex.Get(), fmt, srvIdx, slot);
 };
 bindSrv(res.backbuffer, DXGI_FORMAT_R32G32B32A32_FLOAT, 16u, 0u, impl_->dummyRgba32f.Get());
 bindSrv(res.hudless, DXGI_FORMAT_R32G32B32A32_FLOAT, 16u, 1u, impl_->dummyRgba32f.Get());
 bindSrv(res.ui, DXGI_FORMAT_R32G32B32A32_FLOAT, 16u, 2u, impl_->dummyRgba32f.Get());
 bindSrv(res.motionVectors, DXGI_FORMAT_R32G32_FLOAT, 8u, 3u, impl_->dummyRg32f.Get());
 bindSrv(res.depth, DXGI_FORMAT_R32_FLOAT, 4u, 4u, impl_->dummyR32f.Get());
 bindSrv(res.noWarpMask, DXGI_FORMAT_R8_UINT, 1u, 5u, impl_->dummyR8ui.Get());
 if (res.matrixBuffer != nullptr) {
  if (!impl_->dispMatBuf) {
   impl_->CreateBuffer(sizeof(WarpPulseMatrixBufferGpu), D3D12_HEAP_TYPE_DEFAULT,
    D3D12_RESOURCE_STATE_COPY_DEST, impl_->dispMatBuf);
   impl_->CreateBuffer(sizeof(WarpPulseMatrixBufferGpu), D3D12_HEAP_TYPE_UPLOAD,
    D3D12_RESOURCE_STATE_GENERIC_READ, impl_->dispMatStg);
   impl_->dispMatStg->Map(0, nullptr, reinterpret_cast<void**>(&impl_->dispMatMapped));
   impl_->dispMatState = D3D12_RESOURCE_STATE_COPY_DEST;
  }
  if (impl_->dispMatMapped) {
   std::memcpy(impl_->dispMatMapped, res.matrixBuffer, sizeof(WarpPulseMatrixBufferGpu));
  }
  if (impl_->dispMatState != D3D12_RESOURCE_STATE_COPY_DEST) {
   impl_->Transition(impl_->dispMatBuf.Get(), impl_->dispMatState, D3D12_RESOURCE_STATE_COPY_DEST);
   impl_->dispMatState = D3D12_RESOURCE_STATE_COPY_DEST;
  }
  impl_->cmdList->CopyBufferRegion(impl_->dispMatBuf.Get(), 0, impl_->dispMatStg.Get(), 0, sizeof(WarpPulseMatrixBufferGpu));
  impl_->Transition(impl_->dispMatBuf.Get(), D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
  impl_->dispMatState = D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE;
  impl_->CreateStructuredSrv(impl_->dispMatBuf.Get(), 1u, sizeof(WarpPulseMatrixBufferGpu), 6u, slot);
 } else {
  impl_->CreateStructuredSrv(impl_->dummyMatrixBuf.Get(), 1u, sizeof(WarpPulseMatrixBufferGpu), 6u, slot);
 }
 const uint32_t fallbackW = (res.depth != nullptr) ? std::max(1u, res.depth->width()) : 1u;
 const uint32_t fallbackH = (res.depth != nullptr) ? std::max(1u, res.depth->height()) : 1u;
 const uint32_t rawSW = constants.outAndDepthDim[2];
 const uint32_t rawSH = constants.outAndDepthDim[3];
 const uint32_t targetScatterW = (rawSW >= 1u && rawSW <= 16384u) ? rawSW : fallbackW;
 const uint32_t targetScatterH = (rawSH >= 1u && rawSH <= 16384u) ? rawSH : fallbackH;
 if (!impl_->EnsureScatter(targetScatterW, targetScatterH)) {
  return;
 }
 impl_->CreateStructuredSrv(impl_->scatterBuf.Get(), impl_->scatterElemsCount, sizeof(uint64_t), 7u, slot);
 impl_->CreateStructuredUav(impl_->scatterBuf.Get(), impl_->scatterElemsCount, sizeof(uint64_t), 0u, slot);
 const uint32_t outW = (res.output != nullptr) ? std::max(1u, res.output->width()) : 1u;
 const uint32_t outH = (res.output != nullptr) ? std::max(1u, res.output->height()) : 1u;
 const UINT outPitch = AlignUp(outW * 16u, D3D12_TEXTURE_DATA_PITCH_ALIGNMENT);
 if (!impl_->dispOut.tex || impl_->dispOut.w != outW || impl_->dispOut.h != outH) {
  impl_->dispOut.Reset();
  impl_->CreateTexture2D(outW, outH, DXGI_FORMAT_R32G32B32A32_FLOAT,
   D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS, D3D12_RESOURCE_STATE_UNORDERED_ACCESS, impl_->dispOut.tex);
  impl_->CreateBuffer(static_cast<UINT64>(outPitch) * outH, D3D12_HEAP_TYPE_READBACK,
   D3D12_RESOURCE_STATE_COPY_DEST, impl_->dispOut.stg);
  D3D12_RANGE rr{0, static_cast<SIZE_T>(outPitch) * outH};
  impl_->dispOut.stg->Map(0, &rr, reinterpret_cast<void**>(&impl_->dispOut.stgMapped));
  impl_->dispOut.w = outW; impl_->dispOut.h = outH; impl_->dispOut.pitch = outPitch;
  impl_->dispOut.state = D3D12_RESOURCE_STATE_UNORDERED_ACCESS;
 }
 if (impl_->dispOut.state != D3D12_RESOURCE_STATE_UNORDERED_ACCESS) {
  impl_->Transition(impl_->dispOut.tex.Get(), impl_->dispOut.state, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
  impl_->dispOut.state = D3D12_RESOURCE_STATE_UNORDERED_ACCESS;
 }
 impl_->CreateUav2D(impl_->dispOut.tex.Get(), DXGI_FORMAT_R32G32B32A32_FLOAT, 1u, slot);
 ID3D12DescriptorHeap* heaps[1] = {impl_->gpuHeap.Get()};
 impl_->cmdList->SetDescriptorHeaps(1, heaps);
 if (pass == WarpPass::Pass0_DepthScatter) {
  if (impl_->scatterNeedsClear) {
   impl_->ClearScatterUav(impl_->cmdList.Get());
   impl_->scatterNeedsClear = false;
  } else if (impl_->scatterState != D3D12_RESOURCE_STATE_UNORDERED_ACCESS) {
   impl_->Transition(impl_->scatterBuf.Get(), impl_->scatterState, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
   impl_->scatterState = D3D12_RESOURCE_STATE_UNORDERED_ACCESS;
  }
 } else if (pass == WarpPass::Pass1_GatherInpaintComposite &&
            impl_->scatterState != D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE) {
  impl_->Transition(impl_->scatterBuf.Get(), impl_->scatterState, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
  impl_->scatterState = D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE;
 }
 impl_->cmdList->SetComputeRootSignature(impl_->rootSig.Get());
 impl_->cmdList->SetPipelineState(impl_->psos[static_cast<uint32_t>(pass)].Get());
 impl_->cmdList->SetComputeRootConstantBufferView(
  0, impl_->cbUpload->GetGPUVirtualAddress() + static_cast<UINT64>(slot) * Impl::kCbStride);
 D3D12_GPU_DESCRIPTOR_HANDLE srvBase = impl_->gpuHeapGpuStart;
 srvBase.ptr += static_cast<SIZE_T>(slot * Impl::kDescsPerSlot) * impl_->descInc;
 impl_->cmdList->SetComputeRootDescriptorTable(1, srvBase);
 D3D12_GPU_DESCRIPTOR_HANDLE uavBase = srvBase;
 uavBase.ptr += static_cast<SIZE_T>(8u) * impl_->descInc;
 impl_->cmdList->SetComputeRootDescriptorTable(2, uavBase);
 impl_->cmdList->Dispatch(dispX, dispY, 1u);
 const bool needReadback = (pass != WarpPass::Pass0_DepthScatter && res.output != nullptr);
 if (needReadback) {
  impl_->Transition(impl_->dispOut.tex.Get(), D3D12_RESOURCE_STATE_UNORDERED_ACCESS, D3D12_RESOURCE_STATE_COPY_SOURCE);
  impl_->dispOut.state = D3D12_RESOURCE_STATE_COPY_SOURCE;
  D3D12_TEXTURE_COPY_LOCATION src{};
  src.pResource = impl_->dispOut.tex.Get();
  src.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
  src.SubresourceIndex = 0;
  D3D12_TEXTURE_COPY_LOCATION dst{};
  dst.pResource = impl_->dispOut.stg.Get();
  dst.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
  dst.PlacedFootprint.Offset = 0;
  dst.PlacedFootprint.Footprint.Format = DXGI_FORMAT_R32G32B32A32_FLOAT;
  dst.PlacedFootprint.Footprint.Width = outW;
  dst.PlacedFootprint.Footprint.Height = outH;
  dst.PlacedFootprint.Footprint.Depth = 1;
  dst.PlacedFootprint.Footprint.RowPitch = outPitch;
  impl_->cmdList->CopyTextureRegion(&dst, 0, 0, 0, &src, nullptr);
 }
 if (FAILED(impl_->cmdList->Close())) {
  impl_->lastError = "ID3D12GraphicsCommandList::Close failed";
  return;
 }
 ID3D12CommandList* lists[1] = {impl_->cmdList.Get()};
 impl_->queue->ExecuteCommandLists(1, lists);
 if (!impl_->WaitForGpu()) {
  return;
 }
 if (needReadback && impl_->dispOut.stgMapped != nullptr) {
  const uint8_t* mapped = impl_->dispOut.stgMapped;
  const size_t rowBytes = static_cast<size_t>(outW) * sizeof(warp_ref::Float4);
  ParallelForRows(outH, static_cast<size_t>(outW) * outH, [&](uint32_t y0, uint32_t y1) {
   for (uint32_t y = y0; y < y1; ++y) {
    std::memcpy(&res.output->at(0, y), mapped + static_cast<size_t>(y) * outPitch, rowBytes);
   }
  });
 }
}
}
