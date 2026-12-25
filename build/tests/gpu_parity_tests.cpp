#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <d3d12.h>
#include <wrl/client.h>
#include <vulkan/vulkan.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#include "warppulse_backend_d3d12.h"
#include "warppulse_backend_vulkan.h"
#include "warppulse_runtime_adapter.h"
using Microsoft::WRL::ComPtr;
namespace warppulse::wp {
uint32_t gInstanceCounter = 0x4000u;
}
namespace {
int g_checks   = 0;
int g_failures = 0;
#define CHECK(cond, msg)                                                        \
    do {                                                                        \
        ++g_checks;                                                             \
        if (!(cond)) {                                                          \
            ++g_failures;                                                       \
            std::printf("  FAIL %s:%d: %s\n", __FILE__, __LINE__, (msg));       \
        }                                                                       \
    } while (0)
void Section(const char* title) {
    std::printf("\n%s\n", title);
}
void SetIdentity(float m[16]) {
    for (int i = 0; i < 16; ++i) {
        m[i] = (i % 5 == 0) ? 1.0f : 0.0f;
    }
}
void MakeYaw(float rad, float m[16]) {
    SetIdentity(m);
    const float c = std::cos(rad);
    const float s = std::sin(rad);
    m[0] = c;
    m[2] = s;
    m[8] = -s;
    m[10] = c;
}
void MakePerspective(float m[16]) {
    std::memset(m, 0, sizeof(float) * 16);
    m[0]  = 1.0f;
    m[5]  = 1.0f;
    m[10] = 100.0f / 99.9f;
    m[11] = 1.0f;
    m[14] = -10.0f / 99.9f;
    m[15] = 0.0f;
}
bool ImagesMatch(const warppulse::warp_ref::Image2D<warppulse::warp_ref::Float4>& a,
                 const warppulse::warp_ref::Image2D<warppulse::warp_ref::Float4>& b,
                 float eps = 1e-4f) {
    if (a.width() != b.width() || a.height() != b.height()) {
        return false;
    }
    for (uint32_t y = 0; y < a.height(); ++y) {
        for (uint32_t x = 0; x < a.width(); ++x) {
            const auto& pa = a.at(x, y);
            const auto& pb = b.at(x, y);
            if (!std::isfinite(pb.r) || !std::isfinite(pb.g) ||
                !std::isfinite(pb.b) || !std::isfinite(pb.a)) {
                return false;
            }
            if (std::fabs(pa.r - pb.r) > eps || std::fabs(pa.g - pb.g) > eps ||
                std::fabs(pa.b - pb.b) > eps || std::fabs(pa.a - pb.a) > eps) {
                std::printf("    mismatch (%u,%u): ref=(%.4f,%.4f,%.4f,%.4f) got=(%.4f,%.4f,%.4f,%.4f)\n",
                            x, y, pa.r, pa.g, pa.b, pa.a, pb.r, pb.g, pb.b, pb.a);
                return false;
            }
        }
    }
    return true;
}
bool AllFinite(const warppulse::warp_ref::Image2D<warppulse::warp_ref::Float4>& img) {
    for (uint32_t y = 0; y < img.height(); ++y) {
        for (uint32_t x = 0; x < img.width(); ++x) {
            const auto& p = img.at(x, y);
            if (!std::isfinite(p.r) || !std::isfinite(p.g) ||
                !std::isfinite(p.b) || !std::isfinite(p.a)) {
                return false;
            }
        }
    }
    return true;
}
warppulse::wp::WarpPulseKernelParamsBlock MakeBlock(uint32_t w, uint32_t h) {
    warppulse::wp::WarpPulseKernelParamsBlock blk{};
    blk.outDimA = w;
    blk.outDimB = h;
    blk.depthDimDup[0] = w;
    blk.depthDimDup[1] = h;
    blk.outputSubrect[2] = static_cast<int32_t>(w);
    blk.outputSubrect[3] = static_cast<int32_t>(h);
    blk.backbufferSubrect[2] = static_cast<int32_t>(w);
    blk.backbufferSubrect[3] = static_cast<int32_t>(h);
    blk.hudlessSubrect[2] = static_cast<int32_t>(w);
    blk.hudlessSubrect[3] = static_cast<int32_t>(h);
    blk.uiSubrect[2] = static_cast<int32_t>(w);
    blk.uiSubrect[3] = static_cast<int32_t>(h);
    blk.depthSubrect[2] = static_cast<int32_t>(w);
    blk.depthSubrect[3] = static_cast<int32_t>(h);
    blk.noWarpSubrect[2] = static_cast<int32_t>(w);
    blk.noWarpSubrect[3] = static_cast<int32_t>(h);
    blk.seed = 257u;
    blk.radiusR = 3.0f;
    blk.flag3D0 = true;
    SetIdentity(blk.camRelMatrixA);
    SetIdentity(blk.camRelMatrixB);
    return blk;
}
struct ParityParamEntry {
    std::string key;
    int32_t     i32 = 0;
    void*       ptr = nullptr;
    int         kind = 0;
};
struct ParityMockParams final : warppulse::wp::WPParameter {
    std::vector<ParityParamEntry> entries;
    ParityParamEntry* find(const char* name) {
        for (auto& e : entries) {
            if (e.key == name) return &e;
        }
        return nullptr;
    }
    void setI32(const char* name, int32_t v) {
        if (auto* e = find(name)) { e->i32 = v; e->kind = 1; return; }
        entries.push_back(ParityParamEntry{name, v, nullptr, 1});
    }
    void setPtr(const char* name, void* v) {
        if (auto* e = find(name)) { e->ptr = v; e->kind = 4; return; }
        entries.push_back(ParityParamEntry{name, 0, v, 4});
    }
    int GetByName(const char* name, void* out) override {
        auto* e = find(name);
        if (!e) return 0;
        if (e->kind == 1) { *static_cast<int32_t*>(out) = e->i32; return 1; }
        if (e->kind == 4) { *static_cast<void**>(out) = e->ptr; return 1; }
        return 0;
    }
};
}
int main() {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    std::printf("================================================================\n");
    std::printf("gpu_parity_tests — Release-8 3-way CPU / D3D12 / Vulkan 1.3 parity\n");
    std::printf("================================================================\n");
    using namespace warppulse::wrapper;
    using namespace warppulse::warp_ref;
    D3D12WarpPulseBackend d3dGpu(WARPPULSE_SHADER_DIR);
    CHECK(d3dGpu.isAvailable(), "D3D12 SM 6.6 + AtomicInt64OnTypedResource backend available");
    if (!d3dGpu.isAvailable()) {
        std::printf("  ERROR (D3D12): %s\n", d3dGpu.lastError().c_str());
        return 1;
    }
    std::printf("  Adapter: D3D12 = %s (RDNA4=%s)\n",
                d3dGpu.adapterName().c_str(), d3dGpu.isRdna4() ? "true" : "false");
    VulkanWarpPulseBackend vkGpu(WARPPULSE_SHADER_DIR);
    CHECK(vkGpu.isAvailable(), "Vulkan 1.3 + shaderBufferInt64Atomics backend available");
    if (!vkGpu.isAvailable()) {
        std::printf("  ERROR (Vulkan): %s\n", vkGpu.lastError().c_str());
        return 1;
    }
    std::printf("  Adapter: Vulkan = %s (RDNA4=%s)\n",
                vkGpu.adapterName().c_str(), vkGpu.isRdna4() ? "true" : "false");
    CpuRefWarpPulseBackend cpu;
    WarpPulseRuntimeAdapter cpuAdapter(cpu);
    WarpPulseRuntimeAdapter d3dAdapter(d3dGpu);
    WarpPulseRuntimeAdapter vkAdapter(vkGpu);
    constexpr uint32_t W = 16u, H = 16u;
    Image2D<Float4> hudless(W, H, Float4{0.15f, 0.25f, 0.35f, 0.8f});
    Image2D<Float4> backbuffer(W, H, Float4{0.9f, 0.1f, 0.2f, 1.0f});
    Image2D<Float4> ui(W, H, Float4{0.0f, 0.0f, 0.0f, 0.0f});
    Image2D<float> depth(W, H, 0.5f);
    Image2D<uint8_t> mask(W, H, 0u);
    for (uint32_t y = 0; y < H; ++y) {
        for (uint32_t x = 0; x < W; ++x) {
            hudless.at(x, y) = Float4{
                static_cast<float>(x) / 15.0f,
                static_cast<float>(y) / 15.0f,
                0.3f,
                0.75f};
            depth.at(x, y) = 0.25f + 0.5f * (static_cast<float>(x) / 15.0f);
        }
    }
    ui.at(0, 0) = Float4{0.0f, 1.0f, 0.0f, 0.5f};
    ui.at(5, 7) = Float4{1.0f, 1.0f, 0.0f, 0.25f};
    mask.at(0, 0) = 1u;
    Image2D<ScatterEntry> scatterCpu(W, H);
    Image2D<Float4> outCpu(W, H), outD3d(W, H), outVk(W, H);
    WarpPulseResourceBindings resCpu{&backbuffer, &hudless, &ui, &depth, &mask, &scatterCpu, &outCpu};
    WarpPulseResourceBindings resD3d{&backbuffer, &hudless, &ui, &depth, &mask, nullptr, &outD3d};
    WarpPulseResourceBindings resVk{&backbuffer, &hudless, &ui, &depth, &mask, nullptr, &outVk};
    Section("[G1] Pass 2 (Passthrough + UI composite + backbufferFlag)");
    auto blk = MakeBlock(W, H);
    cpuAdapter.EvaluatePassthrough(blk, resCpu);
    d3dAdapter.EvaluatePassthrough(blk, resD3d);
    vkAdapter.EvaluatePassthrough(blk, resVk);
    CHECK(ImagesMatch(outCpu, outD3d), "Pass 2 straight UI: D3D12 == CPU ref");
    CHECK(ImagesMatch(outCpu, outVk),  "Pass 2 straight UI: Vulkan == CPU ref");
    blk.backbufferFlag = true;
    cpuAdapter.EvaluatePassthrough(blk, resCpu);
    d3dAdapter.EvaluatePassthrough(blk, resD3d);
    vkAdapter.EvaluatePassthrough(blk, resVk);
    CHECK(ImagesMatch(outCpu, outD3d), "Pass 2 backbufferFlag: D3D12 == CPU ref");
    CHECK(ImagesMatch(outCpu, outVk),  "Pass 2 backbufferFlag: Vulkan == CPU ref");
    blk.backbufferFlag = false;
    Section("[G2] Pass 3 (Fast single-gather warp, 1 deg yaw)");
    MakeYaw(0.01745329f, blk.camRelMatrixA);
    cpuAdapter.EvaluateFastPromote(blk, resCpu);
    d3dAdapter.EvaluateFastPromote(blk, resD3d);
    vkAdapter.EvaluateFastPromote(blk, resVk);
    CHECK(AllFinite(outD3d) && AllFinite(outVk), "Pass 3 D3D12 & Vulkan outputs are all-finite");
    CHECK(ImagesMatch(outCpu, outD3d), "Pass 3: D3D12 == CPU ref");
    CHECK(ImagesMatch(outCpu, outVk),  "Pass 3: Vulkan == CPU ref");
    Section("[G3] Pass 0 + Pass 1 (Depth-scatter + gather/inpaint, identity + 10 deg yaw)");
    SetIdentity(blk.camRelMatrixB);
    cpuAdapter.EvaluateScatterGather(blk, resCpu);
    d3dAdapter.EvaluateScatterGather(blk, resD3d);
    vkAdapter.EvaluateScatterGather(blk, resVk);
    CHECK(ImagesMatch(outCpu, outD3d), "Pass 0+1 identity: D3D12 == CPU ref");
    CHECK(ImagesMatch(outCpu, outVk),  "Pass 0+1 identity: Vulkan == CPU ref");
    MakeYaw(0.1745329f, blk.camRelMatrixB);
    cpuAdapter.EvaluateScatterGather(blk, resCpu);
    d3dAdapter.EvaluateScatterGather(blk, resD3d);
    vkAdapter.EvaluateScatterGather(blk, resVk);
    CHECK(AllFinite(outD3d) && AllFinite(outVk), "Pass 0+1 10 deg outputs are all-finite");
    CHECK(ImagesMatch(outCpu, outD3d), "Pass 0+1 10 deg: D3D12 == CPU ref");
    CHECK(ImagesMatch(outCpu, outVk),  "Pass 0+1 10 deg: Vulkan == CPU ref");
    Section("[G4] Live EvaluateFeature 3-way parity (CPU == D3D12 == Vulkan)");
    uint64_t dummyHud = 0x3001u, dummyDepth = 0x3002u, dummyOut = 0x3003u;
    uint64_t dummyUi = 0x3004u, dummyMask = 0x3005u;
    float idMat[16]{}, perspMat[16]{}, yaw1Deg[16]{}, yaw10Deg[16]{};
    SetIdentity(idMat);
    MakePerspective(perspMat);
    MakeYaw(0.01745329f, yaw1Deg);
    MakeYaw(0.1745329f, yaw10Deg);
    ParityMockParams params;
    params.setI32("WarpPulse.Output.Width", static_cast<int32_t>(W));
    params.setI32("WarpPulse.Output.Height", static_cast<int32_t>(H));
    params.setPtr("HudlessColor", &dummyHud);
    params.setPtr("Depth", &dummyDepth);
    params.setPtr("Output", &dummyOut);
    params.setPtr("UIColorAlpha", &dummyUi);
    params.setPtr("NoWarpMask", &dummyMask);
    params.setPtr("WarpPulse.WorldToViewMatrix", idMat);
    params.setPtr("WarpPulse.ViewToClipMatrix", perspMat);
    params.setPtr("WarpPulse.PrevRenderedViewToClipMatrix", perspMat);
    params.setPtr("WarpPulse.PrevRenderedWorldToViewMatrix", idMat);
    params.setI32("WarpPulse.DepthInverted", 1);
    warppulse::wp::FeatureHandle hCpu = nullptr, hD3d = nullptr, hVk = nullptr;
    CHECK(cpuAdapter.Init(0u) == 1u && d3dAdapter.Init(0u) == 1u && vkAdapter.Init(0u) == 1u,
          "All 3 live adapters Init succeed");
    CHECK(cpuAdapter.CreateFeature(15u, &params, &hCpu) == 1u &&
              d3dAdapter.CreateFeature(15u, &params, &hD3d) == 1u &&
              vkAdapter.CreateFeature(15u, &params, &hVk) == 1u,
          "All 3 live adapters CreateFeature succeed");
    const auto* kCpu = static_cast<const warppulse::wp::FeatureRegistryKey*>(hCpu);
    const auto* kD3d = static_cast<const warppulse::wp::FeatureRegistryKey*>(hD3d);
    const auto* kVk  = static_cast<const warppulse::wp::FeatureRegistryKey*>(hVk);
    params.setPtr("WarpPulse.WorldToViewMatrix", idMat);
    params.setI32("WarpPulse.IsRenderedFrame", 1);
    const uint32_t rcP2Cpu = cpuAdapter.EvaluateFeature(nullptr, kCpu, &params, resCpu);
    const uint32_t rcP2D3d = d3dAdapter.EvaluateFeature(nullptr, kD3d, &params, resD3d);
    const uint32_t rcP2Vk  = vkAdapter.EvaluateFeature(nullptr, kVk, &params, resVk);
    CHECK(rcP2Cpu == 1u && rcP2D3d == 1u && rcP2Vk == 1u,
          "Live EvaluateFeature Pass 2 succeeds on all 3 backends");
    CHECK(ImagesMatch(outCpu, outD3d) && ImagesMatch(outCpu, outVk),
          "Live EvaluateFeature Pass 2: CPU == D3D12 == Vulkan");
    params.setPtr("WarpPulse.WorldToViewMatrix", yaw1Deg);
    params.setI32("WarpPulse.IsRenderedFrame", 0);
    CHECK(cpuAdapter.EvaluateFeature(nullptr, kCpu, &params, resCpu) == 1u &&
              d3dAdapter.EvaluateFeature(nullptr, kD3d, &params, resD3d) == 1u &&
              vkAdapter.EvaluateFeature(nullptr, kVk, &params, resVk) == 1u,
          "Live EvaluateFeature Pass 3 succeeds on all 3 backends");
    CHECK(ImagesMatch(outCpu, outD3d) && ImagesMatch(outCpu, outVk),
          "Live EvaluateFeature Pass 3: CPU == D3D12 == Vulkan");
    params.setPtr("WarpPulse.WorldToViewMatrix", yaw10Deg);
    params.setI32("WarpPulse.IsRenderedFrame", 0);
    CHECK(cpuAdapter.EvaluateFeature(nullptr, kCpu, &params, resCpu) == 1u &&
              d3dAdapter.EvaluateFeature(nullptr, kD3d, &params, resD3d) == 1u &&
              vkAdapter.EvaluateFeature(nullptr, kVk, &params, resVk) == 1u,
          "Live EvaluateFeature Pass 0+1 succeeds on all 3 backends");
    CHECK(ImagesMatch(outD3d, outVk, 1e-4f),
          "Live EvaluateFeature Pass 0+1: D3D12 == Vulkan (eps=1e-4)");
    CHECK(ImagesMatch(outCpu, outD3d, 0.1f) && ImagesMatch(outCpu, outVk, 0.1f),
          "Live EvaluateFeature Pass 0+1: CPU ~= D3D12 == Vulkan (round tie-break)");
    cpuAdapter.ReleaseFeature(kCpu);
    d3dAdapter.ReleaseFeature(kD3d);
    vkAdapter.ReleaseFeature(kVk);
    cpuAdapter.Shutdown();
    d3dAdapter.Shutdown();
    vkAdapter.Shutdown();
    Section("[G5] D3D12 WARP software fallback parity");
    D3D12WarpPulseBackend warpGpu(WARPPULSE_SHADER_DIR, true);
    CHECK(warpGpu.isAvailable(), "D3D12 WARP backend available");
    if (warpGpu.isAvailable()) {
        std::printf("  Adapter: WARP = %s\n", warpGpu.adapterName().c_str());
        WarpPulseRuntimeAdapter warpAdapter(warpGpu);
        Image2D<Float4> outWarp(W, H);
        WarpPulseResourceBindings resWarp{&backbuffer, &hudless, &ui, &depth, &mask, nullptr, &outWarp};
        auto wblk = MakeBlock(W, H);
        cpuAdapter.EvaluatePassthrough(wblk, resCpu);
        warpAdapter.EvaluatePassthrough(wblk, resWarp);
        CHECK(ImagesMatch(outCpu, outWarp), "WARP Pass 2 == CPU ref");
        MakeYaw(0.01745329f, wblk.camRelMatrixA);
        cpuAdapter.EvaluateFastPromote(wblk, resCpu);
        warpAdapter.EvaluateFastPromote(wblk, resWarp);
        CHECK(ImagesMatch(outCpu, outWarp), "WARP Pass 3 == CPU ref");
        MakeYaw(0.1745329f, wblk.camRelMatrixB);
        cpuAdapter.EvaluateScatterGather(wblk, resCpu);
        warpAdapter.EvaluateScatterGather(wblk, resWarp);
        CHECK(ImagesMatch(outCpu, outWarp), "WARP Pass 0+1 10 deg == CPU ref");
    }
    CHECK(!d3dGpu.deviceRemoved() && !vkGpu.deviceLost(),
          "Neither D3D12 nor Vulkan suffered device removal / TDR");
    Section("[G6] Single-command-list native GPU-resident parity (Pass 0 + Barrier + Pass 1)");
    {
        auto nBlk = MakeBlock(W, H);
        MakeYaw(0.1745329f, nBlk.camRelMatrixB);
        const WarpPulseGpuConstants nConst = PackKernelParamsToGpuConstants(nBlk, true, false, false);
        const Grid2D scatterGrid = ComputeScatterGrid(W, H);
        const Grid2D outGrid = ComputeOutputGrid(W, H);
        Image2D<Float4> outCpuG6(W, H), outNativeD3d(W, H), outNativeVk(W, H);
        WarpPulseResourceBindings rCpuG6{&backbuffer, &hudless, &ui, &depth, &mask, &scatterCpu, &outCpuG6};
        cpuAdapter.EvaluateScatterGather(nBlk, rCpuG6);
        bool d3dG6Ok = false;
        {
            ID3D12Device* dev = d3dGpu.device();
            ID3D12CommandQueue* q = d3dGpu.commandQueue();
            ComPtr<ID3D12CommandAllocator> alloc;
            ComPtr<ID3D12GraphicsCommandList> cmd;
            auto alignUp = [](UINT v, UINT a) { return (v + a - 1u) & ~(a - 1u); };
            auto createTex = [&](DXGI_FORMAT fmt, D3D12_RESOURCE_FLAGS flags,
                                 D3D12_RESOURCE_STATES state, ComPtr<ID3D12Resource>& out) {
                D3D12_HEAP_PROPERTIES hp{};
                hp.Type = D3D12_HEAP_TYPE_DEFAULT;
                D3D12_RESOURCE_DESC d{};
                d.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
                d.Width = W; d.Height = H; d.DepthOrArraySize = 1; d.MipLevels = 1;
                d.Format = fmt; d.SampleDesc.Count = 1; d.Flags = flags;
                return SUCCEEDED(dev->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &d, state, nullptr, IID_PPV_ARGS(&out)));
            };
            auto createBuf = [&](UINT64 size, D3D12_HEAP_TYPE ht, D3D12_RESOURCE_STATES state,
                                 ComPtr<ID3D12Resource>& out) {
                D3D12_HEAP_PROPERTIES hp{};
                hp.Type = ht;
                D3D12_RESOURCE_DESC d{};
                d.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
                d.Width = size; d.Height = 1; d.DepthOrArraySize = 1; d.MipLevels = 1;
                d.SampleDesc.Count = 1; d.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
                return SUCCEEDED(dev->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &d, state, nullptr, IID_PPV_ARGS(&out)));
            };
            auto uploadSrv = [&](ID3D12GraphicsCommandList* cl, DXGI_FORMAT fmt, UINT bpp,
                                 const void* src, ComPtr<ID3D12Resource>& tex, ComPtr<ID3D12Resource>& stg) {
                createTex(fmt, D3D12_RESOURCE_FLAG_NONE, D3D12_RESOURCE_STATE_COPY_DEST, tex);
                const UINT rowBytes = W * bpp;
                const UINT pitch = alignUp(rowBytes, D3D12_TEXTURE_DATA_PITCH_ALIGNMENT);
                createBuf(static_cast<UINT64>(pitch) * H, D3D12_HEAP_TYPE_UPLOAD,
                          D3D12_RESOURCE_STATE_GENERIC_READ, stg);
                uint8_t* m = nullptr;
                if (SUCCEEDED(stg->Map(0, nullptr, reinterpret_cast<void**>(&m)))) {
                    const auto* sb = static_cast<const uint8_t*>(src);
                    for (uint32_t y = 0; y < H; ++y) {
                        std::memcpy(m + static_cast<size_t>(y) * pitch, sb + static_cast<size_t>(y) * rowBytes, rowBytes);
                    }
                    stg->Unmap(0, nullptr);
                }
                D3D12_TEXTURE_COPY_LOCATION dst{}; dst.pResource = tex.Get(); dst.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
                D3D12_TEXTURE_COPY_LOCATION srcLoc{}; srcLoc.pResource = stg.Get(); srcLoc.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
                srcLoc.PlacedFootprint.Footprint = {fmt, W, H, 1, pitch};
                cl->CopyTextureRegion(&dst, 0, 0, 0, &srcLoc, nullptr);
                D3D12_RESOURCE_BARRIER b{}; b.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
                b.Transition = {tex.Get(), D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES,
                                D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE};
                cl->ResourceBarrier(1, &b);
            };
            if (dev && q &&
                SUCCEEDED(dev->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&alloc))) &&
                SUCCEEDED(dev->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, alloc.Get(), nullptr, IID_PPV_ARGS(&cmd)))) {
                ComPtr<ID3D12Resource> t0, t1, t2, t4, t5, s0, s1, s2, s4, s5, outTex, rbBuf;
                uploadSrv(cmd.Get(), DXGI_FORMAT_R32G32B32A32_FLOAT, 16u, backbuffer.raw().data(), t0, s0);
                uploadSrv(cmd.Get(), DXGI_FORMAT_R32G32B32A32_FLOAT, 16u, hudless.raw().data(),    t1, s1);
                uploadSrv(cmd.Get(), DXGI_FORMAT_R32G32B32A32_FLOAT, 16u, ui.raw().data(),         t2, s2);
                uploadSrv(cmd.Get(), DXGI_FORMAT_R32_FLOAT,           4u, depth.raw().data(),      t4, s4);
                uploadSrv(cmd.Get(), DXGI_FORMAT_R8_UINT,             1u, mask.raw().data(),       t5, s5);
                createTex(DXGI_FORMAT_R32G32B32A32_FLOAT, D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS,
                          D3D12_RESOURCE_STATE_UNORDERED_ACCESS, outTex);
                const UINT outPitch = alignUp(W * 16u, D3D12_TEXTURE_DATA_PITCH_ALIGNMENT);
                createBuf(static_cast<UINT64>(outPitch) * H, D3D12_HEAP_TYPE_READBACK,
                          D3D12_RESOURCE_STATE_COPY_DEST, rbBuf);
                D3D12NativeResourceBindings nr{};
                nr.backbuffer = t0.Get(); nr.hudless = t1.Get(); nr.ui = t2.Get();
                nr.depth = t4.Get(); nr.noWarpMask = t5.Get(); nr.output = outTex.Get();
                nr.scatterW = W; nr.scatterH = H;
                d3dG6Ok = d3dGpu.RecordDispatch(cmd.Get(), WarpPass::Pass0_DepthScatter, scatterGrid, nConst, nr);
                d3dGpu.RecordScatterBarrier(cmd.Get());
                d3dG6Ok = d3dG6Ok && d3dGpu.RecordDispatch(cmd.Get(), WarpPass::Pass1_GatherInpaintComposite, outGrid, nConst, nr);
                D3D12_RESOURCE_BARRIER ob{}; ob.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
                ob.Transition = {outTex.Get(), D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES,
                                 D3D12_RESOURCE_STATE_UNORDERED_ACCESS, D3D12_RESOURCE_STATE_COPY_SOURCE};
                cmd->ResourceBarrier(1, &ob);
                D3D12_TEXTURE_COPY_LOCATION sc{}; sc.pResource = outTex.Get(); sc.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
                D3D12_TEXTURE_COPY_LOCATION dc{}; dc.pResource = rbBuf.Get(); dc.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
                dc.PlacedFootprint.Footprint = {DXGI_FORMAT_R32G32B32A32_FLOAT, W, H, 1, outPitch};
                cmd->CopyTextureRegion(&dc, 0, 0, 0, &sc, nullptr);
                if (d3dG6Ok && SUCCEEDED(cmd->Close())) {
                    ID3D12CommandList* lists[1] = {cmd.Get()};
                    q->ExecuteCommandLists(1, lists);
                    d3dG6Ok = d3dGpu.WaitForGpu();
                    if (d3dG6Ok) {
                        uint8_t* m = nullptr;
                        D3D12_RANGE rr{0, static_cast<SIZE_T>(outPitch) * H};
                        if (SUCCEEDED(rbBuf->Map(0, &rr, reinterpret_cast<void**>(&m)))) {
                            for (uint32_t y = 0; y < H; ++y) {
                                const auto* row = reinterpret_cast<const Float4*>(m + static_cast<size_t>(y) * outPitch);
                                for (uint32_t x = 0; x < W; ++x) outNativeD3d.at(x, y) = row[x];
                            }
                            D3D12_RANGE wr{0, 0};
                            rbBuf->Unmap(0, &wr);
                        }
                    }
                }
            }
        }
        bool vkG6Ok = false;
        {
            VkPhysicalDevice pd = vkGpu.physicalDevice();
            VkDevice dev = vkGpu.device();
            auto findMem = [&](uint32_t filter, VkMemoryPropertyFlags props) -> uint32_t {
                VkPhysicalDeviceMemoryProperties mp{};
                vkGetPhysicalDeviceMemoryProperties(pd, &mp);
                for (uint32_t i = 0; i < mp.memoryTypeCount; ++i) {
                    if ((filter & (1u << i)) != 0u && (mp.memoryTypes[i].propertyFlags & props) == props) return i;
                }
                return UINT32_MAX;
            };
            auto createBuf = [&](VkDeviceSize sz, VkBufferUsageFlags usage, VkMemoryPropertyFlags mp,
                                 VkBuffer& b, VkDeviceMemory& m) {
                VkBufferCreateInfo bi{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, nullptr, 0, sz, usage, VK_SHARING_MODE_EXCLUSIVE, 0, nullptr};
                if (vkCreateBuffer(dev, &bi, nullptr, &b) != VK_SUCCESS) return false;
                VkMemoryRequirements mr{}; vkGetBufferMemoryRequirements(dev, b, &mr);
                const uint32_t mt = findMem(mr.memoryTypeBits, mp);
                if (mt == UINT32_MAX) return false;
                VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, nullptr, mr.size, mt};
                if (vkAllocateMemory(dev, &ai, nullptr, &m) != VK_SUCCESS) return false;
                vkBindBufferMemory(dev, b, m, 0);
                return true;
            };
            struct VkImg {
                VkImage img = VK_NULL_HANDLE; VkDeviceMemory mem = VK_NULL_HANDLE; VkImageView view = VK_NULL_HANDLE;
                VkBuffer stg = VK_NULL_HANDLE; VkDeviceMemory stgMem = VK_NULL_HANDLE;
            };
            auto createImg = [&](VkFormat fmt, VkImageUsageFlags usage, VkImg& o) {
                VkImageCreateInfo ii{}; ii.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
                ii.imageType = VK_IMAGE_TYPE_2D; ii.format = fmt; ii.extent = {W, H, 1u};
                ii.mipLevels = 1; ii.arrayLayers = 1; ii.samples = VK_SAMPLE_COUNT_1_BIT;
                ii.tiling = VK_IMAGE_TILING_OPTIMAL; ii.usage = usage; ii.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
                if (vkCreateImage(dev, &ii, nullptr, &o.img) != VK_SUCCESS) return false;
                VkMemoryRequirements mr{}; vkGetImageMemoryRequirements(dev, o.img, &mr);
                const uint32_t mt = findMem(mr.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
                if (mt == UINT32_MAX) return false;
                VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, nullptr, mr.size, mt};
                if (vkAllocateMemory(dev, &ai, nullptr, &o.mem) != VK_SUCCESS) return false;
                vkBindImageMemory(dev, o.img, o.mem, 0);
                VkImageViewCreateInfo vi{}; vi.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
                vi.image = o.img; vi.viewType = VK_IMAGE_VIEW_TYPE_2D; vi.format = fmt;
                vi.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
                return vkCreateImageView(dev, &vi, nullptr, &o.view) == VK_SUCCESS;
            };
            auto barrier = [&](VkCommandBuffer cb, VkImage img, VkImageLayout ol, VkImageLayout nl,
                               VkAccessFlags sa, VkAccessFlags da, VkPipelineStageFlags ss, VkPipelineStageFlags ds) {
                VkImageMemoryBarrier b{}; b.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
                b.oldLayout = ol; b.newLayout = nl; b.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
                b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED; b.image = img;
                b.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
                b.srcAccessMask = sa; b.dstAccessMask = da;
                vkCmdPipelineBarrier(cb, ss, ds, 0, 0, nullptr, 0, nullptr, 1, &b);
            };
            auto uploadSrv = [&](VkCommandBuffer cb, VkFormat fmt, uint32_t bpp, const void* src, VkImg& o) {
                const VkDeviceSize bytes = static_cast<VkDeviceSize>(W) * H * bpp;
                createBuf(bytes, VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                          VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, o.stg, o.stgMem);
                void* p = nullptr;
                if (vkMapMemory(dev, o.stgMem, 0, bytes, 0, &p) == VK_SUCCESS) {
                    std::memcpy(p, src, static_cast<size_t>(bytes));
                    vkUnmapMemory(dev, o.stgMem);
                }
                createImg(fmt, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, o);
                barrier(cb, o.img, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                        0, VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);
                VkBufferImageCopy r{}; r.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}; r.imageExtent = {W, H, 1u};
                vkCmdCopyBufferToImage(cb, o.stg, o.img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &r);
                barrier(cb, o.img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                        VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT,
                        VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
            };
            VkCommandPool pool = VK_NULL_HANDLE;
            VkCommandPoolCreateInfo cpci{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO, nullptr,
                                         VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT, vkGpu.computeQueueFamily()};
            if (vkCreateCommandPool(dev, &cpci, nullptr, &pool) == VK_SUCCESS) {
                VkCommandBuffer cmd = VK_NULL_HANDLE;
                VkCommandBufferAllocateInfo cbai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, nullptr, pool,
                                                 VK_COMMAND_BUFFER_LEVEL_PRIMARY, 1};
                vkAllocateCommandBuffers(dev, &cbai, &cmd);
                VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO, nullptr,
                                            VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT, nullptr};
                vkBeginCommandBuffer(cmd, &bi);
                VkImg imgs[5]{}, outImg{};
                uploadSrv(cmd, VK_FORMAT_R32G32B32A32_SFLOAT, 16u, backbuffer.raw().data(), imgs[0]);
                uploadSrv(cmd, VK_FORMAT_R32G32B32A32_SFLOAT, 16u, hudless.raw().data(),    imgs[1]);
                uploadSrv(cmd, VK_FORMAT_R32G32B32A32_SFLOAT, 16u, ui.raw().data(),         imgs[2]);
                uploadSrv(cmd, VK_FORMAT_R32_SFLOAT,           4u, depth.raw().data(),      imgs[3]);
                uploadSrv(cmd, VK_FORMAT_R8_UINT,              1u, mask.raw().data(),       imgs[4]);
                createImg(VK_FORMAT_R32G32B32A32_SFLOAT, VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT, outImg);
                barrier(cmd, outImg.img, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_GENERAL,
                        0, VK_ACCESS_SHADER_WRITE_BIT, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
                VulkanNativeResourceBindings nr{};
                nr.backbufferView = imgs[0].view; nr.hudlessView = imgs[1].view; nr.uiView = imgs[2].view;
                nr.depthView = imgs[3].view; nr.noWarpMaskView = imgs[4].view; nr.outputView = outImg.view;
                nr.scatterW = W; nr.scatterH = H;
                vkG6Ok = vkGpu.RecordDispatch(cmd, WarpPass::Pass0_DepthScatter, scatterGrid, nConst, nr);
                vkGpu.RecordScatterBarrier(cmd);
                vkG6Ok = vkG6Ok && vkGpu.RecordDispatch(cmd, WarpPass::Pass1_GatherInpaintComposite, outGrid, nConst, nr);
                VkBuffer rbBuf = VK_NULL_HANDLE; VkDeviceMemory rbMem = VK_NULL_HANDLE;
                const VkDeviceSize rbBytes = static_cast<VkDeviceSize>(W) * H * 16u;
                createBuf(rbBytes, VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                          VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, rbBuf, rbMem);
                barrier(cmd, outImg.img, VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                        VK_ACCESS_SHADER_WRITE_BIT, VK_ACCESS_TRANSFER_READ_BIT,
                        VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);
                VkBufferImageCopy r{}; r.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}; r.imageExtent = {W, H, 1u};
                vkCmdCopyImageToBuffer(cmd, outImg.img, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, rbBuf, 1, &r);
                vkEndCommandBuffer(cmd);
                vkG6Ok = vkG6Ok && vkGpu.SubmitAndWait(cmd);
                if (vkG6Ok) {
                    void* p = nullptr;
                    if (vkMapMemory(dev, rbMem, 0, rbBytes, 0, &p) == VK_SUCCESS) {
                        const auto* px = static_cast<const Float4*>(p);
                        for (uint32_t y = 0; y < H; ++y) {
                            for (uint32_t x = 0; x < W; ++x) outNativeVk.at(x, y) = px[static_cast<size_t>(y) * W + x];
                        }
                        vkUnmapMemory(dev, rbMem);
                    }
                }
                if (rbBuf) vkDestroyBuffer(dev, rbBuf, nullptr);
                if (rbMem) vkFreeMemory(dev, rbMem, nullptr);
                auto destroyVkImg = [&](VkImg& o) {
                    if (o.view) vkDestroyImageView(dev, o.view, nullptr);
                    if (o.img) vkDestroyImage(dev, o.img, nullptr);
                    if (o.mem) vkFreeMemory(dev, o.mem, nullptr);
                    if (o.stg) vkDestroyBuffer(dev, o.stg, nullptr);
                    if (o.stgMem) vkFreeMemory(dev, o.stgMem, nullptr);
                };
                for (int i = 0; i < 5; ++i) destroyVkImg(imgs[i]);
                destroyVkImg(outImg);
                vkDestroyCommandPool(dev, pool, nullptr);
            }
        }
        CHECK(d3dG6Ok && vkG6Ok, "G6 single-command-list submit succeeded on both D3D12 and Vulkan");
        CHECK(ImagesMatch(outCpuG6, outNativeD3d, 1e-4f), "G6 Native D3D12 == CPU ref");
        CHECK(ImagesMatch(outCpuG6, outNativeVk,  1e-4f), "G6 Native Vulkan == CPU ref");
        CHECK(ImagesMatch(outNativeD3d, outNativeVk, 1e-4f), "G6 Native D3D12 == Native Vulkan");
    }
    Section("[G7] MotionVectors (t3) 3-way parity (Pass 0+1 & Pass 3)");
    {
        Image2D<Float2> mv(W, H, Float2{0.0f, 0.0f});
        for (uint32_t y = 4; y < 12; ++y) {
            for (uint32_t x = 4; x < 12; ++x) {
                mv.at(x, y) = Float2{2.0f, -1.0f};
            }
        }
        auto mvBlk = MakeBlock(W, H);
        mvBlk.mvSubrect[2] = static_cast<int32_t>(W);
        mvBlk.mvSubrect[3] = static_cast<int32_t>(H);
        SetIdentity(mvBlk.camRelMatrixA);
        SetIdentity(mvBlk.camRelMatrixB);
        Image2D<Float4> outCpuNoMv(W, H), outCpuMv(W, H), outD3dMv(W, H), outVkMv(W, H);
        WarpPulseResourceBindings rNoMv{&backbuffer, &hudless, &ui, &depth, &mask, &scatterCpu, &outCpuNoMv, nullptr, nullptr};
        WarpPulseResourceBindings rCpuMv{&backbuffer, &hudless, &ui, &depth, &mask, &scatterCpu, &outCpuMv, &mv, nullptr};
        WarpPulseResourceBindings rD3dMv{&backbuffer, &hudless, &ui, &depth, &mask, nullptr, &outD3dMv, &mv, nullptr};
        WarpPulseResourceBindings rVkMv{&backbuffer, &hudless, &ui, &depth, &mask, nullptr, &outVkMv, &mv, nullptr};
        cpuAdapter.EvaluateScatterGather(mvBlk, rNoMv);
        cpuAdapter.EvaluateScatterGather(mvBlk, rCpuMv);
        d3dAdapter.EvaluateScatterGather(mvBlk, rD3dMv);
        vkAdapter.EvaluateScatterGather(mvBlk, rVkMv);
        CHECK(!ImagesMatch(outCpuNoMv, outCpuMv, 1e-4f), "MotionVectors alter Pass 0+1 output");
        CHECK(ImagesMatch(outCpuMv, outD3dMv, 1e-4f), "Pass 0+1 with MV: D3D12 == CPU ref");
        CHECK(ImagesMatch(outCpuMv, outVkMv,  1e-4f), "Pass 0+1 with MV: Vulkan == CPU ref");
        cpuAdapter.EvaluateFastPromote(mvBlk, rCpuMv);
        d3dAdapter.EvaluateFastPromote(mvBlk, rD3dMv);
        vkAdapter.EvaluateFastPromote(mvBlk, rVkMv);
        CHECK(ImagesMatch(outCpuMv, outD3dMv, 1e-4f), "Pass 3 with MV: D3D12 == CPU ref");
        CHECK(ImagesMatch(outCpuMv, outVkMv,  1e-4f), "Pass 3 with MV: Vulkan == CPU ref");
    }
    Section("[G8] Async MatrixBuffer (t6) 3-way parity (Pass 0+1 & Pass 3)");
    {
        WarpPulseMatrixBufferGpu matBuf{};
        MakeYaw(0.01745329f, matBuf.camRelMatrixA);
        MakeYaw(0.1745329f,  matBuf.camRelMatrixB);
        auto mbBlk = MakeBlock(W, H);
        SetIdentity(mbBlk.camRelMatrixA);
        SetIdentity(mbBlk.camRelMatrixB);
        Image2D<Float4> outCpuMb(W, H), outD3dMb(W, H), outVkMb(W, H);
        WarpPulseResourceBindings rCpuMb{&backbuffer, &hudless, &ui, &depth, &mask, &scatterCpu, &outCpuMb, nullptr, &matBuf};
        WarpPulseResourceBindings rD3dMb{&backbuffer, &hudless, &ui, &depth, &mask, nullptr, &outD3dMb, nullptr, &matBuf};
        WarpPulseResourceBindings rVkMb{&backbuffer, &hudless, &ui, &depth, &mask, nullptr, &outVkMb, nullptr, &matBuf};
        cpuAdapter.EvaluateFastPromote(mbBlk, rCpuMb);
        d3dAdapter.EvaluateFastPromote(mbBlk, rD3dMb);
        vkAdapter.EvaluateFastPromote(mbBlk, rVkMb);
        CHECK(ImagesMatch(outCpuMb, outD3dMb, 1e-4f), "Pass 3 with MatrixBuffer: D3D12 == CPU ref");
        CHECK(ImagesMatch(outCpuMb, outVkMb,  1e-4f), "Pass 3 with MatrixBuffer: Vulkan == CPU ref");
        cpuAdapter.EvaluateScatterGather(mbBlk, rCpuMb);
        d3dAdapter.EvaluateScatterGather(mbBlk, rD3dMb);
        vkAdapter.EvaluateScatterGather(mbBlk, rVkMb);
        CHECK(ImagesMatch(outCpuMb, outD3dMb, 1e-4f), "Pass 0+1 with MatrixBuffer: D3D12 == CPU ref");
        CHECK(ImagesMatch(outCpuMb, outVkMb,  1e-4f), "Pass 0+1 with MatrixBuffer: Vulkan == CPU ref");
        ParityMockParams mbParams;
        mbParams.setI32("WarpPulse.Output.Width", static_cast<int32_t>(W));
        mbParams.setI32("WarpPulse.Output.Height", static_cast<int32_t>(H));
        mbParams.setPtr("HudlessColor", &dummyHud);
        mbParams.setPtr("Depth", &dummyDepth);
        mbParams.setPtr("Output", &dummyOut);
        mbParams.setPtr("UIColorAlpha", &dummyUi);
        mbParams.setPtr("NoWarpMask", &dummyMask);
        mbParams.setPtr("WarpPulse.MatrixBuffer", &matBuf);
        mbParams.setI32("WarpPulse.DepthInverted", 1);
        mbParams.setI32("WarpPulse.IsRenderedFrame", 0);
        Image2D<Float4> outLiveCpuMb(W, H), outLiveD3dMb(W, H), outLiveVkMb(W, H);
        WarpPulseResourceBindings rLiveCpuMb{&backbuffer, &hudless, &ui, &depth, &mask, &scatterCpu, &outLiveCpuMb, nullptr, nullptr};
        WarpPulseResourceBindings rLiveD3dMb{&backbuffer, &hudless, &ui, &depth, &mask, nullptr, &outLiveD3dMb, nullptr, nullptr};
        WarpPulseResourceBindings rLiveVkMb{&backbuffer, &hudless, &ui, &depth, &mask, nullptr, &outLiveVkMb, nullptr, nullptr};
        warppulse::wp::FeatureHandle lhCpu = nullptr, lhD3d = nullptr, lhVk = nullptr;
        CHECK(cpuAdapter.Init(0u) == 1u && d3dAdapter.Init(0u) == 1u && vkAdapter.Init(0u) == 1u,
              "Live MatrixBuffer adapters Init succeed");
        CHECK(cpuAdapter.CreateFeature(15u, &mbParams, &lhCpu) == 1u &&
                  d3dAdapter.CreateFeature(15u, &mbParams, &lhD3d) == 1u &&
                  vkAdapter.CreateFeature(15u, &mbParams, &lhVk) == 1u,
              "Live MatrixBuffer adapters CreateFeature succeed");
        const auto* lkCpu = static_cast<const warppulse::wp::FeatureRegistryKey*>(lhCpu);
        const auto* lkD3d = static_cast<const warppulse::wp::FeatureRegistryKey*>(lhD3d);
        const auto* lkVk  = static_cast<const warppulse::wp::FeatureRegistryKey*>(lhVk);
        CHECK(cpuAdapter.EvaluateFeature(nullptr, lkCpu, &mbParams, rLiveCpuMb) == 1u &&
                  d3dAdapter.EvaluateFeature(nullptr, lkD3d, &mbParams, rLiveD3dMb) == 1u &&
                  vkAdapter.EvaluateFeature(nullptr, lkVk, &mbParams, rLiveVkMb) == 1u,
              "Live EvaluateFeature with WarpPulse.MatrixBuffer succeeds on all 3 backends");
        CHECK(ImagesMatch(outLiveCpuMb, outLiveD3dMb, 1e-4f), "Live EvaluateFeature MatrixBuffer: D3D12 == CPU ref");
        CHECK(ImagesMatch(outLiveCpuMb, outLiveVkMb,  1e-4f), "Live EvaluateFeature MatrixBuffer: Vulkan == CPU ref");
        cpuAdapter.ReleaseFeature(lkCpu);
        d3dAdapter.ReleaseFeature(lkD3d);
        vkAdapter.ReleaseFeature(lkVk);
        cpuAdapter.Shutdown();
        d3dAdapter.Shutdown();
        vkAdapter.Shutdown();
    }
    Section("[G9] Live EvaluateFeature native GPU-resident parity (Pass 2, Pass 3, Pass 0+1)");
    {
        CHECK(cpuAdapter.Init(0u) == 1u && d3dAdapter.Init(0u) == 1u && vkAdapter.Init(0u) == 1u,
              "G9 adapters Init succeed");
        warppulse::wp::FeatureHandle nhCpu = nullptr, nhD3d = nullptr, nhVk = nullptr;
        CHECK(cpuAdapter.CreateFeature(15u, &params, &nhCpu) == 1u &&
                  d3dAdapter.CreateFeature(15u, &params, &nhD3d) == 1u &&
                  vkAdapter.CreateFeature(15u, &params, &nhVk) == 1u,
              "G9 adapters CreateFeature succeed");
        const auto* nkCpu = static_cast<const warppulse::wp::FeatureRegistryKey*>(nhCpu);
        const auto* nkD3d = static_cast<const warppulse::wp::FeatureRegistryKey*>(nhD3d);
        const auto* nkVk  = static_cast<const warppulse::wp::FeatureRegistryKey*>(nhVk);
        ID3D12Device* dDev = d3dGpu.device();
        ID3D12CommandQueue* dQ = d3dGpu.commandQueue();
        ComPtr<ID3D12CommandAllocator> dAlloc;
        ComPtr<ID3D12GraphicsCommandList> dCmd;
        ComPtr<ID3D12Resource> dT0, dT1, dT2, dT4, dT5, dS0, dS1, dS2, dS4, dS5, dOutTex, dRbBuf;
        auto dAlignUp = [](UINT v, UINT a) { return (v + a - 1u) & ~(a - 1u); };
        const UINT dOutPitch = dAlignUp(W * 16u, D3D12_TEXTURE_DATA_PITCH_ALIGNMENT);
        bool dSetupOk = false;
        {
            auto createTex = [&](DXGI_FORMAT fmt, D3D12_RESOURCE_FLAGS flags,
                                 D3D12_RESOURCE_STATES state, ComPtr<ID3D12Resource>& out) {
                D3D12_HEAP_PROPERTIES hp{}; hp.Type = D3D12_HEAP_TYPE_DEFAULT;
                D3D12_RESOURCE_DESC d{}; d.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
                d.Width = W; d.Height = H; d.DepthOrArraySize = 1; d.MipLevels = 1;
                d.Format = fmt; d.SampleDesc.Count = 1; d.Flags = flags;
                return SUCCEEDED(dDev->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &d, state, nullptr, IID_PPV_ARGS(&out)));
            };
            auto createBuf = [&](UINT64 size, D3D12_HEAP_TYPE ht, D3D12_RESOURCE_STATES state,
                                 ComPtr<ID3D12Resource>& out) {
                D3D12_HEAP_PROPERTIES hp{}; hp.Type = ht;
                D3D12_RESOURCE_DESC d{}; d.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
                d.Width = size; d.Height = 1; d.DepthOrArraySize = 1; d.MipLevels = 1;
                d.SampleDesc.Count = 1; d.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
                return SUCCEEDED(dDev->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &d, state, nullptr, IID_PPV_ARGS(&out)));
            };
            auto uploadSrv = [&](ID3D12GraphicsCommandList* cl, DXGI_FORMAT fmt, UINT bpp,
                                 const void* src, ComPtr<ID3D12Resource>& tex, ComPtr<ID3D12Resource>& stg) {
                createTex(fmt, D3D12_RESOURCE_FLAG_NONE, D3D12_RESOURCE_STATE_COPY_DEST, tex);
                const UINT rowBytes = W * bpp;
                const UINT pitch = dAlignUp(rowBytes, D3D12_TEXTURE_DATA_PITCH_ALIGNMENT);
                createBuf(static_cast<UINT64>(pitch) * H, D3D12_HEAP_TYPE_UPLOAD,
                          D3D12_RESOURCE_STATE_GENERIC_READ, stg);
                uint8_t* m = nullptr;
                if (SUCCEEDED(stg->Map(0, nullptr, reinterpret_cast<void**>(&m)))) {
                    const auto* sb = static_cast<const uint8_t*>(src);
                    for (uint32_t y = 0; y < H; ++y) {
                        std::memcpy(m + static_cast<size_t>(y) * pitch, sb + static_cast<size_t>(y) * rowBytes, rowBytes);
                    }
                    stg->Unmap(0, nullptr);
                }
                D3D12_TEXTURE_COPY_LOCATION dst{}; dst.pResource = tex.Get(); dst.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
                D3D12_TEXTURE_COPY_LOCATION srcLoc{}; srcLoc.pResource = stg.Get(); srcLoc.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
                srcLoc.PlacedFootprint.Footprint = {fmt, W, H, 1, pitch};
                cl->CopyTextureRegion(&dst, 0, 0, 0, &srcLoc, nullptr);
                D3D12_RESOURCE_BARRIER b{}; b.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
                b.Transition = {tex.Get(), D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES,
                                D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE};
                cl->ResourceBarrier(1, &b);
            };
            if (SUCCEEDED(dDev->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&dAlloc))) &&
                SUCCEEDED(dDev->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, dAlloc.Get(), nullptr, IID_PPV_ARGS(&dCmd)))) {
                uploadSrv(dCmd.Get(), DXGI_FORMAT_R32G32B32A32_FLOAT, 16u, backbuffer.raw().data(), dT0, dS0);
                uploadSrv(dCmd.Get(), DXGI_FORMAT_R32G32B32A32_FLOAT, 16u, hudless.raw().data(),    dT1, dS1);
                uploadSrv(dCmd.Get(), DXGI_FORMAT_R32G32B32A32_FLOAT, 16u, ui.raw().data(),         dT2, dS2);
                uploadSrv(dCmd.Get(), DXGI_FORMAT_R32_FLOAT,           4u, depth.raw().data(),      dT4, dS4);
                uploadSrv(dCmd.Get(), DXGI_FORMAT_R8_UINT,             1u, mask.raw().data(),       dT5, dS5);
                createTex(DXGI_FORMAT_R32G32B32A32_FLOAT, D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS,
                          D3D12_RESOURCE_STATE_UNORDERED_ACCESS, dOutTex);
                createBuf(static_cast<UINT64>(dOutPitch) * H, D3D12_HEAP_TYPE_READBACK,
                          D3D12_RESOURCE_STATE_COPY_DEST, dRbBuf);
                if (SUCCEEDED(dCmd->Close())) {
                    ID3D12CommandList* lists[1] = {dCmd.Get()};
                    dQ->ExecuteCommandLists(1, lists);
                    dSetupOk = d3dGpu.WaitForGpu();
                }
            }
        }
        CHECK(dSetupOk, "G9 D3D12 GPU-resident resource upload succeeded");
        auto runG9Mode = [&](const char* label, int isRendered, float* w2vMat, float eps) {
            params.setPtr("WarpPulse.WorldToViewMatrix", w2vMat);
            params.setI32("WarpPulse.IsRenderedFrame", isRendered);
            Image2D<Float4> g9Cpu(W, H), g9D3d(W, H), g9Vk(W, H);
            WarpPulseResourceBindings rCpu9{&backbuffer, &hudless, &ui, &depth, &mask, &scatterCpu, &g9Cpu};
            CHECK(cpuAdapter.EvaluateFeature(nullptr, nkCpu, &params, rCpu9) == 1u, label);
            bool dOk = false;
            if (dSetupOk && SUCCEEDED(dAlloc->Reset()) && SUCCEEDED(dCmd->Reset(dAlloc.Get(), nullptr))) {
                D3D12NativeResourceBindings nr{};
                nr.backbuffer = dT0.Get(); nr.hudless = dT1.Get(); nr.ui = dT2.Get();
                nr.depth = dT4.Get(); nr.noWarpMask = dT5.Get(); nr.output = dOutTex.Get();
                nr.scatterW = W; nr.scatterH = H;
                const uint32_t rc = d3dAdapter.EvaluateFeature(dCmd.Get(), nkD3d, &params, nr);
                D3D12_RESOURCE_BARRIER ob{}; ob.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
                ob.Transition = {dOutTex.Get(), D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES,
                                 D3D12_RESOURCE_STATE_UNORDERED_ACCESS, D3D12_RESOURCE_STATE_COPY_SOURCE};
                dCmd->ResourceBarrier(1, &ob);
                D3D12_TEXTURE_COPY_LOCATION sc{}; sc.pResource = dOutTex.Get(); sc.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
                D3D12_TEXTURE_COPY_LOCATION dc{}; dc.pResource = dRbBuf.Get(); dc.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
                dc.PlacedFootprint.Footprint = {DXGI_FORMAT_R32G32B32A32_FLOAT, W, H, 1, dOutPitch};
                dCmd->CopyTextureRegion(&dc, 0, 0, 0, &sc, nullptr);
                D3D12_RESOURCE_BARRIER restore{}; restore.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
                restore.Transition = {dOutTex.Get(), D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES,
                                      D3D12_RESOURCE_STATE_COPY_SOURCE, D3D12_RESOURCE_STATE_UNORDERED_ACCESS};
                dCmd->ResourceBarrier(1, &restore);
                if (rc == 1u && SUCCEEDED(dCmd->Close())) {
                    ID3D12CommandList* lists[1] = {dCmd.Get()};
                    dQ->ExecuteCommandLists(1, lists);
                    dOk = d3dGpu.WaitForGpu();
                    if (dOk) {
                        uint8_t* m = nullptr;
                        D3D12_RANGE rr{0, static_cast<SIZE_T>(dOutPitch) * H};
                        if (SUCCEEDED(dRbBuf->Map(0, &rr, reinterpret_cast<void**>(&m)))) {
                            for (uint32_t y = 0; y < H; ++y) {
                                const auto* row = reinterpret_cast<const Float4*>(m + static_cast<size_t>(y) * dOutPitch);
                                for (uint32_t x = 0; x < W; ++x) g9D3d.at(x, y) = row[x];
                            }
                            D3D12_RANGE wr{0, 0};
                            dRbBuf->Unmap(0, &wr);
                        }
                    }
                }
            }
            bool vOk = false;
            {
                VkPhysicalDevice pd = vkGpu.physicalDevice();
                VkDevice dev = vkGpu.device();
                auto findMem = [&](uint32_t filter, VkMemoryPropertyFlags props) -> uint32_t {
                    VkPhysicalDeviceMemoryProperties mp{};
                    vkGetPhysicalDeviceMemoryProperties(pd, &mp);
                    for (uint32_t i = 0; i < mp.memoryTypeCount; ++i) {
                        if ((filter & (1u << i)) != 0u && (mp.memoryTypes[i].propertyFlags & props) == props) return i;
                    }
                    return UINT32_MAX;
                };
                auto createBuf = [&](VkDeviceSize sz, VkBufferUsageFlags usage, VkMemoryPropertyFlags mp,
                                     VkBuffer& b, VkDeviceMemory& m) {
                    VkBufferCreateInfo bi{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, nullptr, 0, sz, usage, VK_SHARING_MODE_EXCLUSIVE, 0, nullptr};
                    if (vkCreateBuffer(dev, &bi, nullptr, &b) != VK_SUCCESS) return false;
                    VkMemoryRequirements mr{}; vkGetBufferMemoryRequirements(dev, b, &mr);
                    const uint32_t mt = findMem(mr.memoryTypeBits, mp);
                    if (mt == UINT32_MAX) return false;
                    VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, nullptr, mr.size, mt};
                    if (vkAllocateMemory(dev, &ai, nullptr, &m) != VK_SUCCESS) return false;
                    vkBindBufferMemory(dev, b, m, 0);
                    return true;
                };
                struct VkImg {
                    VkImage img = VK_NULL_HANDLE; VkDeviceMemory mem = VK_NULL_HANDLE; VkImageView view = VK_NULL_HANDLE;
                    VkBuffer stg = VK_NULL_HANDLE; VkDeviceMemory stgMem = VK_NULL_HANDLE;
                };
                auto createImg = [&](VkFormat fmt, VkImageUsageFlags usage, VkImg& o) {
                    VkImageCreateInfo ii{}; ii.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
                    ii.imageType = VK_IMAGE_TYPE_2D; ii.format = fmt; ii.extent = {W, H, 1u};
                    ii.mipLevels = 1; ii.arrayLayers = 1; ii.samples = VK_SAMPLE_COUNT_1_BIT;
                    ii.tiling = VK_IMAGE_TILING_OPTIMAL; ii.usage = usage; ii.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
                    if (vkCreateImage(dev, &ii, nullptr, &o.img) != VK_SUCCESS) return false;
                    VkMemoryRequirements mr{}; vkGetImageMemoryRequirements(dev, o.img, &mr);
                    const uint32_t mt = findMem(mr.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
                    if (mt == UINT32_MAX) return false;
                    VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, nullptr, mr.size, mt};
                    if (vkAllocateMemory(dev, &ai, nullptr, &o.mem) != VK_SUCCESS) return false;
                    vkBindImageMemory(dev, o.img, o.mem, 0);
                    VkImageViewCreateInfo vi{}; vi.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
                    vi.image = o.img; vi.viewType = VK_IMAGE_VIEW_TYPE_2D; vi.format = fmt;
                    vi.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
                    return vkCreateImageView(dev, &vi, nullptr, &o.view) == VK_SUCCESS;
                };
                auto barrier = [&](VkCommandBuffer cb, VkImage img, VkImageLayout ol, VkImageLayout nl,
                                   VkAccessFlags sa, VkAccessFlags da, VkPipelineStageFlags ss, VkPipelineStageFlags ds) {
                    VkImageMemoryBarrier b{}; b.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
                    b.oldLayout = ol; b.newLayout = nl; b.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
                    b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED; b.image = img;
                    b.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
                    b.srcAccessMask = sa; b.dstAccessMask = da;
                    vkCmdPipelineBarrier(cb, ss, ds, 0, 0, nullptr, 0, nullptr, 1, &b);
                };
                auto uploadSrv = [&](VkCommandBuffer cb, VkFormat fmt, uint32_t bpp, const void* src, VkImg& o) {
                    const VkDeviceSize bytes = static_cast<VkDeviceSize>(W) * H * bpp;
                    createBuf(bytes, VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                              VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, o.stg, o.stgMem);
                    void* p = nullptr;
                    if (vkMapMemory(dev, o.stgMem, 0, bytes, 0, &p) == VK_SUCCESS) {
                        std::memcpy(p, src, static_cast<size_t>(bytes));
                        vkUnmapMemory(dev, o.stgMem);
                    }
                    createImg(fmt, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, o);
                    barrier(cb, o.img, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                            0, VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);
                    VkBufferImageCopy r{}; r.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}; r.imageExtent = {W, H, 1u};
                    vkCmdCopyBufferToImage(cb, o.stg, o.img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &r);
                    barrier(cb, o.img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                            VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT,
                            VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
                };
                VkCommandPool pool = VK_NULL_HANDLE;
                VkCommandPoolCreateInfo cpci{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO, nullptr,
                                             VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT, vkGpu.computeQueueFamily()};
                if (vkCreateCommandPool(dev, &cpci, nullptr, &pool) == VK_SUCCESS) {
                    VkCommandBuffer cmd = VK_NULL_HANDLE;
                    VkCommandBufferAllocateInfo cbai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, nullptr, pool,
                                                     VK_COMMAND_BUFFER_LEVEL_PRIMARY, 1};
                    vkAllocateCommandBuffers(dev, &cbai, &cmd);
                    VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO, nullptr,
                                                VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT, nullptr};
                    vkBeginCommandBuffer(cmd, &bi);
                    VkImg imgs[5]{}, outImg{};
                    uploadSrv(cmd, VK_FORMAT_R32G32B32A32_SFLOAT, 16u, backbuffer.raw().data(), imgs[0]);
                    uploadSrv(cmd, VK_FORMAT_R32G32B32A32_SFLOAT, 16u, hudless.raw().data(),    imgs[1]);
                    uploadSrv(cmd, VK_FORMAT_R32G32B32A32_SFLOAT, 16u, ui.raw().data(),         imgs[2]);
                    uploadSrv(cmd, VK_FORMAT_R32_SFLOAT,           4u, depth.raw().data(),      imgs[3]);
                    uploadSrv(cmd, VK_FORMAT_R8_UINT,              1u, mask.raw().data(),       imgs[4]);
                    createImg(VK_FORMAT_R32G32B32A32_SFLOAT, VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT, outImg);
                    barrier(cmd, outImg.img, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_GENERAL,
                            0, VK_ACCESS_SHADER_WRITE_BIT, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
                    VulkanNativeResourceBindings nr{};
                    nr.backbufferView = imgs[0].view; nr.hudlessView = imgs[1].view; nr.uiView = imgs[2].view;
                    nr.depthView = imgs[3].view; nr.noWarpMaskView = imgs[4].view; nr.outputView = outImg.view;
                    nr.scatterW = W; nr.scatterH = H;
                    const uint32_t rc = vkAdapter.EvaluateFeature(cmd, nkVk, &params, nr);
                    VkBuffer rbBuf = VK_NULL_HANDLE; VkDeviceMemory rbMem = VK_NULL_HANDLE;
                    const VkDeviceSize rbBytes = static_cast<VkDeviceSize>(W) * H * 16u;
                    createBuf(rbBytes, VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                              VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, rbBuf, rbMem);
                    barrier(cmd, outImg.img, VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                            VK_ACCESS_SHADER_WRITE_BIT, VK_ACCESS_TRANSFER_READ_BIT,
                            VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);
                    VkBufferImageCopy r{}; r.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}; r.imageExtent = {W, H, 1u};
                    vkCmdCopyImageToBuffer(cmd, outImg.img, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, rbBuf, 1, &r);
                    vkEndCommandBuffer(cmd);
                    vOk = (rc == 1u) && vkGpu.SubmitAndWait(cmd);
                    if (vOk) {
                        void* p = nullptr;
                        if (vkMapMemory(dev, rbMem, 0, rbBytes, 0, &p) == VK_SUCCESS) {
                            const auto* px = static_cast<const Float4*>(p);
                            for (uint32_t y = 0; y < H; ++y) {
                                for (uint32_t x = 0; x < W; ++x) g9Vk.at(x, y) = px[static_cast<size_t>(y) * W + x];
                            }
                            vkUnmapMemory(dev, rbMem);
                        }
                    }
                    if (rbBuf) vkDestroyBuffer(dev, rbBuf, nullptr);
                    if (rbMem) vkFreeMemory(dev, rbMem, nullptr);
                    auto destroyVkImg = [&](VkImg& o) {
                        if (o.view) vkDestroyImageView(dev, o.view, nullptr);
                        if (o.img) vkDestroyImage(dev, o.img, nullptr);
                        if (o.mem) vkFreeMemory(dev, o.mem, nullptr);
                        if (o.stg) vkDestroyBuffer(dev, o.stg, nullptr);
                        if (o.stgMem) vkFreeMemory(dev, o.stgMem, nullptr);
                    };
                    for (int i = 0; i < 5; ++i) destroyVkImg(imgs[i]);
                    destroyVkImg(outImg);
                    vkDestroyCommandPool(dev, pool, nullptr);
                }
            }
            CHECK(dOk && vOk, label);
            CHECK(ImagesMatch(g9D3d, g9Vk, 1e-4f), "G9 native D3D12 == Vulkan (eps=1e-4)");
            CHECK(ImagesMatch(g9Cpu, g9D3d, eps) && ImagesMatch(g9Cpu, g9Vk, eps),
                  "G9 native EvaluateFeature matches CPU ref");
        };
        runG9Mode("G9 native EvaluateFeature Pass 2", 1, idMat, 1e-4f);
        runG9Mode("G9 native EvaluateFeature Pass 3 (<2 deg)", 0, yaw1Deg, 1e-4f);
        runG9Mode("G9 native EvaluateFeature Pass 0+1 (>5 deg)", 0, yaw10Deg, 0.1f);
        cpuAdapter.ReleaseFeature(nkCpu);
        d3dAdapter.ReleaseFeature(nkD3d);
        vkAdapter.ReleaseFeature(nkVk);
        cpuAdapter.Shutdown();
        d3dAdapter.Shutdown();
        vkAdapter.Shutdown();
    }
    Section("[G10] Edge-case 3-way GPU parity matrix");
    {
        constexpr uint32_t BW = 24u, BH = 20u;
        Image2D<Float4> sHud(BW, BH), sBb(BW, BH, Float4{0.8f, 0.2f, 0.1f, 1.0f}), sUi(BW, BH, Float4{0, 0, 0, 0});
        Image2D<float> sDepth(BW, BH, 0.5f);
        Image2D<uint8_t> sMask(BW, BH, 0u);
        Image2D<Float2> sMv(BW, BH, Float2{0.0f, 0.0f});
        for (uint32_t y = 0; y < BH; ++y) {
            for (uint32_t x = 0; x < BW; ++x) {
                sHud.at(x, y) = Float4{static_cast<float>(x) / 23.0f, static_cast<float>(y) / 19.0f, 0.4f, 0.85f};
                sDepth.at(x, y) = 0.2f + 0.6f * (static_cast<float>(x) / 23.0f);
            }
        }
        sUi.at(3, 3) = Float4{0.0f, 1.0f, 0.5f, 0.5f};
        sMask.at(4, 4) = 1u;
        auto subBlk = MakeBlock(16u, 14u);
        const int32_t oSr[4] = {3, 2, 16, 14};
        const int32_t hSr[4] = {2, 1, 16, 14};
        const int32_t dSr[4] = {4, 3, 16, 14};
        const int32_t mSr[4] = {1, 2, 16, 14};
        const int32_t nSr[4] = {2, 2, 16, 14};
        const int32_t uSr[4] = {1, 1, 16, 14};
        std::memcpy(subBlk.outputSubrect, oSr, sizeof(oSr));
        std::memcpy(subBlk.hudlessSubrect, hSr, sizeof(hSr));
        std::memcpy(subBlk.depthSubrect, dSr, sizeof(dSr));
        std::memcpy(subBlk.mvSubrect, mSr, sizeof(mSr));
        std::memcpy(subBlk.noWarpSubrect, nSr, sizeof(nSr));
        std::memcpy(subBlk.uiSubrect, uSr, sizeof(uSr));
        Image2D<ScatterEntry> sScat(16u, 14u);
        Image2D<Float4> sOutC(BW, BH, Float4{0, 0, 0, 0}), sOutD(BW, BH, Float4{0, 0, 0, 0}), sOutV(BW, BH, Float4{0, 0, 0, 0});
        WarpPulseResourceBindings rsC{&sBb, &sHud, &sUi, &sDepth, &sMask, &sScat, &sOutC, &sMv, nullptr};
        WarpPulseResourceBindings rsD{&sBb, &sHud, &sUi, &sDepth, &sMask, nullptr, &sOutD, &sMv, nullptr};
        WarpPulseResourceBindings rsV{&sBb, &sHud, &sUi, &sDepth, &sMask, nullptr, &sOutV, &sMv, nullptr};
        auto checkSubrectMatch = [&](const Image2D<Float4>& a, const Image2D<Float4>& b) {
            for (int y = oSr[1]; y < oSr[1] + oSr[3]; ++y) {
                for (int x = oSr[0]; x < oSr[0] + oSr[2]; ++x) {
                    const auto& pa = a.at(static_cast<uint32_t>(x), static_cast<uint32_t>(y));
                    const auto& pb = b.at(static_cast<uint32_t>(x), static_cast<uint32_t>(y));
                    if (std::fabs(pa.r - pb.r) > 1e-4f || std::fabs(pa.g - pb.g) > 1e-4f ||
                        std::fabs(pa.b - pb.b) > 1e-4f || std::fabs(pa.a - pb.a) > 1e-4f) {
                        return false;
                    }
                }
            }
            return true;
        };
        cpuAdapter.EvaluatePassthrough(subBlk, rsC);
        d3dAdapter.EvaluatePassthrough(subBlk, rsD);
        vkAdapter.EvaluatePassthrough(subBlk, rsV);
        CHECK(checkSubrectMatch(sOutC, sOutD) && checkSubrectMatch(sOutC, sOutV),
              "G10 non-zero subrects Pass 2: CPU == D3D12 == Vulkan");
        MakeYaw(0.01745329f, subBlk.camRelMatrixA);
        cpuAdapter.EvaluateFastPromote(subBlk, rsC);
        d3dAdapter.EvaluateFastPromote(subBlk, rsD);
        vkAdapter.EvaluateFastPromote(subBlk, rsV);
        CHECK(checkSubrectMatch(sOutC, sOutD) && checkSubrectMatch(sOutC, sOutV),
              "G10 non-zero subrects Pass 3: CPU == D3D12 == Vulkan");
        const struct { uint32_t w, h; const char* label; } kOddRes[] = {
            {127u, 73u, "127x73"},
            {1366u, 768u, "1366x768"},
        };
        for (const auto& r : kOddRes) {
            Image2D<Float4> oHud(r.w, r.h, Float4{0.2f, 0.4f, 0.6f, 1.0f});
            Image2D<Float4> oUi(r.w, r.h, Float4{0.0f, 0.0f, 0.0f, 0.0f});
            Image2D<float> oDep(r.w, r.h, 0.5f);
            Image2D<uint8_t> oMask(r.w, r.h, 0u);
            oHud.at(r.w - 1u, r.h - 1u) = Float4{1.0f, 0.0f, 0.0f, 1.0f};
            Image2D<ScatterEntry> oScat(r.w, r.h);
            Image2D<Float4> oC(r.w, r.h), oD(r.w, r.h), oV(r.w, r.h);
            auto oBlk = MakeBlock(r.w, r.h);
            WarpPulseResourceBindings roC{nullptr, &oHud, &oUi, &oDep, &oMask, &oScat, &oC};
            WarpPulseResourceBindings roD{nullptr, &oHud, &oUi, &oDep, &oMask, nullptr, &oD};
            WarpPulseResourceBindings roV{nullptr, &oHud, &oUi, &oDep, &oMask, nullptr, &oV};
            cpuAdapter.EvaluatePassthrough(oBlk, roC);
            d3dAdapter.EvaluatePassthrough(oBlk, roD);
            vkAdapter.EvaluatePassthrough(oBlk, roV);
            CHECK(ImagesMatch(oC, oD, 1e-4f) && ImagesMatch(oC, oV, 1e-4f),
                  (std::string("G10 odd res ") + r.label + " Pass 2: CPU == D3D12 == Vulkan").c_str());
            cpuAdapter.EvaluateFastPromote(oBlk, roC);
            d3dAdapter.EvaluateFastPromote(oBlk, roD);
            vkAdapter.EvaluateFastPromote(oBlk, roV);
            CHECK(ImagesMatch(oC, oD, 1e-4f) && ImagesMatch(oC, oV, 1e-4f),
                  (std::string("G10 odd res ") + r.label + " Pass 3: CPU == D3D12 == Vulkan").c_str());
        }
        {
            Image2D<Float4> zHud(W, H, Float4{0.1f, 0.1f, 0.9f, 1.0f});
            Image2D<float> zDep(W, H, 0.9f);
            zHud.at(6, 8) = Float4{1.0f, 0.0f, 0.0f, 1.0f};
            zDep.at(6, 8) = 0.1f;
            Image2D<Float4> zC(W, H), zD(W, H), zV(W, H);
            auto zBlk = MakeBlock(W, H);
            zBlk.flag3D0 = false;
            SetIdentity(zBlk.camRelMatrixB);
            WarpPulseResourceBindings rzC{&backbuffer, &zHud, &ui, &zDep, &mask, &scatterCpu, &zC};
            WarpPulseResourceBindings rzD{&backbuffer, &zHud, &ui, &zDep, &mask, nullptr, &zD};
            WarpPulseResourceBindings rzV{&backbuffer, &zHud, &ui, &zDep, &mask, nullptr, &zV};
            cpuAdapter.EvaluateScatterGather(zBlk, rzC);
            d3dAdapter.EvaluateScatterGather(zBlk, rzD);
            vkAdapter.EvaluateScatterGather(zBlk, rzV);
            CHECK(ImagesMatch(zC, zD, 1e-4f) && ImagesMatch(zC, zV, 1e-4f),
                  "G10 Standard-Z Pass 0+1: CPU == D3D12 == Vulkan");
        }
        {
            Image2D<Float4> pmUi(W, H, Float4{0.25f, 0.0f, 0.0f, 0.5f});
            Image2D<Float4> pC(W, H), pD(W, H), pV(W, H);
            auto pBlk = MakeBlock(W, H);
            pBlk.flag3E6 = 1u;
            WarpPulseResourceBindings rpC{&backbuffer, &hudless, &pmUi, &depth, &mask, &scatterCpu, &pC};
            WarpPulseResourceBindings rpD{&backbuffer, &hudless, &pmUi, &depth, &mask, nullptr, &pD};
            WarpPulseResourceBindings rpV{&backbuffer, &hudless, &pmUi, &depth, &mask, nullptr, &pV};
            cpuAdapter.EvaluatePassthrough(pBlk, rpC);
            d3dAdapter.EvaluatePassthrough(pBlk, rpD);
            vkAdapter.EvaluatePassthrough(pBlk, rpV);
            CHECK(ImagesMatch(pC, pD, 1e-4f) && ImagesMatch(pC, pV, 1e-4f),
                  "G10 premultiplied UI Pass 2: CPU == D3D12 == Vulkan");
            cpuAdapter.EvaluateFastPromote(pBlk, rpC);
            d3dAdapter.EvaluateFastPromote(pBlk, rpD);
            vkAdapter.EvaluateFastPromote(pBlk, rpV);
            CHECK(ImagesMatch(pC, pD, 1e-4f) && ImagesMatch(pC, pV, 1e-4f),
                  "G10 premultiplied UI Pass 3: CPU == D3D12 == Vulkan");
            cpuAdapter.EvaluateScatterGather(pBlk, rpC);
            d3dAdapter.EvaluateScatterGather(pBlk, rpD);
            vkAdapter.EvaluateScatterGather(pBlk, rpV);
            CHECK(ImagesMatch(pC, pD, 1e-4f) && ImagesMatch(pC, pV, 1e-4f),
                  "G10 premultiplied UI Pass 0+1: CPU == D3D12 == Vulkan");
        }
    }
    CHECK(d3dGpu.debugErrorCount() == 0u, "D3D12 debug layer reported 0 errors");
    std::printf("\n================================================================\n");
    std::printf("%d checks, %d failures\n", g_checks, g_failures);
    if (g_failures == 0) {
        std::printf("ALL TESTS PASSED\n");
    } else {
        std::printf("FAILURES PRESENT\n");
    }
    std::printf("================================================================\n");
    return g_failures == 0 ? 0 : 1;
}
