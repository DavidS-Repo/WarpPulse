#include "warppulse_backend_d3d12.h"
#include "warppulse_runtime_adapter.h"
#include "warppulse_arch.h"
#include <algorithm>
#include <chrono>
#include <memory>
#include <cstring>
#include <cstdio>
#include <thread>
#include <vector>
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <d3d12.h>
#include <wrl/client.h>
using Microsoft::WRL::ComPtr;
#if defined(_WIN32)
#define WP_AMD_API __declspec(dllexport)
#else
#define WP_AMD_API
#endif
namespace warppulse::wp { uint32_t gInstanceCounter = 0x4000u; }
namespace {
std::unique_ptr<warppulse::wrapper::D3D12WarpPulseBackend> g_backend;
bool EnvPass3() { static const bool v = std::getenv("WP_PASS3") != nullptr; return v; }
bool EnvPass0Only() { static const bool v = std::getenv("WP_PASS0ONLY") != nullptr; return v; }
bool EnvPhase() { static const bool v = std::getenv("WP_PHASE") != nullptr; return v; }
UINT64 CachedFreq() { static UINT64 f = 0; if (!f && g_backend) g_backend->commandQueue()->GetTimestampFrequency(&f); return f; }
double g_last_ms = 0.0;
}
extern "C" {
WP_AMD_API int32_t WarpPulseAmd_Init(const char* shaderDir) {
    g_backend = std::make_unique<warppulse::wrapper::D3D12WarpPulseBackend>(shaderDir ? shaderDir : ".");
    return g_backend && g_backend->isAvailable() ? 1 : 0;
}
WP_AMD_API const char* WarpPulseAmd_GetArchName() {
    return g_backend ? g_backend->archName() : "Unknown";
}
WP_AMD_API uint32_t WarpPulseAmd_GetWaveSize() {
    return g_backend ? warppulse::wrapper::waveSizeFor(g_backend->arch()) : 0u;
}

WP_AMD_API double WarpPulseAmd_Warp(uint32_t w, uint32_t h,
    const float* depth, const warppulse::warp_ref::Float4* hudless,
    const warppulse::warp_ref::Float4* ui, const uint8_t* mask,
    const float* matA, const float* matB, int32_t depthInverted,
    warppulse::warp_ref::Float4* out) {
    if (!g_backend || !g_backend->isAvailable()) return -1.0;
    using namespace warppulse;
    using namespace warppulse::warp_ref;
    Image2D<float> dImg(w, h);
    Image2D<Float4> hudImg(w, h), uiImg(w, h), outImg(w, h);
    Image2D<uint8_t> maskImg(w, h);
    Image2D<ScatterEntry> scatter(w, h);
    if (w > 0u && h > 0u) {
        const size_t n = static_cast<size_t>(w) * h;
        if (depth) std::memcpy(&dImg.at(0, 0), depth, n * sizeof(float));
        if (hudless) std::memcpy(&hudImg.at(0, 0), hudless, n * sizeof(Float4));
        if (ui) std::memcpy(&uiImg.at(0, 0), ui, n * sizeof(Float4));
        if (mask) std::memcpy(&maskImg.at(0, 0), mask, n * sizeof(uint8_t));
    }
    wp::WarpPulseKernelParamsBlock blk{};
    blk.outDimA = w; blk.outDimB = h;
    blk.depthDimDup[0] = w; blk.depthDimDup[1] = h;
    blk.outputSubrect[2] = static_cast<int32_t>(w); blk.outputSubrect[3] = static_cast<int32_t>(h);
    blk.backbufferSubrect[2] = static_cast<int32_t>(w); blk.backbufferSubrect[3] = static_cast<int32_t>(h);
    blk.hudlessSubrect[2] = static_cast<int32_t>(w); blk.hudlessSubrect[3] = static_cast<int32_t>(h);
    blk.uiSubrect[2] = static_cast<int32_t>(w); blk.uiSubrect[3] = static_cast<int32_t>(h);
    blk.depthSubrect[2] = static_cast<int32_t>(w); blk.depthSubrect[3] = static_cast<int32_t>(h);
    blk.noWarpSubrect[2] = static_cast<int32_t>(w); blk.noWarpSubrect[3] = static_cast<int32_t>(h);
    blk.seed = 257u; blk.radiusR = 3.0f; blk.flag3D0 = depthInverted != 0;
    std::memcpy(blk.camRelMatrixA, matA, sizeof(float) * 16);
    std::memcpy(blk.camRelMatrixB, matB, sizeof(float) * 16);
    wrapper::WarpPulseResourceBindings res{nullptr, &hudImg, &uiImg, &dImg, &maskImg, &scatter, &outImg};
    wrapper::WarpPulseRuntimeAdapter adapter(*g_backend);
    const auto t0 = std::chrono::steady_clock::now();
    adapter.EvaluateScatterGather(blk, res);
    g_last_ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    if (w > 0u && h > 0u && out) std::memcpy(out, &outImg.at(0, 0), static_cast<size_t>(w) * h * sizeof(Float4));
    return g_last_ms;
}
WP_AMD_API double WarpPulseAmd_LastMs() { return g_last_ms; }

namespace {
struct GpuState {
    ComPtr<ID3D12CommandAllocator> alloc;
    ComPtr<ID3D12GraphicsCommandList> cmd;
    ComPtr<ID3D12QueryHeap> qHeap;
    ComPtr<ID3D12Resource> qReadback;
    ComPtr<ID3D12Resource> hudless, ui, depth, mask, output;
    std::vector<ComPtr<ID3D12Resource>> staging;
    bool ready = false;
    bool dead = false;
    uint32_t w = 0, h = 0;
};
GpuState g_gpu;
bool GpuInit(uint32_t w, uint32_t h) {
    if (g_gpu.dead) return false;
    if (g_gpu.ready && g_gpu.w == w && g_gpu.h == h) return true;
    ID3D12Device* dev = g_backend->device();
    if (!dev) { std::fprintf(stderr, "GpuInit: device() null (available=%d lastError=%s)\n", (int)g_backend->isAvailable(), g_backend->lastError().c_str()); g_gpu.dead = true; return false; }
    auto alignUp = [](UINT v, UINT a) { return (v + a - 1u) & ~(a - 1u); };
    auto createTex = [&](DXGI_FORMAT fmt, D3D12_RESOURCE_FLAGS flags, D3D12_RESOURCE_STATES state, ComPtr<ID3D12Resource>& out) {
        D3D12_HEAP_PROPERTIES hp{}; hp.Type = D3D12_HEAP_TYPE_DEFAULT;
        D3D12_RESOURCE_DESC d{}; d.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
        d.Width = w; d.Height = h; d.DepthOrArraySize = 1; d.MipLevels = 1;
        d.Format = fmt; d.SampleDesc.Count = 1; d.Flags = flags;
        return SUCCEEDED(dev->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &d, state, nullptr, IID_PPV_ARGS(&out)));
    };
    auto createBuf = [&](UINT64 size, D3D12_HEAP_TYPE ht, D3D12_RESOURCE_STATES state, ComPtr<ID3D12Resource>& out) {
        D3D12_HEAP_PROPERTIES hp{}; hp.Type = ht;
        D3D12_RESOURCE_DESC d{}; d.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
        d.Width = size; d.Height = 1; d.DepthOrArraySize = 1; d.MipLevels = 1;
        d.SampleDesc.Count = 1; d.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
        return SUCCEEDED(dev->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &d, state, nullptr, IID_PPV_ARGS(&out)));
    };
    if (!SUCCEEDED(dev->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&g_gpu.alloc))) ||
        !SUCCEEDED(dev->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, g_gpu.alloc.Get(), nullptr, IID_PPV_ARGS(&g_gpu.cmd)))) { std::fprintf(stderr, "GpuInit: create alloc/cmd failed\n"); g_gpu.dead = true; return false; }

    if (!SUCCEEDED(g_gpu.cmd->Close())) { std::fprintf(stderr, "GpuInit: initial Close failed\n"); g_gpu.dead = true; return false; }
    if (!SUCCEEDED(g_gpu.alloc->Reset())) { std::fprintf(stderr, "GpuInit: alloc Reset failed\n"); g_gpu.dead = true; return false; } if (!SUCCEEDED(g_gpu.cmd->Reset(g_gpu.alloc.Get(), nullptr))) { std::fprintf(stderr, "GpuInit: cmd Reset failed\n"); g_gpu.dead = true; return false; }
    auto upload = [&](DXGI_FORMAT fmt, UINT bpp, const void* src, ComPtr<ID3D12Resource>& tex) -> bool {
        if (!createTex(fmt, D3D12_RESOURCE_FLAG_NONE, D3D12_RESOURCE_STATE_COPY_DEST, tex)) return false;
        const UINT pitch = alignUp(w * bpp, D3D12_TEXTURE_DATA_PITCH_ALIGNMENT);
        ComPtr<ID3D12Resource> stg;
        if (!createBuf(static_cast<UINT64>(pitch) * h, D3D12_HEAP_TYPE_UPLOAD, D3D12_RESOURCE_STATE_GENERIC_READ, stg)) return false;
        uint8_t* m = nullptr;
        if (!SUCCEEDED(stg->Map(0, nullptr, reinterpret_cast<void**>(&m)))) return false;
        const auto* sb = static_cast<const uint8_t*>(src);
        for (uint32_t y = 0; y < h; ++y) std::memcpy(m + static_cast<size_t>(y) * pitch, sb + static_cast<size_t>(y) * w * bpp, w * bpp);
        stg->Unmap(0, nullptr);
        D3D12_TEXTURE_COPY_LOCATION dst{}; dst.pResource = tex.Get(); dst.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
        D3D12_TEXTURE_COPY_LOCATION srcLoc{}; srcLoc.pResource = stg.Get(); srcLoc.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
        srcLoc.PlacedFootprint.Footprint = {fmt, w, h, 1, pitch};
        g_gpu.cmd->CopyTextureRegion(&dst, 0, 0, 0, &srcLoc, nullptr);
        D3D12_RESOURCE_BARRIER b{}; b.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
        b.Transition = {tex.Get(), D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES, D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE};
        g_gpu.cmd->ResourceBarrier(1, &b);
        g_gpu.staging.push_back(std::move(stg));
        return true;
    };
    std::vector<warppulse::warp_ref::Float4> hud(static_cast<size_t>(w) * h, {0.5f, 0.3f, 0.75f, 1.0f});
    std::vector<warppulse::warp_ref::Float4> ui(static_cast<size_t>(w) * h, {0.0f, 0.0f, 0.0f, 0.0f});
    std::vector<float> dep(static_cast<size_t>(w) * h, 0.5f);
    std::vector<uint8_t> msk(static_cast<size_t>(w) * h, 0u);
    bool up = upload(DXGI_FORMAT_R32G32B32A32_FLOAT, 16u, hud.data(), g_gpu.hudless)
        && upload(DXGI_FORMAT_R32G32B32A32_FLOAT, 16u, ui.data(), g_gpu.ui)
        && upload(DXGI_FORMAT_R32_FLOAT, 4u, dep.data(), g_gpu.depth)
        && upload(DXGI_FORMAT_R8_UINT, 1u, msk.data(), g_gpu.mask);
    if (!up || !createTex(DXGI_FORMAT_R32G32B32A32_FLOAT, D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS, D3D12_RESOURCE_STATE_UNORDERED_ACCESS, g_gpu.output)) { std::fprintf(stderr, "GpuInit: upload/output failed\n"); g_gpu.dead = true; return false; }
    D3D12_QUERY_HEAP_DESC qhd{}; qhd.Type = D3D12_QUERY_HEAP_TYPE_TIMESTAMP; qhd.Count = 2;
    if (!SUCCEEDED(dev->CreateQueryHeap(&qhd, IID_PPV_ARGS(&g_gpu.qHeap)))) { std::fprintf(stderr, "GpuInit: CreateQueryHeap failed\n"); g_gpu.dead = true; return false; } if (!createBuf(sizeof(uint64_t) * 2, D3D12_HEAP_TYPE_READBACK, D3D12_RESOURCE_STATE_COPY_DEST, g_gpu.qReadback)) { std::fprintf(stderr, "GpuInit: qReadback failed\n"); g_gpu.dead = true; return false; }
    if (!SUCCEEDED(g_gpu.cmd->Close())) { std::fprintf(stderr, "GpuInit: Close failed\n"); g_gpu.dead = true; return false; }
    ID3D12CommandList* lists[1] = {g_gpu.cmd.Get()};
    g_backend->commandQueue()->ExecuteCommandLists(1, lists);
    if (!g_backend->WaitForGpu()) { std::fprintf(stderr, "GpuInit: WaitForGpu failed (%s)\n", g_backend->lastError().c_str()); g_gpu.dead = true; return false; }
    g_gpu.staging.clear();
    if (!g_backend->EnsureScatterBuffer(w, h)) { std::fprintf(stderr, "GpuInit: EnsureScatterBuffer failed\n"); g_gpu.dead = true; return false; }
    g_gpu.ready = true; g_gpu.w = w; g_gpu.h = h;
    return true;
}
}
WP_AMD_API double WarpPulseAmd_WarpGpu(uint32_t w, uint32_t h, const float* matA, const float* matB, int32_t depthInverted) {
    if (!g_backend || !g_backend->isAvailable()) { std::fprintf(stderr, "WarpGpu: no backend\n"); return -1.0; }
    if (!GpuInit(w, h)) { std::fprintf(stderr, "WarpGpu: GpuInit failed\n"); return -1.0; }
    using namespace warppulse;
    wrapper::WarpPulseGpuConstants c{};
    c.outAndDepthDim[0] = w; c.outAndDepthDim[1] = h; c.outAndDepthDim[2] = w; c.outAndDepthDim[3] = h;
    c.outputSubrect[2] = static_cast<int32_t>(w); c.outputSubrect[3] = static_cast<int32_t>(h);
    c.hudlessSubrect[2] = static_cast<int32_t>(w); c.hudlessSubrect[3] = static_cast<int32_t>(h);
    c.uiSubrect[2] = static_cast<int32_t>(w); c.uiSubrect[3] = static_cast<int32_t>(h);
    c.depthSubrect[2] = static_cast<int32_t>(w); c.depthSubrect[3] = static_cast<int32_t>(h);
    c.noWarpSubrect[2] = static_cast<int32_t>(w); c.noWarpSubrect[3] = static_cast<int32_t>(h);
    c.seedRadiusFrame[0] = 257u; std::memcpy(&c.seedRadiusFrame[1], &c.seedRadiusFrame[1], 0);
    float r = 3.0f; std::memcpy(&c.seedRadiusFrame[1], &r, sizeof(float));
    c.boolFlags[0] = depthInverted != 0 ? 1u : 0u;
    c.boolFlags[2] = 0u;
    std::memcpy(c.camRelMatrixA, matA, sizeof(float) * 16);
    std::memcpy(c.camRelMatrixB, matB, sizeof(float) * 16);
    wrapper::D3D12NativeResourceBindings nr{};
    nr.hudless = g_gpu.hudless.Get(); nr.ui = g_gpu.ui.Get();
    nr.depth = g_gpu.depth.Get(); nr.noWarpMask = g_gpu.mask.Get();
    nr.output = g_gpu.output.Get(); nr.scatterW = w; nr.scatterH = h;
    if (!SUCCEEDED(g_gpu.alloc->Reset())) { std::fprintf(stderr, "WarpGpu: alloc Reset failed\n"); g_gpu.dead = true; return -1.0; }
    if (!SUCCEEDED(g_gpu.cmd->Reset(g_gpu.alloc.Get(), nullptr))) { std::fprintf(stderr, "WarpGpu: cmd Reset failed\n"); g_gpu.dead = true; return -1.0; }
    auto t_rec = std::chrono::steady_clock::now(); g_gpu.cmd->EndQuery(g_gpu.qHeap.Get(), D3D12_QUERY_TYPE_TIMESTAMP, 0);
    bool ok;
    if (EnvPass3()) {
        ok = g_backend->RecordDispatch(g_gpu.cmd.Get(), wrapper::WarpPass::Pass3_FastSingleGather, warp_ref::ComputeOutputGrid(w, h), c, nr);
    } else if (EnvPass0Only()) {
        ok = g_backend->RecordDispatch(g_gpu.cmd.Get(), wrapper::WarpPass::Pass0_DepthScatter, warp_ref::ComputeScatterGrid(w, h), c, nr);
    } else {
        ok = g_backend->RecordDispatch(g_gpu.cmd.Get(), wrapper::WarpPass::Pass0_DepthScatter, warp_ref::ComputeScatterGrid(w, h), c, nr);
        if (ok) {
            g_backend->RecordScatterBarrier(g_gpu.cmd.Get());
            ok = g_backend->RecordDispatch(g_gpu.cmd.Get(), wrapper::WarpPass::Pass1_GatherInpaintComposite, warp_ref::ComputeOutputGrid(w, h), c, nr);
        }
    }
    g_gpu.cmd->EndQuery(g_gpu.qHeap.Get(), D3D12_QUERY_TYPE_TIMESTAMP, 1);
    g_gpu.cmd->ResolveQueryData(g_gpu.qHeap.Get(), D3D12_QUERY_TYPE_TIMESTAMP, 0, 2, g_gpu.qReadback.Get(), 0);
    if (EnvPhase()) std::fprintf(stderr, "record: %.3f ms\n", std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t_rec).count()); if (!SUCCEEDED(g_gpu.cmd->Close())) { std::fprintf(stderr, "WarpGpu: Close failed\n"); g_gpu.dead = true; return -1.0; }
    ID3D12CommandList* lists[1] = {g_gpu.cmd.Get()};
    g_backend->commandQueue()->ExecuteCommandLists(1, lists);
    auto t_wait = std::chrono::steady_clock::now(); if (!g_backend->WaitForGpu()) { std::fprintf(stderr, "WarpGpu: WaitForGpu failed\n"); g_gpu.dead = true; return -1.0; } if (EnvPhase()) std::fprintf(stderr, "wait: %.3f ms\n", std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t_wait).count());
    if (!ok) { std::fprintf(stderr, "WarpGpu: RecordDispatch failed\n"); g_gpu.dead = true; return -1.0; }
    UINT64 vals[2] = {};
    D3D12_RANGE rr{0, sizeof(vals)};
    void* mapped = nullptr;
    HRESULT mapHr = g_gpu.qReadback->Map(0, &rr, &mapped);
    if (SUCCEEDED(mapHr) && mapped) {
        std::memcpy(vals, mapped, sizeof(vals));
        D3D12_RANGE wr{0, 0};
        g_gpu.qReadback->Unmap(0, &wr);
        UINT64 freq = CachedFreq();
        if (freq != 0 && vals[1] >= vals[0])
            return static_cast<double>(vals[1] - vals[0]) * 1000.0 / static_cast<double>(freq);
    } else {
        std::fprintf(stderr, "WarpGpu: qReadback Map failed 0x%08lX\n", (unsigned long)mapHr);
    }
    g_gpu.dead = true;
    return -1.0;
}

namespace {
struct AsyncSlot {
    ComPtr<ID3D12CommandAllocator> alloc;
    ComPtr<ID3D12GraphicsCommandList> cmd;
    ComPtr<ID3D12QueryHeap> qHeap;
    ComPtr<ID3D12Resource> qReadback;
    ComPtr<ID3D12Fence> fence;
    HANDLE fenceEvent = nullptr;
    UINT64 value = 0;
    bool submitted = false;
    ~AsyncSlot() { if (fenceEvent) CloseHandle(fenceEvent); }
};
AsyncSlot g_async[4];
bool g_asyncReady = false;
int g_asyncCursor = 0;
bool AsyncInit(uint32_t w, uint32_t h) {
    if (g_asyncReady) return GpuInit(w, h);
    if (!GpuInit(w, h)) { std::fprintf(stderr, "AsyncInit: GpuInit failed\n"); return false; }
    ID3D12Device* dev = g_backend->device();
    for (auto& s : g_async) {
        if (!SUCCEEDED(dev->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&s.alloc)))) { std::fprintf(stderr, "AsyncInit: slot alloc failed\n"); g_gpu.dead = true; return false; }
        if (!SUCCEEDED(dev->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, s.alloc.Get(), nullptr, IID_PPV_ARGS(&s.cmd)))) { std::fprintf(stderr, "AsyncInit: slot cmd failed\n"); g_gpu.dead = true; return false; }
        if (!SUCCEEDED(s.cmd->Close())) { std::fprintf(stderr, "AsyncInit: slot Close failed\n"); g_gpu.dead = true; return false; }
        D3D12_QUERY_HEAP_DESC qhd{}; qhd.Type = D3D12_QUERY_HEAP_TYPE_TIMESTAMP; qhd.Count = 2;
        if (!SUCCEEDED(dev->CreateQueryHeap(&qhd, IID_PPV_ARGS(&s.qHeap)))) { std::fprintf(stderr, "AsyncInit: slot qHeap failed\n"); g_gpu.dead = true; return false; }
        D3D12_HEAP_PROPERTIES hp{}; hp.Type = D3D12_HEAP_TYPE_READBACK;
        D3D12_RESOURCE_DESC d{}; d.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
        d.Width = sizeof(uint64_t) * 2; d.Height = 1; d.DepthOrArraySize = 1; d.MipLevels = 1;
        d.SampleDesc.Count = 1; d.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
        if (!SUCCEEDED(dev->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &d, D3D12_RESOURCE_STATE_COPY_DEST, nullptr, IID_PPV_ARGS(&s.qReadback)))) { std::fprintf(stderr, "AsyncInit: slot qReadback failed\n"); g_gpu.dead = true; return false; }
        if (!SUCCEEDED(dev->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&s.fence)))) { std::fprintf(stderr, "AsyncInit: slot fence failed\n"); g_gpu.dead = true; return false; }
        s.fenceEvent = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        if (!s.fenceEvent) { std::fprintf(stderr, "AsyncInit: fenceEvent null\n"); g_gpu.dead = true; return false; }
    }
    g_asyncReady = true;
    return true;
}
double Harvest(AsyncSlot& s) {
    if (!s.submitted || !s.fence) return -1.0;
    if (s.fence->GetCompletedValue() < s.value) return -1.0;
    UINT64 vals[2] = {};
    D3D12_RANGE rr{0, sizeof(vals)};
    void* mapped = nullptr;
    if (!SUCCEEDED(s.qReadback->Map(0, &rr, &mapped)) || !mapped) { s.submitted = false; g_gpu.dead = true; return -1.0; }
    std::memcpy(vals, mapped, sizeof(vals));
    D3D12_RANGE wr{0, 0}; s.qReadback->Unmap(0, &wr);
    s.submitted = false;
    UINT64 freq = CachedFreq();
    if (freq == 0 || vals[1] < vals[0]) { g_gpu.dead = true; return -1.0; }
    return static_cast<double>(vals[1] - vals[0]) * 1000.0 / static_cast<double>(freq);
}
}
WP_AMD_API double WarpPulseAmd_WarpGpuAsync(uint32_t w, uint32_t h, const float* matA, const float* matB, int32_t depthInverted) {
    if (!g_backend || !g_backend->isAvailable() || g_gpu.dead) return -1.0;
    if (!AsyncInit(w, h)) return -1.0;
    AsyncSlot& s = g_async[g_asyncCursor];
    auto t_harv = std::chrono::steady_clock::now();
    double harvest = Harvest(s);
    if (EnvPhase()) std::fprintf(stderr, "async harvest: %.3f ms\n", std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t_harv).count());
    g_asyncCursor = (g_asyncCursor + 1) % 4;
    if (s.submitted) return harvest;
    using namespace warppulse;
    wrapper::WarpPulseGpuConstants c{};
    c.outAndDepthDim[0] = w; c.outAndDepthDim[1] = h; c.outAndDepthDim[2] = w; c.outAndDepthDim[3] = h;
    c.outputSubrect[2] = static_cast<int32_t>(w); c.outputSubrect[3] = static_cast<int32_t>(h);
    c.hudlessSubrect[2] = static_cast<int32_t>(w); c.hudlessSubrect[3] = static_cast<int32_t>(h);
    c.uiSubrect[2] = static_cast<int32_t>(w); c.uiSubrect[3] = static_cast<int32_t>(h);
    c.depthSubrect[2] = static_cast<int32_t>(w); c.depthSubrect[3] = static_cast<int32_t>(h);
    c.noWarpSubrect[2] = static_cast<int32_t>(w); c.noWarpSubrect[3] = static_cast<int32_t>(h);
    c.seedRadiusFrame[0] = 257u;
    float r = 3.0f; std::memcpy(&c.seedRadiusFrame[1], &r, sizeof(float));
    c.boolFlags[0] = depthInverted != 0 ? 1u : 0u;
    c.boolFlags[2] = 0u;
    std::memcpy(c.camRelMatrixA, matA, sizeof(float) * 16);
    std::memcpy(c.camRelMatrixB, matB, sizeof(float) * 16);
    wrapper::D3D12NativeResourceBindings nr{};
    nr.hudless = g_gpu.hudless.Get(); nr.ui = g_gpu.ui.Get();
    nr.depth = g_gpu.depth.Get(); nr.noWarpMask = g_gpu.mask.Get();
    nr.output = g_gpu.output.Get(); nr.scatterW = w; nr.scatterH = h;
    if (!SUCCEEDED(s.alloc->Reset())) { std::fprintf(stderr, "Async: alloc Reset failed\n"); g_gpu.dead = true; return harvest; } if (!SUCCEEDED(s.cmd->Reset(s.alloc.Get(), nullptr))) { std::fprintf(stderr, "Async: cmd Reset failed\n"); g_gpu.dead = true; return harvest; }
    auto t_rec = std::chrono::steady_clock::now();
    s.cmd->EndQuery(s.qHeap.Get(), D3D12_QUERY_TYPE_TIMESTAMP, 0);
    bool ok;
    if (EnvPass3()) {
        ok = g_backend->RecordDispatch(s.cmd.Get(), wrapper::WarpPass::Pass3_FastSingleGather, warp_ref::ComputeOutputGrid(w, h), c, nr);
    } else {
        ok = g_backend->RecordDispatch(s.cmd.Get(), wrapper::WarpPass::Pass0_DepthScatter, warp_ref::ComputeScatterGrid(w, h), c, nr);
        if (ok) {
            g_backend->RecordScatterBarrier(s.cmd.Get());
            ok = g_backend->RecordDispatch(s.cmd.Get(), wrapper::WarpPass::Pass1_GatherInpaintComposite, warp_ref::ComputeOutputGrid(w, h), c, nr);
        }
    }
    s.cmd->EndQuery(s.qHeap.Get(), D3D12_QUERY_TYPE_TIMESTAMP, 1);
    s.cmd->ResolveQueryData(s.qHeap.Get(), D3D12_QUERY_TYPE_TIMESTAMP, 0, 2, s.qReadback.Get(), 0);
    if (!ok) { std::fprintf(stderr, "Async: RecordDispatch failed\n"); g_gpu.dead = true; return harvest; } if (!SUCCEEDED(s.cmd->Close())) { std::fprintf(stderr, "Async: Close failed\n"); g_gpu.dead = true; return harvest; }
    if (EnvPhase()) std::fprintf(stderr, "async record: %.3f ms\n", std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t_rec).count());
    auto t_sub = std::chrono::steady_clock::now();
    ID3D12CommandList* lists[1] = {s.cmd.Get()};
    g_backend->commandQueue()->ExecuteCommandLists(1, lists);
    s.value++;
    if (FAILED(g_backend->commandQueue()->Signal(s.fence.Get(), s.value))) { std::fprintf(stderr, "Async: Signal failed\n"); g_gpu.dead = true; return harvest; }
    s.submitted = true;
    if (EnvPhase()) std::fprintf(stderr, "async submit: %.3f ms\n", std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t_sub).count());
    return harvest;
}

namespace {
struct FrameState {
    ComPtr<ID3D12CommandAllocator> alloc;
    ComPtr<ID3D12GraphicsCommandList> cmd;
    ComPtr<ID3D12QueryHeap> qHeap;
    ComPtr<ID3D12Resource> qReadback;
    ComPtr<ID3D12Resource> hudless, depth, output;
    ComPtr<ID3D12Resource> hudStg, depthStg, outRb;
    uint8_t* hudMapped = nullptr;
    uint8_t* depthMapped = nullptr;
    uint8_t* outRbMapped = nullptr;
    UINT hudPitch = 0, depthPitch = 0, outRbPitch = 0;
    D3D12_RESOURCE_STATES hudState = D3D12_RESOURCE_STATE_COMMON;
    D3D12_RESOURCE_STATES depthState = D3D12_RESOURCE_STATE_COMMON;
    D3D12_RESOURCE_STATES outState = D3D12_RESOURCE_STATE_COMMON;
    bool ready = false;
    bool dead = false;
    uint32_t w = 0, h = 0;
    void Reset() {
        if (hudStg && hudMapped) { hudStg->Unmap(0, nullptr); hudMapped = nullptr; }
        if (depthStg && depthMapped) { depthStg->Unmap(0, nullptr); depthMapped = nullptr; }
        if (outRb && outRbMapped) { outRb->Unmap(0, nullptr); outRbMapped = nullptr; }
        hudStg.Reset(); depthStg.Reset(); outRb.Reset();
        hudless.Reset(); depth.Reset(); output.Reset();
        qReadback.Reset(); qHeap.Reset(); cmd.Reset(); alloc.Reset();
        hudPitch = 0; depthPitch = 0; outRbPitch = 0;
        hudState = depthState = outState = D3D12_RESOURCE_STATE_COMMON;
        ready = false; dead = false; w = 0; h = 0;
    }
};
FrameState g_frame;
void FrameTransition(ID3D12Resource* res, D3D12_RESOURCE_STATES& cur, D3D12_RESOURCE_STATES next) {
    if (cur == next) return;
    D3D12_RESOURCE_BARRIER b{};
    b.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    b.Transition = {res, D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES, cur, next};
    g_frame.cmd->ResourceBarrier(1, &b);
    cur = next;
}
bool FrameInit(uint32_t w, uint32_t h) {
    if (g_frame.dead) return false;
    if (g_frame.ready && g_frame.w == w && g_frame.h == h) return true;
    if (g_frame.ready) {
        g_backend->WaitForGpu();
        g_frame.Reset();
    }
    ID3D12Device* dev = g_backend->device();
    if (!dev) { g_frame.dead = true; return false; }
    auto alignUp = [](UINT v, UINT a) { return (v + a - 1u) & ~(a - 1u); };
    auto createTex = [&](DXGI_FORMAT fmt, D3D12_RESOURCE_FLAGS flags, D3D12_RESOURCE_STATES state, ComPtr<ID3D12Resource>& out) {
        D3D12_HEAP_PROPERTIES hp{}; hp.Type = D3D12_HEAP_TYPE_DEFAULT;
        D3D12_RESOURCE_DESC d{}; d.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
        d.Width = w; d.Height = h; d.DepthOrArraySize = 1; d.MipLevels = 1;
        d.Format = fmt; d.SampleDesc.Count = 1; d.Flags = flags;
        return SUCCEEDED(dev->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &d, state, nullptr, IID_PPV_ARGS(&out)));
    };
    auto createBuf = [&](UINT64 size, D3D12_HEAP_TYPE ht, D3D12_RESOURCE_STATES state, ComPtr<ID3D12Resource>& out) {
        D3D12_HEAP_PROPERTIES hp{}; hp.Type = ht;
        D3D12_RESOURCE_DESC d{}; d.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
        d.Width = size; d.Height = 1; d.DepthOrArraySize = 1; d.MipLevels = 1;
        d.SampleDesc.Count = 1; d.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
        return SUCCEEDED(dev->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &d, state, nullptr, IID_PPV_ARGS(&out)));
    };
    if (!SUCCEEDED(dev->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&g_frame.alloc))) ||
        !SUCCEEDED(dev->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, g_frame.alloc.Get(), nullptr, IID_PPV_ARGS(&g_frame.cmd)))) {
        g_frame.dead = true; return false;
    }
    g_frame.cmd->Close();
    if (!createTex(DXGI_FORMAT_R32G32B32A32_FLOAT, D3D12_RESOURCE_FLAG_NONE, D3D12_RESOURCE_STATE_COPY_DEST, g_frame.hudless) ||
        !createTex(DXGI_FORMAT_R32_FLOAT, D3D12_RESOURCE_FLAG_NONE, D3D12_RESOURCE_STATE_COPY_DEST, g_frame.depth) ||
        !createTex(DXGI_FORMAT_R32G32B32A32_FLOAT, D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS, D3D12_RESOURCE_STATE_UNORDERED_ACCESS, g_frame.output)) {
        g_frame.dead = true; return false;
    }
    g_frame.hudState = D3D12_RESOURCE_STATE_COPY_DEST;
    g_frame.depthState = D3D12_RESOURCE_STATE_COPY_DEST;
    g_frame.outState = D3D12_RESOURCE_STATE_UNORDERED_ACCESS;
    g_frame.hudPitch = alignUp(w * 16u, D3D12_TEXTURE_DATA_PITCH_ALIGNMENT);
    g_frame.depthPitch = alignUp(w * 4u, D3D12_TEXTURE_DATA_PITCH_ALIGNMENT);
    g_frame.outRbPitch = alignUp(w * 16u, D3D12_TEXTURE_DATA_PITCH_ALIGNMENT);
    if (!createBuf(static_cast<UINT64>(g_frame.hudPitch) * h, D3D12_HEAP_TYPE_UPLOAD, D3D12_RESOURCE_STATE_GENERIC_READ, g_frame.hudStg) ||
        !createBuf(static_cast<UINT64>(g_frame.depthPitch) * h, D3D12_HEAP_TYPE_UPLOAD, D3D12_RESOURCE_STATE_GENERIC_READ, g_frame.depthStg) ||
        !createBuf(static_cast<UINT64>(g_frame.outRbPitch) * h, D3D12_HEAP_TYPE_READBACK, D3D12_RESOURCE_STATE_COPY_DEST, g_frame.outRb)) {
        g_frame.dead = true; return false;
    }
    D3D12_RANGE emptyW{0, 0};
    D3D12_RANGE fullR{0, static_cast<SIZE_T>(g_frame.outRbPitch) * h};
    if (FAILED(g_frame.hudStg->Map(0, &emptyW, reinterpret_cast<void**>(&g_frame.hudMapped))) ||
        FAILED(g_frame.depthStg->Map(0, &emptyW, reinterpret_cast<void**>(&g_frame.depthMapped))) ||
        FAILED(g_frame.outRb->Map(0, &fullR, reinterpret_cast<void**>(&g_frame.outRbMapped)))) {
        g_frame.dead = true; return false;
    }
    D3D12_QUERY_HEAP_DESC qhd{}; qhd.Type = D3D12_QUERY_HEAP_TYPE_TIMESTAMP; qhd.Count = 2;
    if (!SUCCEEDED(dev->CreateQueryHeap(&qhd, IID_PPV_ARGS(&g_frame.qHeap))) ||
        !createBuf(sizeof(uint64_t) * 2, D3D12_HEAP_TYPE_READBACK, D3D12_RESOURCE_STATE_COPY_DEST, g_frame.qReadback)) {
        g_frame.dead = true; return false;
    }
    g_frame.ready = true; g_frame.w = w; g_frame.h = h;
    return true;
}
}
WP_AMD_API double WarpPulseAmd_WarpFrame(uint32_t w, uint32_t h,
    const uint8_t* colorBGRA, const float* depth, const float* matA, const float* matB, uint8_t* outBGRA) {
    if (!g_backend || !g_backend->isAvailable() || !colorBGRA || !depth || !matA || !matB || !outBGRA) return -1.0;
    if (!FrameInit(w, h)) return -1.0;
    using namespace warppulse;

    const float inv255 = 1.0f / 255.0f;
    const uint32_t nt = (static_cast<size_t>(w) * h >= 65536u && h >= 4u)
        ? std::min<uint32_t>(8u, std::max<uint32_t>(1u, std::thread::hardware_concurrency())) : 1u;
    auto convertIn = [&](uint32_t y0, uint32_t y1) {
        for (uint32_t y = y0; y < y1; ++y) {
            auto* dstRow = reinterpret_cast<float*>(g_frame.hudMapped + static_cast<size_t>(y) * g_frame.hudPitch);
            const uint8_t* srcRow = colorBGRA + static_cast<size_t>(y) * w * 4;
            for (uint32_t x = 0; x < w; ++x) {
                dstRow[x * 4 + 0] = srcRow[x * 4 + 2] * inv255;
                dstRow[x * 4 + 1] = srcRow[x * 4 + 1] * inv255;
                dstRow[x * 4 + 2] = srcRow[x * 4 + 0] * inv255;
                dstRow[x * 4 + 3] = srcRow[x * 4 + 3] * inv255;
            }
            std::memcpy(g_frame.depthMapped + static_cast<size_t>(y) * g_frame.depthPitch,
                        depth + static_cast<size_t>(y) * w, static_cast<size_t>(w) * sizeof(float));
        }
    };
    if (nt > 1u) {
        std::vector<std::thread> workers;
        workers.reserve(nt);
        const uint32_t chunk = (h + nt - 1u) / nt;
        for (uint32_t t = 0; t < nt; ++t) {
            const uint32_t y0 = t * chunk;
            const uint32_t y1 = std::min(h, y0 + chunk);
            if (y0 >= y1) break;
            workers.emplace_back(convertIn, y0, y1);
        }
        for (auto& th : workers) th.join();
    } else {
        convertIn(0u, h);
    }
    if (!SUCCEEDED(g_frame.alloc->Reset()) || !SUCCEEDED(g_frame.cmd->Reset(g_frame.alloc.Get(), nullptr))) {
        g_frame.dead = true; return -1.0;
    }
    FrameTransition(g_frame.hudless.Get(), g_frame.hudState, D3D12_RESOURCE_STATE_COPY_DEST);
    FrameTransition(g_frame.depth.Get(), g_frame.depthState, D3D12_RESOURCE_STATE_COPY_DEST);
    {
        D3D12_TEXTURE_COPY_LOCATION dstL{}; dstL.pResource = g_frame.hudless.Get(); dstL.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
        D3D12_TEXTURE_COPY_LOCATION srcL{}; srcL.pResource = g_frame.hudStg.Get(); srcL.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
        srcL.PlacedFootprint.Footprint = {DXGI_FORMAT_R32G32B32A32_FLOAT, w, h, 1, g_frame.hudPitch};
        g_frame.cmd->CopyTextureRegion(&dstL, 0, 0, 0, &srcL, nullptr);
    }
    {
        D3D12_TEXTURE_COPY_LOCATION dstL{}; dstL.pResource = g_frame.depth.Get(); dstL.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
        D3D12_TEXTURE_COPY_LOCATION srcL{}; srcL.pResource = g_frame.depthStg.Get(); srcL.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
        srcL.PlacedFootprint.Footprint = {DXGI_FORMAT_R32_FLOAT, w, h, 1, g_frame.depthPitch};
        g_frame.cmd->CopyTextureRegion(&dstL, 0, 0, 0, &srcL, nullptr);
    }
    FrameTransition(g_frame.hudless.Get(), g_frame.hudState, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
    FrameTransition(g_frame.depth.Get(), g_frame.depthState, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
    FrameTransition(g_frame.output.Get(), g_frame.outState, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
    wrapper::WarpPulseGpuConstants c{};
    c.outAndDepthDim[0] = w; c.outAndDepthDim[1] = h; c.outAndDepthDim[2] = w; c.outAndDepthDim[3] = h;
    c.outputSubrect[2] = static_cast<int32_t>(w); c.outputSubrect[3] = static_cast<int32_t>(h);
    c.hudlessSubrect[2] = static_cast<int32_t>(w); c.hudlessSubrect[3] = static_cast<int32_t>(h);
    c.uiSubrect[2] = static_cast<int32_t>(w); c.uiSubrect[3] = static_cast<int32_t>(h);
    c.depthSubrect[2] = static_cast<int32_t>(w); c.depthSubrect[3] = static_cast<int32_t>(h);
    c.noWarpSubrect[2] = static_cast<int32_t>(w); c.noWarpSubrect[3] = static_cast<int32_t>(h);
    c.seedRadiusFrame[0] = 257u;
    float r = 3.0f; std::memcpy(&c.seedRadiusFrame[1], &r, sizeof(float));
    c.boolFlags[2] = 0u;
    std::memcpy(c.camRelMatrixA, matA, sizeof(float) * 16);
    std::memcpy(c.camRelMatrixB, matB, sizeof(float) * 16);
    wrapper::D3D12NativeResourceBindings nr{};
    nr.hudless = g_frame.hudless.Get(); nr.ui = nullptr;
    nr.depth = g_frame.depth.Get(); nr.output = g_frame.output.Get(); nr.scatterW = w; nr.scatterH = h;
    g_frame.cmd->EndQuery(g_frame.qHeap.Get(), D3D12_QUERY_TYPE_TIMESTAMP, 0);
    bool ok = g_backend->RecordDispatch(g_frame.cmd.Get(), wrapper::WarpPass::Pass3_FastSingleGather, warp_ref::ComputeOutputGrid(w, h), c, nr);
    g_frame.cmd->EndQuery(g_frame.qHeap.Get(), D3D12_QUERY_TYPE_TIMESTAMP, 1);
    g_frame.cmd->ResolveQueryData(g_frame.qHeap.Get(), D3D12_QUERY_TYPE_TIMESTAMP, 0, 2, g_frame.qReadback.Get(), 0);
    FrameTransition(g_frame.output.Get(), g_frame.outState, D3D12_RESOURCE_STATE_COPY_SOURCE);
    {
        D3D12_TEXTURE_COPY_LOCATION srcL{}; srcL.pResource = g_frame.output.Get(); srcL.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
        D3D12_TEXTURE_COPY_LOCATION dstL{}; dstL.pResource = g_frame.outRb.Get(); dstL.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
        dstL.PlacedFootprint.Footprint = {DXGI_FORMAT_R32G32B32A32_FLOAT, w, h, 1, g_frame.outRbPitch};
        g_frame.cmd->CopyTextureRegion(&dstL, 0, 0, 0, &srcL, nullptr);
    }
    if (!SUCCEEDED(g_frame.cmd->Close())) { g_frame.dead = true; return -1.0; }
    ID3D12CommandList* l[1] = {g_frame.cmd.Get()};
    g_backend->commandQueue()->ExecuteCommandLists(1, l);
    if (!g_backend->WaitForGpu() || !ok) { g_frame.dead = true; return -1.0; }
    auto convertOut = [&](uint32_t y0, uint32_t y1) {
        for (uint32_t y = y0; y < y1; ++y) {
            const auto* row = reinterpret_cast<const warppulse::warp_ref::Float4*>(g_frame.outRbMapped + static_cast<size_t>(y) * g_frame.outRbPitch);
            uint8_t* oRow = outBGRA + static_cast<size_t>(y) * w * 4;
            for (uint32_t x = 0; x < w; ++x) {
                oRow[x * 4 + 0] = static_cast<uint8_t>(std::max(0.0f, std::min(1.0f, row[x].b)) * 255.0f);
                oRow[x * 4 + 1] = static_cast<uint8_t>(std::max(0.0f, std::min(1.0f, row[x].g)) * 255.0f);
                oRow[x * 4 + 2] = static_cast<uint8_t>(std::max(0.0f, std::min(1.0f, row[x].r)) * 255.0f);
                oRow[x * 4 + 3] = 255;
            }
        }
    };
    if (nt > 1u) {
        std::vector<std::thread> workers;
        workers.reserve(nt);
        const uint32_t chunk = (h + nt - 1u) / nt;
        for (uint32_t t = 0; t < nt; ++t) {
            const uint32_t y0 = t * chunk;
            const uint32_t y1 = std::min(h, y0 + chunk);
            if (y0 >= y1) break;
            workers.emplace_back(convertOut, y0, y1);
        }
        for (auto& th : workers) th.join();
    } else {
        convertOut(0u, h);
    }
    UINT64 vals[2] = {}; void* qm = nullptr;
    D3D12_RANGE qr{0, sizeof(vals)};
    if (SUCCEEDED(g_frame.qReadback->Map(0, &qr, &qm)) && qm) {
        std::memcpy(vals, qm, sizeof(vals));
        D3D12_RANGE zw{0, 0}; g_frame.qReadback->Unmap(0, &zw);
        UINT64 freq = CachedFreq();
        if (freq && vals[1] >= vals[0]) return static_cast<double>(vals[1] - vals[0]) * 1000.0 / static_cast<double>(freq);
    }
    return -1.0;
}
WP_AMD_API void WarpPulseAmd_Shutdown() {
    if (g_backend) {
        for (auto& s : g_async) {
            if (s.submitted && s.fence && s.fenceEvent) {
                s.fence->SetEventOnCompletion(s.value, s.fenceEvent);
                WaitForSingleObject(s.fenceEvent, 5000);
            }
        }
        g_backend->WaitForGpu();
    }
    g_asyncReady = false;
    g_asyncCursor = 0;
    for (auto& s : g_async) { s = AsyncSlot{}; }
    g_gpu = GpuState{};
    g_frame.Reset();
    g_backend.reset();
}
}
