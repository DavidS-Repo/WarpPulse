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
#include <dxgi1_4.h>
#include <wrl/client.h>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <unordered_map>
#include <vector>
#include "warppulse_backend_d3d11.h"
#include "warppulse_exports.h"
#include "warppulse_runtime_adapter.h"
namespace warppulse::wp {
uint32_t gInstanceCounter = 0x6000u;
}
using Microsoft::WRL::ComPtr;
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
struct MockNgxParams final : public warppulse::wp::WPParameter {
    std::unordered_map<std::string, int32_t>  i32;
    std::unordered_map<std::string, uint64_t> u64;
    std::unordered_map<std::string, float>    f32;
    std::unordered_map<std::string, void*>    ptr;
    int32_t GetByName(const char* name, void* outValue) override {
        if (!name || !outValue) return 0;
        if (auto it = i32.find(name); it != i32.end()) {
            std::memcpy(outValue, &it->second, sizeof(int32_t));
            return 1;
        }
        if (auto it = u64.find(name); it != u64.end()) {
            std::memcpy(outValue, &it->second, sizeof(uint64_t));
            return 1;
        }
        if (auto it = f32.find(name); it != f32.end()) {
            std::memcpy(outValue, &it->second, sizeof(float));
            return 1;
        }
        if (auto it = ptr.find(name); it != ptr.end()) {
            std::memcpy(outValue, &it->second, sizeof(void*));
            return 1;
        }
        return 0;
    }
};
void SetIdentity(float m[16]) {
    for (int i = 0; i < 16; ++i) m[i] = (i % 5 == 0) ? 1.0f : 0.0f;
}
void MakeYaw(float yawRad, float m[16]) {
    SetIdentity(m);
    const float c = std::cos(yawRad), s = std::sin(yawRad);
    m[0] = c;  m[2] = s;
    m[8] = -s; m[10] = c;
}
warppulse::wrapper::WarpPulseGpuConstants MakeConstants(uint32_t w, uint32_t h, float yawRad) {
    warppulse::wrapper::WarpPulseGpuConstants c{};
    c.outAndDepthDim[0] = w;
    c.outAndDepthDim[1] = h;
    c.outAndDepthDim[2] = w;
    c.outAndDepthDim[3] = h;
    const int32_t sr[4] = {0, 0, static_cast<int32_t>(w), static_cast<int32_t>(h)};
    std::memcpy(c.outputSubrect, sr, sizeof(sr));
    std::memcpy(c.backbufferSubrect, sr, sizeof(sr));
    std::memcpy(c.hudlessSubrect, sr, sizeof(sr));
    std::memcpy(c.uiSubrect, sr, sizeof(sr));
    std::memcpy(c.depthSubrect, sr, sizeof(sr));
    std::memcpy(c.mvSubrect, sr, sizeof(sr));
    std::memcpy(c.noWarpSubrect, sr, sizeof(sr));
    const float radiusR = 3.0f;
    uint32_t rBits = 0u;
    std::memcpy(&rBits, &radiusR, sizeof(rBits));
    c.seedRadiusFrame[0] = 257u;
    c.seedRadiusFrame[1] = rBits;
    c.seedRadiusFrame[2] = 1u;
    c.boolFlags[0] = 1u;
    c.extentPad[0] = w;
    c.extentPad[1] = h;
    MakeYaw(yawRad * 0.25f, c.camRelMatrixA);
    MakeYaw(yawRad, c.camRelMatrixB);
    return c;
}
float MaxAbsDiff(const warppulse::warp_ref::Image2D<warppulse::warp_ref::Float4>& a,
                 const std::vector<float>& bRgba,
                 uint32_t w, uint32_t h) {
    float maxDiff = 0.0f;
    for (uint32_t y = 0; y < h; ++y) {
        for (uint32_t x = 0; x < w; ++x) {
            const auto pa = a.at(x, y);
            const size_t idx = (static_cast<size_t>(y) * w + x) * 4u;
            maxDiff = std::max(maxDiff, std::fabs(pa.r - bRgba[idx + 0u]));
            maxDiff = std::max(maxDiff, std::fabs(pa.g - bRgba[idx + 1u]));
            maxDiff = std::max(maxDiff, std::fabs(pa.b - bRgba[idx + 2u]));
            maxDiff = std::max(maxDiff, std::fabs(pa.a - bRgba[idx + 3u]));
        }
    }
    return maxDiff;
}
bool CreateD3D12Tex2D(ID3D12Device* dev, uint32_t w, uint32_t h,
                      DXGI_FORMAT fmt, D3D12_RESOURCE_FLAGS flags,
                      D3D12_RESOURCE_STATES initialState,
                      ComPtr<ID3D12Resource>& out) {
    D3D12_HEAP_PROPERTIES hp{};
    hp.Type = D3D12_HEAP_TYPE_DEFAULT;
    D3D12_RESOURCE_DESC d{};
    d.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
    d.Width = w;
    d.Height = h;
    d.DepthOrArraySize = 1;
    d.MipLevels = 1;
    d.Format = fmt;
    d.SampleDesc.Count = 1;
    d.Flags = flags;
    return SUCCEEDED(dev->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &d,
                                                  initialState, nullptr, IID_PPV_ARGS(&out)));
}
void RunDirectInteropParityTests() {
    using namespace warppulse::wrapper;
    using namespace warppulse::warp_ref;
    D3D11On12WarpPulseBackend d3d11(WARPPULSE_SHADER_DIR);
    CHECK(d3d11.isAvailable(), "D3D11On12WarpPulseBackend is available");
    if (!d3d11.isAvailable()) {
        std::printf("  lastError: %s\n", d3d11.lastError().c_str());
        return;
    }
    std::printf("  Adapter: %s (RDNA4=%s)\n", d3d11.adapterName().c_str(), d3d11.isRdna4() ? "true" : "false");
    CHECK(d3d11.d3d11Device() != nullptr, "d3d11Device() non-null");
    CHECK(d3d11.d3d11Context() != nullptr, "d3d11Context() non-null");
    CHECK(d3d11.d3d11On12Device() != nullptr, "d3d11On12Device() non-null");
    CHECK(d3d11.d3d12Backend() != nullptr, "d3d12Backend() non-null");
    constexpr uint32_t kW = 128u;
    constexpr uint32_t kH = 72u;
    Image2D<Float4> cpuHudless(kW, kH);
    Image2D<float>  cpuDepth(kW, kH);
    std::vector<float> hudlessRgba(kW * kH * 4u, 0.0f);
    std::vector<float> depthR32(kW * kH, 0.0f);
    for (uint32_t y = 0; y < kH; ++y) {
        for (uint32_t x = 0; x < kW; ++x) {
            const float u = static_cast<float>(x) / static_cast<float>(kW);
            const float v = static_cast<float>(y) / static_cast<float>(kH);
            const Float4 c{u, v, 0.5f * (u + v), 1.0f};
            const float d = 0.25f + 0.5f * v;
            cpuHudless.at(x, y) = c;
            cpuDepth.at(x, y) = d;
            const size_t idx = (static_cast<size_t>(y) * kW + x) * 4u;
            hudlessRgba[idx + 0u] = c.r;
            hudlessRgba[idx + 1u] = c.g;
            hudlessRgba[idx + 2u] = c.b;
            hudlessRgba[idx + 3u] = c.a;
            depthR32[static_cast<size_t>(y) * kW + x] = d;
        }
    }
    ID3D12Device* dev12 = d3d11.d3d12Backend()->device();
    ComPtr<ID3D12Resource> d12Hudless, d12Depth, d12Out;
    CHECK(CreateD3D12Tex2D(dev12, kW, kH, DXGI_FORMAT_R32G32B32A32_FLOAT,
                           D3D12_RESOURCE_FLAG_NONE, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE, d12Hudless),
          "Create D3D12 hudless texture");
    CHECK(CreateD3D12Tex2D(dev12, kW, kH, DXGI_FORMAT_R32_FLOAT,
                           D3D12_RESOURCE_FLAG_NONE, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE, d12Depth),
          "Create D3D12 depth texture");
    CHECK(CreateD3D12Tex2D(dev12, kW, kH, DXGI_FORMAT_R32G32B32A32_FLOAT,
                           D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS, D3D12_RESOURCE_STATE_UNORDERED_ACCESS, d12Out),
          "Create D3D12 output texture");
    ComPtr<ID3D11Resource> wHudless, wDepth, wOut;
    CHECK(d3d11.WrapD3D12Resource(d12Hudless.Get(), D3D11_BIND_SHADER_RESOURCE,
                                  D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE,
                                  D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE, &wHudless),
          "Wrap hudless for D3D11");
    CHECK(d3d11.WrapD3D12Resource(d12Depth.Get(), D3D11_BIND_SHADER_RESOURCE,
                                  D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE,
                                  D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE, &wDepth),
          "Wrap depth for D3D11");
    CHECK(d3d11.WrapD3D12Resource(d12Out.Get(), D3D11_BIND_UNORDERED_ACCESS,
                                  D3D12_RESOURCE_STATE_UNORDERED_ACCESS,
                                  D3D12_RESOURCE_STATE_UNORDERED_ACCESS, &wOut),
          "Wrap output for D3D11");
    d3d11.d3d11Context()->UpdateSubresource(wHudless.Get(), 0u, nullptr,
                                             hudlessRgba.data(), kW * sizeof(float) * 4u, 0u);
    d3d11.d3d11Context()->UpdateSubresource(wDepth.Get(), 0u, nullptr,
                                             depthR32.data(), kW * sizeof(float), 0u);
    ID3D11Resource* allWrapped[3] = { wHudless.Get(), wDepth.Get(), wOut.Get() };
    d3d11.ReleaseWrappedAndFlush(allWrapped, 3u);
    D3D11_TEXTURE2D_DESC sd{};
    sd.Width = kW;
    sd.Height = kH;
    sd.MipLevels = 1u;
    sd.ArraySize = 1u;
    sd.Format = DXGI_FORMAT_R32G32B32A32_FLOAT;
    sd.SampleDesc.Count = 1u;
    sd.Usage = D3D11_USAGE_STAGING;
    sd.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    ComPtr<ID3D11Texture2D> stagingTex;
    CHECK(SUCCEEDED(d3d11.d3d11Device()->CreateTexture2D(&sd, nullptr, &stagingTex)),
          "Create D3D11 staging readback texture");
    auto readbackOutput = [&](std::vector<float>& dst) -> bool {
        dst.assign(kW * kH * 4u, 0.0f);
        ID3D11Resource* outArr[1] = { wOut.Get() };
        d3d11.AcquireWrapped(outArr, 1u);
        d3d11.d3d11Context()->CopyResource(stagingTex.Get(), wOut.Get());
        D3D11_MAPPED_SUBRESOURCE mapped{};
        const HRESULT hr = d3d11.d3d11Context()->Map(stagingTex.Get(), 0u, D3D11_MAP_READ, 0u, &mapped);
        if (FAILED(hr)) {
            d3d11.ReleaseWrappedAndFlush(outArr, 1u);
            return false;
        }
        for (uint32_t y = 0; y < kH; ++y) {
            const auto* srcRow = reinterpret_cast<const uint8_t*>(mapped.pData) + static_cast<size_t>(y) * mapped.RowPitch;
            std::memcpy(dst.data() + static_cast<size_t>(y) * kW * 4u, srcRow, kW * sizeof(float) * 4u);
        }
        d3d11.d3d11Context()->Unmap(stagingTex.Get(), 0u);
        d3d11.ReleaseWrappedAndFlush(outArr, 1u);
        return true;
    };
    const auto constants = MakeConstants(kW, kH, 0.14f);
    const auto scatterGrid = ComputeScatterGrid(kW, kH);
    const auto outGrid = ComputeOutputGrid(kW, kH);
    D3D12NativeResourceBindings natRes{};
    natRes.hudless = d12Hudless.Get();
    natRes.depth = d12Depth.Get();
    natRes.output = d12Out.Get();
    natRes.scatterW = kW;
    natRes.scatterH = kH;
    CpuRefWarpPulseBackend cpuRef;
    Image2D<ScatterEntry> cpuScatter(kW, kH);
    Image2D<Float4> cpuOut(kW, kH);
    WarpPulseResourceBindings cpuRes{};
    cpuRes.hudless = &cpuHudless;
    cpuRes.depth = &cpuDepth;
    cpuRes.scatterBuf = &cpuScatter;
    cpuRes.output = &cpuOut;
    std::vector<float> gpuOut;
    cpuRef.Dispatch(WarpPass::Pass2_PassthroughComposite, outGrid, constants, cpuRes);
    CHECK(d3d11.ExecuteNativePass(WarpPass::Pass2_PassthroughComposite, outGrid, constants, natRes),
          "D3D11-on-12 Pass 2 executed");
    CHECK(readbackOutput(gpuOut) && MaxAbsDiff(cpuOut, gpuOut, kW, kH) <= 1e-4f,
          "D3D11-on-12 Pass 2 matches CpuRef within 1e-4f");
    cpuRef.Dispatch(WarpPass::Pass3_FastSingleGather, outGrid, constants, cpuRes);
    CHECK(d3d11.ExecuteNativePass(WarpPass::Pass3_FastSingleGather, outGrid, constants, natRes),
          "D3D11-on-12 Pass 3 executed");
    const bool p3ReadOk = readbackOutput(gpuOut);
    const float p3Diff = p3ReadOk ? MaxAbsDiff(cpuOut, gpuOut, kW, kH) : -1.0f;
    const float p3Tol = 1.0f / static_cast<float>(kW) + 1e-4f;
    if (!p3ReadOk || p3Diff > p3Tol) {
        std::printf("  DEBUG Pass 3 readOk=%d maxDiff=%g\n", p3ReadOk ? 1 : 0, p3Diff);
    }
    CHECK(p3ReadOk && p3Diff <= p3Tol,
          "D3D11-on-12 Pass 3 matches CpuRef within 1 texel step");
    cpuRef.Dispatch(WarpPass::Pass0_DepthScatter, scatterGrid, constants, cpuRes);
    cpuRef.Dispatch(WarpPass::Pass1_GatherInpaintComposite, outGrid, constants, cpuRes);
    CHECK(d3d11.ExecuteNativeScatterGather(scatterGrid, outGrid, constants, natRes),
          "D3D11-on-12 Pass 0+1 executed");
    CHECK(readbackOutput(gpuOut) && MaxAbsDiff(cpuOut, gpuOut, kW, kH) <= 1e-4f,
          "D3D11-on-12 Pass 0+1 matches CpuRef within 1e-4f");
    WarpPulseRuntimeAdapter adapter(d3d11);
    CHECK(adapter.Init(1u) == 1u, "WarpPulseRuntimeAdapter Init(1u) succeeded");
    MockNgxParams createParams;
    createParams.u64["WarpPulse.Output.Width"] = kW;
    createParams.u64["WarpPulse.Output.Height"] = kH;
    warppulse::wp::FeatureHandle handle = nullptr;
    const uint32_t cfRc = adapter.CreateFeature(15u, &createParams, &handle);
    if (cfRc != 1u || handle == nullptr) {
        std::printf("  DEBUG CreateFeature(15) rc=0x%08X handle=%p\n", cfRc, handle);
    }
    CHECK(cfRc == 1u && handle != nullptr, "Adapter CreateFeature(15) succeeded");
    if (handle != nullptr) {
        CHECK(adapter.ReleaseFeature(static_cast<const warppulse::wp::FeatureRegistryKey*>(handle)) == 1u,
              "Adapter ReleaseFeature succeeded");
    }
    adapter.Shutdown();
    CHECK(d3d11.debugErrorCount() == 0u, "D3D11-on-12 underlying D3D12 debug layer reported 0 errors");
    CHECK(!d3d11.deviceRemoved(), "D3D11-on-12 device not removed");
    stagingTex.Reset();
    wOut.Reset();
    wDepth.Reset();
    wHudless.Reset();
    d12Out.Reset();
    d12Depth.Reset();
    d12Hudless.Reset();
}
void RunDllD3D11SmokeTest() {
    HMODULE mod = LoadLibraryA(WARPPULSE_CLEANROOM_DLL_PATH);
    CHECK(mod != nullptr, "Loaded warppulse.dll");
    if (!mod) return;
    using FnInitGpu = uint32_t(*)(uint32_t, const char*);
    using FnGetHandles = uint32_t(*)(uint32_t*, void**, void**, void**, uint32_t*);
    using FnCreate = uint32_t(*)(uint32_t, void*, void**);
    using FnRelease = uint32_t(*)(const void*);
    using FnShutdown = void(*)(void);
    auto pInitGpu = reinterpret_cast<FnInitGpu>(GetProcAddress(mod, "WarpPulse_InitWithGpu"));
    auto pGetHandles = reinterpret_cast<FnGetHandles>(GetProcAddress(mod, "WarpPulse_GetNativeHandles"));
    auto pCreate = reinterpret_cast<FnCreate>(GetProcAddress(mod, "WarpPulse_CreateFeature"));
    auto pRelease = reinterpret_cast<FnRelease>(GetProcAddress(mod, "WarpPulse_ReleaseFeature"));
    auto pShutdown = reinterpret_cast<FnShutdown>(GetProcAddress(mod, "WarpPulse_Shutdown"));
    CHECK(pInitGpu && pGetHandles && pCreate && pRelease && pShutdown, "Resolved D3D11 DLL exports");
    if (pInitGpu && pGetHandles && pCreate && pRelease && pShutdown) {
        CHECK(pInitGpu(1u, WARPPULSE_SHADER_DIR) == 1u, "WarpPulse_InitWithGpu(1u) succeeded");
        uint32_t apiType = 0xFFFFFFFFu;
        void* devPtr = nullptr;
        void* ctxPtr = nullptr;
        void* pdPtr = nullptr;
        uint32_t qFam = 99u;
        CHECK(pGetHandles(&apiType, &devPtr, &ctxPtr, &pdPtr, &qFam) == 1u &&
                  apiType == 1u && devPtr != nullptr && ctxPtr != nullptr,
              "GetNativeHandles reports apiType=1u with non-null ID3D11Device/Context");
        MockNgxParams createParams;
        createParams.i32["WarpPulse.Output.Width"] = 128;
        createParams.i32["WarpPulse.Output.Height"] = 72;
        void* h = nullptr;
        CHECK(pCreate(15u, &createParams, &h) == 1u && h != nullptr, "DLL CreateFeature(15) on D3D11-on-12 succeeded");
        if (h != nullptr) {
            CHECK(pRelease(h) == 1u, "DLL ReleaseFeature on D3D11-on-12 succeeded");
        }
        pShutdown();
    }
    FreeLibrary(mod);
}
void RunExternalD3D11SmokeTest() {
    HMODULE mod = LoadLibraryA(WARPPULSE_CLEANROOM_DLL_PATH);
    CHECK(mod != nullptr, "Loaded warppulse.dll for InitExternalD3D11");
    if (!mod) return;
    using FnInitExt11  = uint32_t(*)(void*, void*, void*, void*, const char*);
    using FnGetHandles = uint32_t(*)(uint32_t*, void**, void**, void**, uint32_t*);
    using FnCreate     = uint32_t(*)(uint32_t, void*, void**);
    using FnEvalNative = uint32_t(*)(void*, const void*, void*, const void*);
    using FnRelease    = uint32_t(*)(const void*);
    using FnShutdown   = void(*)(void);
    auto pInitExt11  = reinterpret_cast<FnInitExt11>(GetProcAddress(mod, "WarpPulse_InitExternalD3D11"));
    auto pGetHandles = reinterpret_cast<FnGetHandles>(GetProcAddress(mod, "WarpPulse_GetNativeHandles"));
    auto pCreate     = reinterpret_cast<FnCreate>(GetProcAddress(mod, "WarpPulse_CreateFeature"));
    auto pEvalNative = reinterpret_cast<FnEvalNative>(GetProcAddress(mod, "WarpPulse_EvaluateFeatureNative"));
    auto pRelease    = reinterpret_cast<FnRelease>(GetProcAddress(mod, "WarpPulse_ReleaseFeature"));
    auto pShutdown   = reinterpret_cast<FnShutdown>(GetProcAddress(mod, "WarpPulse_Shutdown"));
    CHECK(pInitExt11 && pGetHandles && pCreate && pEvalNative && pRelease && pShutdown,
          "Resolved InitExternalD3D11 DLL exports");
    if (!pInitExt11 || !pGetHandles || !pCreate || !pEvalNative || !pRelease || !pShutdown) {
        FreeLibrary(mod);
        return;
    }
    char dbgEnv[16]{};
    const bool wantDebug = (GetEnvironmentVariableA("WARPPULSE_D3D12_DEBUG", dbgEnv, sizeof(dbgEnv)) > 0 && dbgEnv[0] == '1');
    if (wantDebug) {
        ComPtr<ID3D12Debug> dbg;
        if (SUCCEEDED(D3D12GetDebugInterface(IID_PPV_ARGS(&dbg))) && dbg) dbg->EnableDebugLayer();
    }
    ComPtr<IDXGIFactory4> factory;
    ComPtr<ID3D12Device> dev12;
    ComPtr<ID3D12CommandQueue> q12;
    ComPtr<ID3D12CommandAllocator> alloc;
    ComPtr<ID3D12GraphicsCommandList> cmd;
    ComPtr<ID3D12Fence> fence;
    HANDLE ev = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    UINT64 fenceVal = 0;
    CreateDXGIFactory2(wantDebug ? DXGI_CREATE_FACTORY_DEBUG : 0u, IID_PPV_ARGS(&factory));
    ComPtr<IDXGIAdapter1> adapter;
    for (UINT i = 0; factory && factory->EnumAdapters1(i, &adapter) != DXGI_ERROR_NOT_FOUND; ++i) {
        DXGI_ADAPTER_DESC1 desc{};
        adapter->GetDesc1(&desc);
        if ((desc.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) != 0) { adapter.Reset(); continue; }
        if (SUCCEEDED(D3D12CreateDevice(adapter.Get(), D3D_FEATURE_LEVEL_12_0, IID_PPV_ARGS(&dev12)))) break;
        adapter.Reset();
    }
    CHECK(dev12 != nullptr, "Created caller-owned D3D12 device for InitExternalD3D11");
    D3D12_COMMAND_QUEUE_DESC qd{};
    qd.Type = D3D12_COMMAND_LIST_TYPE_DIRECT;
    dev12->CreateCommandQueue(&qd, IID_PPV_ARGS(&q12));
    dev12->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&alloc));
    dev12->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, alloc.Get(), nullptr, IID_PPV_ARGS(&cmd));
    cmd->Close();
    dev12->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&fence));
    ComPtr<ID3D11Device> dev11;
    ComPtr<ID3D11DeviceContext> ctx11;
    ComPtr<ID3D11On12Device> on12;
    IUnknown* queues[1] = {q12.Get()};
    const D3D_FEATURE_LEVEL levels[] = {D3D_FEATURE_LEVEL_11_1, D3D_FEATURE_LEVEL_11_0};
    D3D_FEATURE_LEVEL chosen = D3D_FEATURE_LEVEL_11_0;
    CHECK(SUCCEEDED(D3D11On12CreateDevice(dev12.Get(), 0u, levels, 2u, queues, 1u, 0u, &dev11, &ctx11, &chosen)) &&
          SUCCEEDED(dev11.As(&on12)),
          "Created caller-owned D3D11-on-12 device");
    CHECK(pInitExt11(dev12.Get(), q12.Get(), dev11.Get(), ctx11.Get(), WARPPULSE_SHADER_DIR) == 1u,
          "WarpPulse_InitExternalD3D11 succeeded");
    uint32_t apiType = 0xFFFFFFFFu;
    void* devPtr = nullptr;
    void* ctxPtr = nullptr;
    uint32_t qFam = 99u;
    CHECK(pGetHandles(&apiType, &devPtr, &ctxPtr, nullptr, &qFam) == 1u &&
              apiType == 1u && devPtr == dev11.Get() && ctxPtr == ctx11.Get(),
          "InitExternalD3D11 GetNativeHandles reports apiType=1u and caller handles");
    constexpr uint32_t kW = 64u, kH = 36u;
    ComPtr<ID3D12Resource> d12Hud, d12Dep, d12Out;
    CreateD3D12Tex2D(dev12.Get(), kW, kH, DXGI_FORMAT_R32G32B32A32_FLOAT,
                     D3D12_RESOURCE_FLAG_NONE, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE, d12Hud);
    CreateD3D12Tex2D(dev12.Get(), kW, kH, DXGI_FORMAT_R32_FLOAT,
                     D3D12_RESOURCE_FLAG_NONE, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE, d12Dep);
    CreateD3D12Tex2D(dev12.Get(), kW, kH, DXGI_FORMAT_R32G32B32A32_FLOAT,
                     D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS, D3D12_RESOURCE_STATE_UNORDERED_ACCESS, d12Out);
    D3D11_RESOURCE_FLAGS fSrv{}; fSrv.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    D3D11_RESOURCE_FLAGS fUav{}; fUav.BindFlags = D3D11_BIND_UNORDERED_ACCESS;
    ComPtr<ID3D11Resource> wHud, wDep, wOut;
    on12->CreateWrappedResource(d12Hud.Get(), &fSrv, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE,
                                D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE, IID_PPV_ARGS(&wHud));
    on12->CreateWrappedResource(d12Dep.Get(), &fSrv, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE,
                                D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE, IID_PPV_ARGS(&wDep));
    on12->CreateWrappedResource(d12Out.Get(), &fUav, D3D12_RESOURCE_STATE_UNORDERED_ACCESS,
                                D3D12_RESOURCE_STATE_UNORDERED_ACCESS, IID_PPV_ARGS(&wOut));
    ID3D11Resource* wrapped[3] = {wHud.Get(), wDep.Get(), wOut.Get()};
    on12->ReleaseWrappedResources(wrapped, 3u);
    ctx11->Flush();
    uint64_t dummyHud = 1u, dummyDep = 2u, dummyOut = 3u;
    float idMat[16]{}; SetIdentity(idMat);
    MockNgxParams params;
    params.i32["WarpPulse.Output.Width"] = static_cast<int32_t>(kW);
    params.i32["WarpPulse.Output.Height"] = static_cast<int32_t>(kH);
    params.i32["WarpPulse.IsRenderedFrame"] = 1;
    params.ptr["HudlessColor"] = &dummyHud;
    params.ptr["Depth"] = &dummyDep;
    params.ptr["Output"] = &dummyOut;
    params.ptr["WarpPulse.WorldToViewMatrix"] = idMat;
    params.ptr["WarpPulse.ViewToClipMatrix"] = idMat;
    params.ptr["WarpPulse.PrevRenderedViewToClipMatrix"] = idMat;
    params.ptr["WarpPulse.PrevRenderedWorldToViewMatrix"] = idMat;
    void* h = nullptr;
    CHECK(pCreate(15u, &params, &h) == 1u && h != nullptr, "InitExternalD3D11 CreateFeature(15) succeeded");
    warppulse::wrapper::D3D12NativeResourceBindings nb{};
    nb.hudless = d12Hud.Get();
    nb.depth = d12Dep.Get();
    nb.output = d12Out.Get();
    nb.scatterW = kW;
    nb.scatterH = kH;
    alloc->Reset();
    cmd->Reset(alloc.Get(), nullptr);
    const uint32_t evalRc = pEvalNative(cmd.Get(), h, &params, &nb);
    cmd->Close();
    ID3D12CommandList* lists[1] = {cmd.Get()};
    q12->ExecuteCommandLists(1, lists);
    ++fenceVal;
    q12->Signal(fence.Get(), fenceVal);
    if (fence->GetCompletedValue() < fenceVal) {
        fence->SetEventOnCompletion(fenceVal, ev);
        WaitForSingleObject(ev, 5000u);
    }
    CHECK(evalRc == 1u, "InitExternalD3D11 EvaluateFeatureNative succeeded");
    if (h != nullptr) CHECK(pRelease(h) == 1u, "InitExternalD3D11 ReleaseFeature succeeded");
    pShutdown();
    if (wantDebug) {
        ComPtr<ID3D12InfoQueue> iq;
        uint32_t errs = 0u;
        if (SUCCEEDED(dev12->QueryInterface(IID_PPV_ARGS(&iq))) && iq) {
            const UINT64 n = iq->GetNumStoredMessagesAllowedByRetrievalFilter();
            for (UINT64 i = 0; i < n; ++i) {
                SIZE_T len = 0;
                if (FAILED(iq->GetMessage(i, nullptr, &len)) || len == 0) continue;
                std::vector<uint8_t> buf(len);
                auto* m = reinterpret_cast<D3D12_MESSAGE*>(buf.data());
                if (SUCCEEDED(iq->GetMessage(i, m, &len)) &&
                    (m->Severity == D3D12_MESSAGE_SEVERITY_ERROR || m->Severity == D3D12_MESSAGE_SEVERITY_CORRUPTION)) {
                    ++errs;
                }
            }
        }
        CHECK(errs == 0u, "InitExternalD3D11 D3D12 debug layer reported 0 errors");
    }
    wOut.Reset(); wDep.Reset(); wHud.Reset();
    d12Out.Reset(); d12Dep.Reset(); d12Hud.Reset();
    if (ctx11) { ctx11->ClearState(); ctx11->Flush(); }
    on12.Reset(); ctx11.Reset(); dev11.Reset();
    cmd.Reset(); alloc.Reset(); q12.Reset(); fence.Reset();
    if (ev) CloseHandle(ev);
    dev12.Reset(); adapter.Reset(); factory.Reset();
    FreeLibrary(mod);
}
}
int main() {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    std::printf("================================================================\n");
    std::printf("d3d11_interop_tests — Release-19 D3D11-on-12 interop backend tests\n");
    std::printf("================================================================\n");
    RunDirectInteropParityTests();
    RunDllD3D11SmokeTest();
    RunExternalD3D11SmokeTest();
    std::printf("\n================================================================\n");
    std::printf("%d checks, %d failures\n", g_checks, g_failures);
    std::printf("%s\n", g_failures == 0 ? "ALL TESTS PASSED" : "FAILURES PRESENT");
    std::printf("================================================================\n");
    return g_failures == 0 ? 0 : 1;
}
