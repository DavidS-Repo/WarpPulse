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
#include <vulkan/vulkan.h>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#include "warppulse_backend_d3d12.h"
#include "warppulse_backend_vulkan.h"
#include "warppulse_gpu_constants.h"
#include "warppulse_interfaces.h"
#include "warppulse_params.h"
#include "warppulse_warp_ref.h"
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
using FnInit             = uint32_t (*)(uint32_t);
using FnInitWithGpu      = uint32_t (*)(uint32_t, const char*);
using FnInitExtD3D12     = uint32_t (*)(void*, void*, const char*);
using FnInitExtVulkan    = uint32_t (*)(void*, void*, void*, uint32_t, const char*);
using FnGetLastError     = const char* (*)(void);
using FnSetBackend       = void (*)(void*);
using FnCreateFeature    = uint32_t (*)(uint32_t, void*, void**);
using FnEvaluateFeature  = uint32_t (*)(void*, const void*, void*, const void*);
using FnEvaluateNative   = uint32_t (*)(void*, const void*, void*, const void*);
using FnReleaseFeature   = uint32_t (*)(const void*);
using FnGetRequirements      = uint32_t (*)(uint32_t, uint32_t*, uint32_t*);
using FnGetNativeHandles   = uint32_t (*)(uint32_t*, void**, void**, void**, uint32_t*);
using FnEnsureScatter      = uint32_t (*)(uint32_t, uint32_t);
using FnRecordDispatchNat  = uint32_t (*)(void*, uint32_t, uint32_t, uint32_t, const void*, const void*);
using FnRecordBarrierNat   = void (*)(void*);
using FnWaitForGpu         = uint32_t (*)(void*);
using FnShutdown             = void (*)(void);
bool Near(float a, float b, float eps = 1e-4f) {
    return std::fabs(a - b) <= eps;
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
struct DllParamEntry {
    std::string key;
    int32_t     i32 = 0;
    void*       ptr = nullptr;
    int         kind = 0;
};
struct DllMockParams final : warppulse::wp::WPParameter {
    std::vector<DllParamEntry> entries;
    DllParamEntry* find(const char* name) {
        for (auto& e : entries) {
            if (e.key == name) return &e;
        }
        return nullptr;
    }
    void setI32(const char* name, int32_t v) {
        if (auto* e = find(name)) { e->i32 = v; e->kind = 1; return; }
        entries.push_back(DllParamEntry{name, v, nullptr, 1});
    }
    void setPtr(const char* name, void* v) {
        if (auto* e = find(name)) { e->ptr = v; e->kind = 4; return; }
        entries.push_back(DllParamEntry{name, 0, v, 4});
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
    std::printf("_dll_tests — Release-8 dynamic loader smoke test\n");
    std::printf("================================================================\n");
    HMODULE mod = LoadLibraryA(WARPPULSE_CLEANROOM_DLL_PATH);
    CHECK(mod != nullptr, "LoadLibraryA(warppulse.dll) succeeded");
    if (mod == nullptr) {
        std::printf("  ERROR: LoadLibraryA failed (err=%lu)\n", GetLastError());
        return 1;
    }
    auto fnInit     = reinterpret_cast<FnInit>(GetProcAddress(mod, "WarpPulse_Init"));
    auto fnInitGpu  = reinterpret_cast<FnInitWithGpu>(GetProcAddress(mod, "WarpPulse_InitWithGpu"));
    auto fnInitExtD = reinterpret_cast<FnInitExtD3D12>(GetProcAddress(mod, "WarpPulse_InitExternalD3D12"));
    auto fnInitExtV = reinterpret_cast<FnInitExtVulkan>(GetProcAddress(mod, "WarpPulse_InitExternalVulkan"));
    auto fnLastErr  = reinterpret_cast<FnGetLastError>(GetProcAddress(mod, "WarpPulse_GetLastError"));
    auto fnSetBack  = reinterpret_cast<FnSetBackend>(GetProcAddress(mod, "WarpPulse_SetBackend"));
    auto fnCreate   = reinterpret_cast<FnCreateFeature>(GetProcAddress(mod, "WarpPulse_CreateFeature"));
    auto fnEval     = reinterpret_cast<FnEvaluateFeature>(GetProcAddress(mod, "WarpPulse_EvaluateFeature"));
    auto fnEvalNat  = reinterpret_cast<FnEvaluateNative>(GetProcAddress(mod, "WarpPulse_EvaluateFeatureNative"));
    auto fnRelease  = reinterpret_cast<FnReleaseFeature>(GetProcAddress(mod, "WarpPulse_ReleaseFeature"));
    auto fnGetReq      = reinterpret_cast<FnGetRequirements>(GetProcAddress(mod, "WarpPulse_GetFeatureRequirements"));
    auto fnGetNative   = reinterpret_cast<FnGetNativeHandles>(GetProcAddress(mod, "WarpPulse_GetNativeHandles"));
    auto fnEnsureScat  = reinterpret_cast<FnEnsureScatter>(GetProcAddress(mod, "WarpPulse_EnsureScatterBuffer"));
    auto fnRecDisp     = reinterpret_cast<FnRecordDispatchNat>(GetProcAddress(mod, "WarpPulse_RecordDispatchNative"));
    auto fnRecBarrier  = reinterpret_cast<FnRecordBarrierNat>(GetProcAddress(mod, "WarpPulse_RecordScatterBarrierNative"));
    auto fnWaitGpu     = reinterpret_cast<FnWaitForGpu>(GetProcAddress(mod, "WarpPulse_WaitForGpu"));
    auto fnShutdown    = reinterpret_cast<FnShutdown>(GetProcAddress(mod, "WarpPulse_Shutdown"));
    CHECK(fnInit && fnInitGpu && fnInitExtD && fnInitExtV && fnLastErr && fnSetBack && fnCreate && fnEval && fnEvalNat && fnRelease &&
              fnGetReq && fnGetNative && fnEnsureScat && fnRecDisp && fnRecBarrier && fnWaitGpu && fnShutdown,
          "All resolved C-ABI exports via GetProcAddress");
    if (fnInit && fnCreate && fnEval && fnRelease && fnGetReq && fnShutdown) {
        uint32_t minArch = 0u, minOs = 0u;
        CHECK(fnGetReq(15u, &minArch, &minOs) == 1u && minArch == 0x160u && minOs == 0x4A61u,
              "GetFeatureRequirements(15) returns arch 0x160 / OS 0x4A61");
        CHECK(fnGetReq(99u, &minArch, &minOs) != 1u,
              "GetFeatureRequirements(99) fails for non-15 feature");
        CHECK(fnInit(0u) == 1u, "DLL Init returns 1");
        using namespace warppulse::warp_ref;
        using namespace warppulse::wrapper;
        constexpr uint32_t W = 8u, H = 8u;
        Image2D<Float4> hudless(W, H, Float4{0.1f, 0.2f, 0.3f, 0.75f});
        hudless.at(2, 3) = Float4{1.0f, 0.0f, 0.0f, 0.75f};
        Image2D<Float4> ui(W, H, Float4{0.0f, 0.0f, 0.0f, 0.0f});
        ui.at(0, 0) = Float4{0.0f, 1.0f, 0.0f, 0.5f};
        Image2D<float> depth(W, H, 0.5f);
        Image2D<uint8_t> mask(W, H, 0u);
        mask.at(0, 0) = 1u;
        Image2D<ScatterEntry> scatter(W, H);
        Image2D<Float4> output(W, H);
        WarpPulseResourceBindings res{nullptr, &hudless, &ui, &depth, &mask, &scatter, &output};
        uint64_t dummyHud = 0x5001u, dummyDepth = 0x5002u, dummyOut = 0x5003u;
        uint64_t dummyUi = 0x5004u, dummyMask = 0x5005u;
        float idMat[16]{}, perspMat[16]{}, yaw1Deg[16]{}, yaw10Deg[16]{};
        SetIdentity(idMat);
        MakePerspective(perspMat);
        MakeYaw(0.01745329f, yaw1Deg);
        MakeYaw(0.1745329f, yaw10Deg);
        DllMockParams params;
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
        void* handle = nullptr;
        CHECK(fnCreate(15u, &params, &handle) == 1u && handle != nullptr,
              "DLL CreateFeature returns 1");
        params.setPtr("WarpPulse.WorldToViewMatrix", idMat);
        params.setI32("WarpPulse.IsRenderedFrame", 1);
        CHECK(fnEval(nullptr, handle, &params, &res) == 1u, "DLL EvaluateFeature Pass 2 returns 1");
        CHECK(Near(output.at(2, 3).r, 1.0f) && Near(output.at(0, 0).g, 0.6f) &&
                  Near(output.at(0, 0).a, 0.75f),
              "DLL Pass 2 preserves marker, UI composite, and hudless.a");
        params.setPtr("WarpPulse.WorldToViewMatrix", yaw1Deg);
        params.setI32("WarpPulse.IsRenderedFrame", 0);
        CHECK(fnEval(nullptr, handle, &params, &res) == 1u, "DLL EvaluateFeature Pass 3 returns 1");
        CHECK(Near(output.at(0, 0).g, 0.6f) && Near(output.at(0, 0).a, 0.75f),
              "DLL Pass 3 respects NoWarpMask and preserves hudless.a");
        params.setPtr("WarpPulse.WorldToViewMatrix", yaw10Deg);
        params.setI32("WarpPulse.IsRenderedFrame", 0);
        CHECK(fnEval(nullptr, handle, &params, &res) == 1u, "DLL EvaluateFeature Pass 0+1 returns 1");
        bool allFinite = true;
        for (uint32_t y = 0; y < H; ++y) {
            for (uint32_t x = 0; x < W; ++x) {
                const Float4& p = output.at(x, y);
                if (!std::isfinite(p.r) || !std::isfinite(p.g) ||
                    !std::isfinite(p.b) || !std::isfinite(p.a)) {
                    allFinite = false;
                }
            }
        }
        CHECK(allFinite, "DLL Pass 0+1 produces all-finite output");
        CHECK(fnRelease(handle) == 1u, "DLL ReleaseFeature returns 1");
        fnShutdown();
        CHECK(fnRelease(handle) != 1u, "DLL double ReleaseFeature fails cleanly");
        CHECK(fnRelease(nullptr) != 1u, "DLL ReleaseFeature(nullptr) fails cleanly");
        void* badHandle = nullptr;
        CHECK(fnCreate(99u, &params, &badHandle) != 1u, "DLL CreateFeature(99) fails cleanly");
        CHECK(fnCreate(15u, &params, nullptr) != 1u, "DLL CreateFeature with null outHandle fails cleanly");
        CHECK(fnEvalNat(nullptr, handle, &params, nullptr) != 1u,
              "DLL EvaluateFeatureNative with null cmdList/bindings fails cleanly");
        CHECK(fnInitExtD(nullptr, nullptr, WARPPULSE_SHADER_DIR) != 1u,
              "DLL InitExternalD3D12 with null device/queue fails cleanly");
        CHECK(fnLastErr != nullptr && fnLastErr()[0] != '\0',
              "DLL GetLastError reports a message after failed InitExternalD3D12");
        CHECK(fnGetReq(99u, nullptr, nullptr) != 1u,
              "DLL GetFeatureRequirements(99) fails with null out-params");
        fnShutdown();
        const uint32_t gpuModes[2] = {0u, 2u};
        const char* gpuNames[2] = {"D3D12", "Vulkan 1.3"};
        for (int m = 0; m < 2; ++m) {
            CHECK(fnInitGpu(gpuModes[m], WARPPULSE_SHADER_DIR) == 1u,
                  m == 0 ? "DLL InitWithGpu(D3D12) returns 1" : "DLL InitWithGpu(Vulkan 1.3) returns 1");
            if (fnLastErr && fnLastErr()[0] != '\0') {
                std::printf("  NOTE (%s fallback): %s\n", gpuNames[m], fnLastErr());
            }
            void* gHandle = nullptr;
            CHECK(fnCreate(15u, &params, &gHandle) == 1u && gHandle != nullptr,
                  m == 0 ? "DLL D3D12 CreateFeature returns 1" : "DLL Vulkan CreateFeature returns 1");
            params.setPtr("WarpPulse.WorldToViewMatrix", idMat);
            params.setI32("WarpPulse.IsRenderedFrame", 1);
            CHECK(fnEval(nullptr, gHandle, &params, &res) == 1u,
                  m == 0 ? "DLL D3D12 Pass 2 returns 1" : "DLL Vulkan Pass 2 returns 1");
            params.setPtr("WarpPulse.WorldToViewMatrix", yaw1Deg);
            params.setI32("WarpPulse.IsRenderedFrame", 0);
            CHECK(fnEval(nullptr, gHandle, &params, &res) == 1u,
                  m == 0 ? "DLL D3D12 Pass 3 returns 1" : "DLL Vulkan Pass 3 returns 1");
            params.setPtr("WarpPulse.WorldToViewMatrix", yaw10Deg);
            params.setI32("WarpPulse.IsRenderedFrame", 0);
            CHECK(fnEval(nullptr, gHandle, &params, &res) == 1u,
                  m == 0 ? "DLL D3D12 Pass 0+1 returns 1" : "DLL Vulkan Pass 0+1 returns 1");
            CHECK(fnRelease(gHandle) == 1u,
                  m == 0 ? "DLL D3D12 ReleaseFeature returns 1" : "DLL Vulkan ReleaseFeature returns 1");
            if (fnGetNative && fnEnsureScat && fnRecDisp && fnRecBarrier && fnWaitGpu) {
                uint32_t apiType = 0xFFFFFFFFu, qFam = 0u;
                void *devPtr = nullptr, *qPtr = nullptr, *pdPtr = nullptr;
                CHECK(fnGetNative(&apiType, &devPtr, &qPtr, &pdPtr, &qFam) == 1u && apiType == gpuModes[m] && devPtr != nullptr,
                      m == 0 ? "DLL GetNativeHandles returns D3D12 device" : "DLL GetNativeHandles returns Vulkan device");
                CHECK(fnEnsureScat(W, H) == 1u,
                      m == 0 ? "DLL D3D12 EnsureScatterBuffer returns 1" : "DLL Vulkan EnsureScatterBuffer returns 1");
                WarpPulseGpuConstants c{};
                c.outAndDepthDim[0] = W; c.outAndDepthDim[1] = H;
                c.outAndDepthDim[2] = W; c.outAndDepthDim[3] = H;
                const int32_t sr[4] = {0, 0, static_cast<int32_t>(W), static_cast<int32_t>(H)};
                std::memcpy(c.outputSubrect, sr, sizeof(sr));
                std::memcpy(c.hudlessSubrect, sr, sizeof(sr));
                std::memcpy(c.uiSubrect, sr, sizeof(sr));
                std::memcpy(c.depthSubrect, sr, sizeof(sr));
                std::memcpy(c.noWarpSubrect, sr, sizeof(sr));
                c.boolFlags[0] = 1u;
                SetIdentity(c.camRelMatrixA);
                SetIdentity(c.camRelMatrixB);
                if (m == 0) {
                    auto* dev = static_cast<ID3D12Device*>(devPtr);
                    auto* q = static_cast<ID3D12CommandQueue*>(qPtr);
                    ComPtr<ID3D12CommandAllocator> alloc;
                    ComPtr<ID3D12GraphicsCommandList> cmd;
                    ComPtr<ID3D12Resource> outTex;
                    D3D12_HEAP_PROPERTIES hp{}; hp.Type = D3D12_HEAP_TYPE_DEFAULT;
                    D3D12_RESOURCE_DESC d{}; d.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
                    d.Width = W; d.Height = H; d.DepthOrArraySize = 1; d.MipLevels = 1;
                    d.Format = DXGI_FORMAT_R32G32B32A32_FLOAT; d.SampleDesc.Count = 1;
                    d.Flags = D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS;
                    bool ok = SUCCEEDED(dev->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &d,
                                  D3D12_RESOURCE_STATE_UNORDERED_ACCESS, nullptr, IID_PPV_ARGS(&outTex))) &&
                              SUCCEEDED(dev->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&alloc))) &&
                              SUCCEEDED(dev->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, alloc.Get(), nullptr, IID_PPV_ARGS(&cmd)));
                    if (ok) {
                        D3D12NativeResourceBindings nr{}; nr.output = outTex.Get(); nr.scatterW = W; nr.scatterH = H;
                        const auto sg = ComputeScatterGrid(W, H), og = ComputeOutputGrid(W, H);
                        ok = (fnRecDisp(cmd.Get(), 0u, sg.x, sg.y, &c, &nr) == 1u);
                        fnRecBarrier(cmd.Get());
                        ok = ok && (fnRecDisp(cmd.Get(), 1u, og.x, og.y, &c, &nr) == 1u);
                        ok = ok && SUCCEEDED(cmd->Close());
                        if (ok) {
                            ID3D12CommandList* lists[1] = {cmd.Get()};
                            q->ExecuteCommandLists(1, lists);
                            ok = (fnWaitGpu(nullptr) == 1u);
                        }
                    }
                    CHECK(ok, "DLL D3D12 native zero-copy RecordDispatch/Barrier/WaitForGpu succeeded");
                } else {
                    auto dev = static_cast<VkDevice>(devPtr);
                    VkCommandPool pool = VK_NULL_HANDLE;
                    VkCommandPoolCreateInfo cpci{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO, nullptr,
                                                 VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT, qFam};
                    bool ok = (vkCreateCommandPool(dev, &cpci, nullptr, &pool) == VK_SUCCESS);
                    if (ok) {
                        VkCommandBuffer cmd = VK_NULL_HANDLE;
                        VkCommandBufferAllocateInfo cbai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, nullptr, pool,
                                                         VK_COMMAND_BUFFER_LEVEL_PRIMARY, 1};
                        ok = (vkAllocateCommandBuffers(dev, &cbai, &cmd) == VK_SUCCESS);
                        if (ok) {
                            VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO, nullptr,
                                                        VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT, nullptr};
                            vkBeginCommandBuffer(cmd, &bi);
                            VulkanNativeResourceBindings nr{}; nr.scatterW = W; nr.scatterH = H;
                            const auto sg = ComputeScatterGrid(W, H), og = ComputeOutputGrid(W, H);
                            ok = (fnRecDisp(cmd, 0u, sg.x, sg.y, &c, &nr) == 1u);
                            fnRecBarrier(cmd);
                            ok = ok && (fnRecDisp(cmd, 1u, og.x, og.y, &c, &nr) == 1u);
                            vkEndCommandBuffer(cmd);
                            ok = ok && (fnWaitGpu(cmd) == 1u);
                        }
                        vkDestroyCommandPool(dev, pool, nullptr);
                    }
                    CHECK(ok, "DLL Vulkan native zero-copy RecordDispatch/Barrier/WaitForGpu succeeded");
                }
            }
            fnShutdown();
        }
        if (fnInitExtD && fnEnsureScat && fnRecDisp && fnRecBarrier && fnWaitGpu) {
            char dbgEnv[16]{};
            if (GetEnvironmentVariableA("WARPPULSE_D3D12_DEBUG", dbgEnv, sizeof(dbgEnv)) > 0 && dbgEnv[0] == '1') {
                ComPtr<ID3D12Debug> dbg;
                if (SUCCEEDED(D3D12GetDebugInterface(IID_PPV_ARGS(&dbg))) && dbg) {
                    dbg->EnableDebugLayer();
                }
            }
            ComPtr<IDXGIFactory4> factory;
            ComPtr<ID3D12Device> extDev;
            if (SUCCEEDED(CreateDXGIFactory1(IID_PPV_ARGS(&factory)))) {
                for (UINT i = 0;; ++i) {
                    ComPtr<IDXGIAdapter1> adapter;
                    if (factory->EnumAdapters1(i, &adapter) == DXGI_ERROR_NOT_FOUND) break;
                    DXGI_ADAPTER_DESC1 ad{};
                    adapter->GetDesc1(&ad);
                    if (ad.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) continue;
                    ComPtr<ID3D12Device> cand;
                    if (SUCCEEDED(D3D12CreateDevice(adapter.Get(), D3D_FEATURE_LEVEL_12_0, IID_PPV_ARGS(&cand)))) {
                        D3D12_FEATURE_DATA_SHADER_MODEL sm{D3D_SHADER_MODEL_6_6};
                        D3D12_FEATURE_DATA_D3D12_OPTIONS1 o1{};
                        if (SUCCEEDED(cand->CheckFeatureSupport(D3D12_FEATURE_SHADER_MODEL, &sm, sizeof(sm))) &&
                            sm.HighestShaderModel >= D3D_SHADER_MODEL_6_6 &&
                            SUCCEEDED(cand->CheckFeatureSupport(D3D12_FEATURE_D3D12_OPTIONS1, &o1, sizeof(o1))) &&
                            o1.Int64ShaderOps) {
                            extDev = cand;
                            break;
                        }
                    }
                }
            }
            if (extDev) {
                D3D12_COMMAND_QUEUE_DESC qd{};
                qd.Type = D3D12_COMMAND_LIST_TYPE_DIRECT;
                ComPtr<ID3D12CommandQueue> extQ;
                bool extOk = SUCCEEDED(extDev->CreateCommandQueue(&qd, IID_PPV_ARGS(&extQ)));
                CHECK(extOk && fnInitExtD(extDev.Get(), extQ.Get(), WARPPULSE_SHADER_DIR) == 1u,
                      "DLL InitExternalD3D12 succeeds with caller-owned device/queue");
                if (extOk) {
                    CHECK(fnEnsureScat(W, H) == 1u, "External D3D12 EnsureScatterBuffer returns 1");
                    ComPtr<ID3D12CommandAllocator> alloc;
                    ComPtr<ID3D12GraphicsCommandList> cmd;
                    ComPtr<ID3D12Resource> outTex;
                    D3D12_HEAP_PROPERTIES hp{}; hp.Type = D3D12_HEAP_TYPE_DEFAULT;
                    D3D12_RESOURCE_DESC d{}; d.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
                    d.Width = W; d.Height = H; d.DepthOrArraySize = 1; d.MipLevels = 1;
                    d.Format = DXGI_FORMAT_R32G32B32A32_FLOAT; d.SampleDesc.Count = 1;
                    d.Flags = D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS;
                    warppulse::wrapper::WarpPulseGpuConstants c{};
                    c.outAndDepthDim[0] = W; c.outAndDepthDim[1] = H;
                    c.outAndDepthDim[2] = W; c.outAndDepthDim[3] = H;
                    const int32_t sr[4] = {0, 0, static_cast<int32_t>(W), static_cast<int32_t>(H)};
                    std::memcpy(c.outputSubrect, sr, sizeof(sr));
                    std::memcpy(c.hudlessSubrect, sr, sizeof(sr));
                    std::memcpy(c.uiSubrect, sr, sizeof(sr));
                    std::memcpy(c.depthSubrect, sr, sizeof(sr));
                    std::memcpy(c.noWarpSubrect, sr, sizeof(sr));
                    c.boolFlags[0] = 1u;
                    SetIdentity(c.camRelMatrixA);
                    SetIdentity(c.camRelMatrixB);
                    bool recOk = SUCCEEDED(extDev->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &d,
                                     D3D12_RESOURCE_STATE_UNORDERED_ACCESS, nullptr, IID_PPV_ARGS(&outTex))) &&
                                 SUCCEEDED(extDev->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&alloc))) &&
                                 SUCCEEDED(extDev->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, alloc.Get(), nullptr, IID_PPV_ARGS(&cmd)));
                    if (recOk) {
                        warppulse::wrapper::D3D12NativeResourceBindings nr{};
                        nr.output = outTex.Get(); nr.scatterW = W; nr.scatterH = H;
                        const auto sg = ComputeScatterGrid(W, H), og = ComputeOutputGrid(W, H);
                        recOk = (fnRecDisp(cmd.Get(), 0u, sg.x, sg.y, &c, &nr) == 1u);
                        fnRecBarrier(cmd.Get());
                        recOk = recOk && (fnRecDisp(cmd.Get(), 1u, og.x, og.y, &c, &nr) == 1u);
                        recOk = recOk && SUCCEEDED(cmd->Close());
                        if (recOk) {
                            ID3D12CommandList* lists[1] = {cmd.Get()};
                            extQ->ExecuteCommandLists(1, lists);
                            recOk = (fnWaitGpu(nullptr) == 1u);
                        }
                    }
                    CHECK(recOk, "External D3D12 Pass0->Barrier->Pass1 succeeded");
                    if (fnEvalNat) {
                        void* extHandle = nullptr;
                        CHECK(fnCreate(15u, &params, &extHandle) == 1u && extHandle != nullptr,
                              "External D3D12 CreateFeature for EvaluateFeatureNative succeeded");
                        if (extHandle) {
                            auto dAlignUp = [](UINT v, UINT a) { return (v + a - 1u) & ~(a - 1u); };
                            const UINT dOutPitch = dAlignUp(W * 16u, D3D12_TEXTURE_DATA_PITCH_ALIGNMENT);
                            ComPtr<ID3D12Resource> dHud, dUi, dDep, dMask, dMv, dMatBuf, dRbBuf;
                            ComPtr<ID3D12Resource> sHud, sUi, sDep, sMask, sMv, sMat;
                            auto makeTex = [&](DXGI_FORMAT fmt, D3D12_RESOURCE_FLAGS fl, D3D12_RESOURCE_STATES st, ComPtr<ID3D12Resource>& o) {
                                D3D12_HEAP_PROPERTIES h{}; h.Type = D3D12_HEAP_TYPE_DEFAULT;
                                D3D12_RESOURCE_DESC rd{}; rd.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
                                rd.Width = W; rd.Height = H; rd.DepthOrArraySize = 1; rd.MipLevels = 1;
                                rd.Format = fmt; rd.SampleDesc.Count = 1; rd.Flags = fl;
                                return SUCCEEDED(extDev->CreateCommittedResource(&h, D3D12_HEAP_FLAG_NONE, &rd, st, nullptr, IID_PPV_ARGS(&o)));
                            };
                            auto makeBuf = [&](UINT64 sz, D3D12_HEAP_TYPE ht, D3D12_RESOURCE_STATES st, ComPtr<ID3D12Resource>& o) {
                                D3D12_HEAP_PROPERTIES h{}; h.Type = ht;
                                D3D12_RESOURCE_DESC rd{}; rd.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
                                rd.Width = sz; rd.Height = 1; rd.DepthOrArraySize = 1; rd.MipLevels = 1;
                                rd.SampleDesc.Count = 1; rd.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
                                return SUCCEEDED(extDev->CreateCommittedResource(&h, D3D12_HEAP_FLAG_NONE, &rd, st, nullptr, IID_PPV_ARGS(&o)));
                            };
                            auto uploadTex = [&](ID3D12GraphicsCommandList* cl, DXGI_FORMAT fmt, UINT bpp, const void* src,
                                                 ComPtr<ID3D12Resource>& tex, ComPtr<ID3D12Resource>& stg) {
                                makeTex(fmt, D3D12_RESOURCE_FLAG_NONE, D3D12_RESOURCE_STATE_COPY_DEST, tex);
                                const UINT rb = W * bpp, pt = dAlignUp(rb, D3D12_TEXTURE_DATA_PITCH_ALIGNMENT);
                                makeBuf(static_cast<UINT64>(pt) * H, D3D12_HEAP_TYPE_UPLOAD, D3D12_RESOURCE_STATE_GENERIC_READ, stg);
                                uint8_t* mp = nullptr;
                                if (SUCCEEDED(stg->Map(0, nullptr, reinterpret_cast<void**>(&mp)))) {
                                    const auto* sb = static_cast<const uint8_t*>(src);
                                    for (uint32_t y = 0; y < H; ++y) std::memcpy(mp + static_cast<size_t>(y) * pt, sb + static_cast<size_t>(y) * rb, rb);
                                    stg->Unmap(0, nullptr);
                                }
                                D3D12_TEXTURE_COPY_LOCATION dst{}; dst.pResource = tex.Get(); dst.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
                                D3D12_TEXTURE_COPY_LOCATION srcLoc{}; srcLoc.pResource = stg.Get(); srcLoc.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
                                srcLoc.PlacedFootprint.Footprint = {fmt, W, H, 1, pt};
                                cl->CopyTextureRegion(&dst, 0, 0, 0, &srcLoc, nullptr);
                                D3D12_RESOURCE_BARRIER b{}; b.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
                                b.Transition = {tex.Get(), D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES,
                                                D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE};
                                cl->ResourceBarrier(1, &b);
                            };
                            Image2D<Float2> mvImg(W, H, Float2{1.0f, 0.0f});
                            warppulse::wrapper::WarpPulseMatrixBufferGpu matData{};
                            MakeYaw(0.01745329f, matData.camRelMatrixA);
                            MakeYaw(0.1745329f, matData.camRelMatrixB);
                            bool upOk = SUCCEEDED(alloc->Reset()) && SUCCEEDED(cmd->Reset(alloc.Get(), nullptr));
                            if (upOk) {
                                uploadTex(cmd.Get(), DXGI_FORMAT_R32G32B32A32_FLOAT, 16u, hudless.raw().data(), dHud, sHud);
                                uploadTex(cmd.Get(), DXGI_FORMAT_R32G32B32A32_FLOAT, 16u, ui.raw().data(), dUi, sUi);
                                uploadTex(cmd.Get(), DXGI_FORMAT_R32_FLOAT, 4u, depth.raw().data(), dDep, sDep);
                                uploadTex(cmd.Get(), DXGI_FORMAT_R8_UINT, 1u, mask.raw().data(), dMask, sMask);
                                uploadTex(cmd.Get(), DXGI_FORMAT_R32G32_FLOAT, 8u, mvImg.raw().data(), dMv, sMv);
                                makeBuf(sizeof(matData), D3D12_HEAP_TYPE_DEFAULT, D3D12_RESOURCE_STATE_COPY_DEST, dMatBuf);
                                makeBuf(sizeof(matData), D3D12_HEAP_TYPE_UPLOAD, D3D12_RESOURCE_STATE_GENERIC_READ, sMat);
                                void* mPtr = nullptr;
                                if (SUCCEEDED(sMat->Map(0, nullptr, &mPtr))) { std::memcpy(mPtr, &matData, sizeof(matData)); sMat->Unmap(0, nullptr); }
                                cmd->CopyBufferRegion(dMatBuf.Get(), 0, sMat.Get(), 0, sizeof(matData));
                                D3D12_RESOURCE_BARRIER mb{}; mb.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
                                mb.Transition = {dMatBuf.Get(), D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES,
                                                 D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE};
                                cmd->ResourceBarrier(1, &mb);
                                makeBuf(static_cast<UINT64>(dOutPitch) * H, D3D12_HEAP_TYPE_READBACK, D3D12_RESOURCE_STATE_COPY_DEST, dRbBuf);
                                upOk = SUCCEEDED(cmd->Close());
                                if (upOk) {
                                    ID3D12CommandList* lists[1] = {cmd.Get()};
                                    extQ->ExecuteCommandLists(1, lists);
                                    upOk = (fnWaitGpu(nullptr) == 1u);
                                }
                            }
                            auto runD3dFrame = [&](int isRendered, float* w2vMat, bool withMvAndMat, Image2D<Float4>& outImg) {
                                if (!upOk || FAILED(alloc->Reset()) || FAILED(cmd->Reset(alloc.Get(), nullptr))) return false;
                                params.setPtr("WarpPulse.WorldToViewMatrix", w2vMat);
                                params.setI32("WarpPulse.IsRenderedFrame", isRendered);
                                warppulse::wrapper::D3D12NativeResourceBindings nr{};
                                nr.hudless = dHud.Get(); nr.ui = dUi.Get(); nr.depth = dDep.Get(); nr.noWarpMask = dMask.Get();
                                nr.motionVecs = withMvAndMat ? dMv.Get() : nullptr;
                                nr.matrixBuf  = withMvAndMat ? dMatBuf.Get() : nullptr;
                                nr.output = outTex.Get(); nr.scatterW = W; nr.scatterH = H;
                                if (fnEvalNat(cmd.Get(), extHandle, &params, &nr) != 1u) return false;
                                D3D12_RESOURCE_BARRIER ob{}; ob.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
                                ob.Transition = {outTex.Get(), D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES,
                                                 D3D12_RESOURCE_STATE_UNORDERED_ACCESS, D3D12_RESOURCE_STATE_COPY_SOURCE};
                                cmd->ResourceBarrier(1, &ob);
                                D3D12_TEXTURE_COPY_LOCATION sc{}; sc.pResource = outTex.Get(); sc.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
                                D3D12_TEXTURE_COPY_LOCATION dc{}; dc.pResource = dRbBuf.Get(); dc.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
                                dc.PlacedFootprint.Footprint = {DXGI_FORMAT_R32G32B32A32_FLOAT, W, H, 1, dOutPitch};
                                cmd->CopyTextureRegion(&dc, 0, 0, 0, &sc, nullptr);
                                D3D12_RESOURCE_BARRIER rb{}; rb.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
                                rb.Transition = {outTex.Get(), D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES,
                                                 D3D12_RESOURCE_STATE_COPY_SOURCE, D3D12_RESOURCE_STATE_UNORDERED_ACCESS};
                                cmd->ResourceBarrier(1, &rb);
                                if (FAILED(cmd->Close())) return false;
                                ID3D12CommandList* lists[1] = {cmd.Get()};
                                extQ->ExecuteCommandLists(1, lists);
                                if (fnWaitGpu(nullptr) != 1u) return false;
                                uint8_t* mp = nullptr; D3D12_RANGE rr{0, static_cast<SIZE_T>(dOutPitch) * H};
                                if (FAILED(dRbBuf->Map(0, &rr, reinterpret_cast<void**>(&mp)))) return false;
                                for (uint32_t y = 0; y < H; ++y) {
                                    const auto* row = reinterpret_cast<const Float4*>(mp + static_cast<size_t>(y) * dOutPitch);
                                    for (uint32_t x = 0; x < W; ++x) outImg.at(x, y) = row[x];
                                }
                                D3D12_RANGE wr{0, 0}; dRbBuf->Unmap(0, &wr);
                                return true;
                            };
                            Image2D<Float4> f1(W, H), f2(W, H), f3(W, H);
                            const bool f1Ok = runD3dFrame(1, idMat, false, f1);
                            const bool f2Ok = runD3dFrame(0, yaw1Deg, false, f2);
                            const bool f3Ok = runD3dFrame(0, yaw10Deg, true, f3);
                            bool f3Fin = true;
                            for (uint32_t y = 0; y < H; ++y)
                                for (uint32_t x = 0; x < W; ++x) {
                                    const auto& p = f3.at(x, y);
                                    if (!std::isfinite(p.r) || !std::isfinite(p.g) || !std::isfinite(p.b) || !std::isfinite(p.a)) f3Fin = false;
                                }
                            CHECK(f1Ok && Near(f1.at(2, 3).r, 1.0f) && Near(f1.at(0, 0).g, 0.6f) && Near(f1.at(0, 0).a, 0.75f),
                                  "External D3D12 EvaluateFeatureNative Frame 1 (Pass 2) matches expected");
                            CHECK(f2Ok && Near(f2.at(0, 0).g, 0.6f) && Near(f2.at(0, 0).a, 0.75f),
                                  "External D3D12 EvaluateFeatureNative Frame 2 (Pass 3 <2 deg) matches expected");
                            CHECK(f3Ok && f3Fin && Near(f3.at(0, 0).a, 0.75f),
                                  "External D3D12 EvaluateFeatureNative Frame 3 (Pass 0+1 + MV + MatrixBuffer) finite & valid");
                            CHECK(fnRelease(extHandle) == 1u, "External D3D12 ReleaseFeature succeeded");
                        }
                    }
                    fnShutdown();
                    ComPtr<ID3D12Fence> postFence;
                    HANDLE ev = CreateEventW(nullptr, FALSE, FALSE, nullptr);
                    bool alive = SUCCEEDED(extDev->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&postFence))) &&
                                 ev != nullptr &&
                                 SUCCEEDED(extQ->Signal(postFence.Get(), 1)) &&
                                 SUCCEEDED(postFence->SetEventOnCompletion(1, ev)) &&
                                 WaitForSingleObject(ev, 5000u) == WAIT_OBJECT_0;
                    if (ev) CloseHandle(ev);
                    CHECK(alive, "Caller-owned D3D12 device/queue remain valid after DLL Shutdown");
                }
            }
        }
        if (fnInitExtV && fnEnsureScat && fnRecDisp && fnRecBarrier && fnWaitGpu) {
            VkApplicationInfo ai{VK_STRUCTURE_TYPE_APPLICATION_INFO, nullptr, "ext_vk_test", 1, nullptr, 0, VK_API_VERSION_1_3};
            VkInstanceCreateInfo ici{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO, nullptr, 0, &ai, 0, nullptr, 0, nullptr};
            VkInstance inst = VK_NULL_HANDLE;
            if (vkCreateInstance(&ici, nullptr, &inst) == VK_SUCCESS) {
                uint32_t dc = 0;
                vkEnumeratePhysicalDevices(inst, &dc, nullptr);
                std::vector<VkPhysicalDevice> pds(dc);
                if (dc > 0) vkEnumeratePhysicalDevices(inst, &dc, pds.data());
                VkPhysicalDevice chosenPd = VK_NULL_HANDLE;
                uint32_t chosenQf = UINT32_MAX;
                for (VkPhysicalDevice pd : pds) {
                    VkPhysicalDeviceVulkan12Features vk12{};
                    vk12.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES;
                    VkPhysicalDeviceFeatures2 f2{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2, &vk12, {}};
                    vkGetPhysicalDeviceFeatures2(pd, &f2);
                    if (!f2.features.shaderInt64 || !vk12.shaderBufferInt64Atomics) continue;
                    uint32_t qc = 0;
                    vkGetPhysicalDeviceQueueFamilyProperties(pd, &qc, nullptr);
                    std::vector<VkQueueFamilyProperties> qps(qc);
                    vkGetPhysicalDeviceQueueFamilyProperties(pd, &qc, qps.data());
                    for (uint32_t qi = 0; qi < qc; ++qi) {
                        if (qps[qi].queueFlags & VK_QUEUE_COMPUTE_BIT) { chosenPd = pd; chosenQf = qi; break; }
                    }
                    if (chosenPd != VK_NULL_HANDLE) break;
                }
                if (chosenPd != VK_NULL_HANDLE) {
                    float prio = 1.0f;
                    VkDeviceQueueCreateInfo qci{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO, nullptr, 0, chosenQf, 1, &prio};
                    VkPhysicalDeviceVulkan12Features en12{};
                    en12.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES;
                    en12.shaderBufferInt64Atomics = VK_TRUE;
                    VkPhysicalDeviceFeatures2 en2{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2, &en12, {}};
                    en2.features.shaderInt64 = VK_TRUE;
                    VkDeviceCreateInfo dci{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO, &en2, 0, 1, &qci, 0, nullptr, 0, nullptr, nullptr};
                    VkDevice extDev = VK_NULL_HANDLE;
                    if (vkCreateDevice(chosenPd, &dci, nullptr, &extDev) == VK_SUCCESS) {
                        VkQueue extQ = VK_NULL_HANDLE;
                        vkGetDeviceQueue(extDev, chosenQf, 0, &extQ);
                        CHECK(fnInitExtV(chosenPd, extDev, extQ, chosenQf, WARPPULSE_SHADER_DIR) == 1u,
                              "DLL InitExternalVulkan succeeds with caller-owned device/queue");
                        CHECK(fnEnsureScat(W, H) == 1u, "External Vulkan EnsureScatterBuffer returns 1");
                        VkCommandPool pool = VK_NULL_HANDLE;
                        VkCommandPoolCreateInfo cpci{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO, nullptr,
                                                     VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT, chosenQf};
                        bool recOk = (vkCreateCommandPool(extDev, &cpci, nullptr, &pool) == VK_SUCCESS);
                        if (recOk) {
                            VkCommandBuffer cmd = VK_NULL_HANDLE;
                            VkCommandBufferAllocateInfo cbai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, nullptr, pool,
                                                             VK_COMMAND_BUFFER_LEVEL_PRIMARY, 1};
                            recOk = (vkAllocateCommandBuffers(extDev, &cbai, &cmd) == VK_SUCCESS);
                            if (recOk) {
                                warppulse::wrapper::WarpPulseGpuConstants c{};
                                c.outAndDepthDim[0] = W; c.outAndDepthDim[1] = H;
                                c.outAndDepthDim[2] = W; c.outAndDepthDim[3] = H;
                                const int32_t sr[4] = {0, 0, static_cast<int32_t>(W), static_cast<int32_t>(H)};
                                std::memcpy(c.outputSubrect, sr, sizeof(sr));
                                std::memcpy(c.hudlessSubrect, sr, sizeof(sr));
                                std::memcpy(c.uiSubrect, sr, sizeof(sr));
                                std::memcpy(c.depthSubrect, sr, sizeof(sr));
                                std::memcpy(c.noWarpSubrect, sr, sizeof(sr));
                                c.boolFlags[0] = 1u;
                                SetIdentity(c.camRelMatrixA);
                                SetIdentity(c.camRelMatrixB);
                                VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO, nullptr,
                                                            VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT, nullptr};
                                vkBeginCommandBuffer(cmd, &bi);
                                warppulse::wrapper::VulkanNativeResourceBindings nr{};
                                nr.scatterW = W; nr.scatterH = H;
                                const auto sg = ComputeScatterGrid(W, H), og = ComputeOutputGrid(W, H);
                                recOk = (fnRecDisp(cmd, 0u, sg.x, sg.y, &c, &nr) == 1u);
                                fnRecBarrier(cmd);
                                recOk = recOk && (fnRecDisp(cmd, 1u, og.x, og.y, &c, &nr) == 1u);
                                vkEndCommandBuffer(cmd);
                                recOk = recOk && (fnWaitGpu(cmd) == 1u);
                            }
                            vkDestroyCommandPool(extDev, pool, nullptr);
                        }
                        CHECK(recOk, "External Vulkan Pass0->Barrier->Pass1 succeeded");
                        if (fnEvalNat) {
                            void* extHandle = nullptr;
                            CHECK(fnCreate(15u, &params, &extHandle) == 1u && extHandle != nullptr,
                                  "External Vulkan CreateFeature for EvaluateFeatureNative succeeded");
                            if (extHandle) {
                                auto findMem = [&](uint32_t filter, VkMemoryPropertyFlags props) -> uint32_t {
                                    VkPhysicalDeviceMemoryProperties mp{};
                                    vkGetPhysicalDeviceMemoryProperties(chosenPd, &mp);
                                    for (uint32_t i = 0; i < mp.memoryTypeCount; ++i) {
                                        if ((filter & (1u << i)) != 0u && (mp.memoryTypes[i].propertyFlags & props) == props) return i;
                                    }
                                    return UINT32_MAX;
                                };
                                auto makeBuf = [&](VkDeviceSize sz, VkBufferUsageFlags usage, VkMemoryPropertyFlags props,
                                                   VkBuffer& b, VkDeviceMemory& m) {
                                    VkBufferCreateInfo bi{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, nullptr, 0, sz, usage, VK_SHARING_MODE_EXCLUSIVE, 0, nullptr};
                                    if (vkCreateBuffer(extDev, &bi, nullptr, &b) != VK_SUCCESS) return false;
                                    VkMemoryRequirements mr{}; vkGetBufferMemoryRequirements(extDev, b, &mr);
                                    const uint32_t mt = findMem(mr.memoryTypeBits, props);
                                    if (mt == UINT32_MAX) return false;
                                    VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, nullptr, mr.size, mt};
                                    if (vkAllocateMemory(extDev, &ai, nullptr, &m) != VK_SUCCESS) return false;
                                    vkBindBufferMemory(extDev, b, m, 0);
                                    return true;
                                };
                                struct VkTex { VkImage img = VK_NULL_HANDLE; VkDeviceMemory mem = VK_NULL_HANDLE; VkImageView view = VK_NULL_HANDLE; VkBuffer stg = VK_NULL_HANDLE; VkDeviceMemory stgMem = VK_NULL_HANDLE; };
                                auto makeImg = [&](VkFormat fmt, VkImageUsageFlags usage, VkTex& o) {
                                    VkImageCreateInfo ii{}; ii.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
                                    ii.imageType = VK_IMAGE_TYPE_2D; ii.format = fmt; ii.extent = {W, H, 1u};
                                    ii.mipLevels = 1; ii.arrayLayers = 1; ii.samples = VK_SAMPLE_COUNT_1_BIT;
                                    ii.tiling = VK_IMAGE_TILING_OPTIMAL; ii.usage = usage; ii.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
                                    if (vkCreateImage(extDev, &ii, nullptr, &o.img) != VK_SUCCESS) return false;
                                    VkMemoryRequirements mr{}; vkGetImageMemoryRequirements(extDev, o.img, &mr);
                                    const uint32_t mt = findMem(mr.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
                                    if (mt == UINT32_MAX) return false;
                                    VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, nullptr, mr.size, mt};
                                    if (vkAllocateMemory(extDev, &ai, nullptr, &o.mem) != VK_SUCCESS) return false;
                                    vkBindImageMemory(extDev, o.img, o.mem, 0);
                                    VkImageViewCreateInfo vi{}; vi.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
                                    vi.image = o.img; vi.viewType = VK_IMAGE_VIEW_TYPE_2D; vi.format = fmt;
                                    vi.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
                                    return vkCreateImageView(extDev, &vi, nullptr, &o.view) == VK_SUCCESS;
                                };
                                auto vkBarrier = [&](VkCommandBuffer cb, VkImage img, VkImageLayout ol, VkImageLayout nl,
                                                     VkAccessFlags sa, VkAccessFlags da, VkPipelineStageFlags srcStage, VkPipelineStageFlags dstStage) {
                                    VkImageMemoryBarrier b{}; b.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
                                    b.oldLayout = ol; b.newLayout = nl; b.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
                                    b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED; b.image = img;
                                    b.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
                                    b.srcAccessMask = sa; b.dstAccessMask = da;
                                    vkCmdPipelineBarrier(cb, srcStage, dstStage, 0, 0, nullptr, 0, nullptr, 1, &b);
                                };
                                auto uploadTex = [&](VkCommandBuffer cb, VkFormat fmt, uint32_t bpp, const void* src, VkTex& o) {
                                    const VkDeviceSize bytes = static_cast<VkDeviceSize>(W) * H * bpp;
                                    makeBuf(bytes, VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                                            VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, o.stg, o.stgMem);
                                    void* p = nullptr;
                                    if (vkMapMemory(extDev, o.stgMem, 0, bytes, 0, &p) == VK_SUCCESS) { std::memcpy(p, src, static_cast<size_t>(bytes)); vkUnmapMemory(extDev, o.stgMem); }
                                    makeImg(fmt, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, o);
                                    vkBarrier(cb, o.img, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                                              0, VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);
                                    VkBufferImageCopy r{}; r.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}; r.imageExtent = {W, H, 1u};
                                    vkCmdCopyBufferToImage(cb, o.stg, o.img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &r);
                                    vkBarrier(cb, o.img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                                              VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT,
                                              VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
                                };
                                Image2D<Float2> mvImg(W, H, Float2{1.0f, 0.0f});
                                warppulse::wrapper::WarpPulseMatrixBufferGpu matData{};
                                MakeYaw(0.01745329f, matData.camRelMatrixA);
                                MakeYaw(0.1745329f, matData.camRelMatrixB);
                                VkTex tex[5]{}, outTex{};
                                VkBuffer matBuf = VK_NULL_HANDLE, rbBuf = VK_NULL_HANDLE;
                                VkDeviceMemory matMem = VK_NULL_HANDLE, rbMem = VK_NULL_HANDLE;
                                const VkDeviceSize rbBytes = static_cast<VkDeviceSize>(W) * H * 16u;
                                VkCommandPool vPool = VK_NULL_HANDLE;
                                VkCommandPoolCreateInfo vcpci{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO, nullptr,
                                                              VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT, chosenQf};
                                bool vOk = (vkCreateCommandPool(extDev, &vcpci, nullptr, &vPool) == VK_SUCCESS);
                                VkCommandBuffer vCmd = VK_NULL_HANDLE;
                                if (vOk) {
                                    VkCommandBufferAllocateInfo vcbai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, nullptr, vPool,
                                                                      VK_COMMAND_BUFFER_LEVEL_PRIMARY, 1};
                                    vOk = (vkAllocateCommandBuffers(extDev, &vcbai, &vCmd) == VK_SUCCESS);
                                }
                                if (vOk) {
                                    VkCommandBufferBeginInfo vbi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO, nullptr,
                                                                 VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT, nullptr};
                                    vkBeginCommandBuffer(vCmd, &vbi);
                                    uploadTex(vCmd, VK_FORMAT_R32G32B32A32_SFLOAT, 16u, hudless.raw().data(), tex[0]);
                                    uploadTex(vCmd, VK_FORMAT_R32G32B32A32_SFLOAT, 16u, ui.raw().data(), tex[1]);
                                    uploadTex(vCmd, VK_FORMAT_R32_SFLOAT, 4u, depth.raw().data(), tex[2]);
                                    uploadTex(vCmd, VK_FORMAT_R8_UINT, 1u, mask.raw().data(), tex[3]);
                                    uploadTex(vCmd, VK_FORMAT_R32G32_SFLOAT, 8u, mvImg.raw().data(), tex[4]);
                                    makeImg(VK_FORMAT_R32G32B32A32_SFLOAT, VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT, outTex);
                                    vkBarrier(vCmd, outTex.img, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_GENERAL,
                                              0, VK_ACCESS_SHADER_WRITE_BIT, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
                                    makeBuf(sizeof(matData), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
                                            VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, matBuf, matMem);
                                    void* mp = nullptr;
                                    if (vkMapMemory(extDev, matMem, 0, sizeof(matData), 0, &mp) == VK_SUCCESS) { std::memcpy(mp, &matData, sizeof(matData)); vkUnmapMemory(extDev, matMem); }
                                    makeBuf(rbBytes, VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                                            VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, rbBuf, rbMem);
                                    vkEndCommandBuffer(vCmd);
                                    vOk = (fnWaitGpu(vCmd) == 1u);
                                }
                                auto runVkFrame = [&](int isRendered, float* w2vMat, bool withMvAndMat, Image2D<Float4>& outImg) {
                                    if (!vOk) return false;
                                    vkResetCommandBuffer(vCmd, 0);
                                    VkCommandBufferBeginInfo vbi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO, nullptr,
                                                                 VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT, nullptr};
                                    vkBeginCommandBuffer(vCmd, &vbi);
                                    params.setPtr("WarpPulse.WorldToViewMatrix", w2vMat);
                                    params.setI32("WarpPulse.IsRenderedFrame", isRendered);
                                    warppulse::wrapper::VulkanNativeResourceBindings nr{};
                                    nr.hudlessView = tex[0].view; nr.uiView = tex[1].view;
                                    nr.depthView = tex[2].view; nr.noWarpMaskView = tex[3].view;
                                    nr.motionVecsView = withMvAndMat ? tex[4].view : VK_NULL_HANDLE;
                                    nr.matrixBuffer   = withMvAndMat ? matBuf : VK_NULL_HANDLE;
                                    nr.outputView = outTex.view; nr.scatterW = W; nr.scatterH = H;
                                    if (fnEvalNat(vCmd, extHandle, &params, &nr) != 1u) { vkEndCommandBuffer(vCmd); return false; }
                                    vkBarrier(vCmd, outTex.img, VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                                              VK_ACCESS_SHADER_WRITE_BIT, VK_ACCESS_TRANSFER_READ_BIT,
                                              VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);
                                    VkBufferImageCopy r{}; r.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}; r.imageExtent = {W, H, 1u};
                                    vkCmdCopyImageToBuffer(vCmd, outTex.img, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, rbBuf, 1, &r);
                                    vkBarrier(vCmd, outTex.img, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_LAYOUT_GENERAL,
                                              VK_ACCESS_TRANSFER_READ_BIT, VK_ACCESS_SHADER_WRITE_BIT,
                                              VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
                                    vkEndCommandBuffer(vCmd);
                                    if (fnWaitGpu(vCmd) != 1u) return false;
                                    void* p = nullptr;
                                    if (vkMapMemory(extDev, rbMem, 0, rbBytes, 0, &p) != VK_SUCCESS) return false;
                                    const auto* px = static_cast<const Float4*>(p);
                                    for (uint32_t y = 0; y < H; ++y)
                                        for (uint32_t x = 0; x < W; ++x) outImg.at(x, y) = px[static_cast<size_t>(y) * W + x];
                                    vkUnmapMemory(extDev, rbMem);
                                    return true;
                                };
                                Image2D<Float4> vf1(W, H), vf2(W, H), vf3(W, H);
                                const bool vf1Ok = runVkFrame(1, idMat, false, vf1);
                                const bool vf2Ok = runVkFrame(0, yaw1Deg, false, vf2);
                                const bool vf3Ok = runVkFrame(0, yaw10Deg, true, vf3);
                                bool vf3Fin = true;
                                for (uint32_t y = 0; y < H; ++y)
                                    for (uint32_t x = 0; x < W; ++x) {
                                        const auto& p = vf3.at(x, y);
                                        if (!std::isfinite(p.r) || !std::isfinite(p.g) || !std::isfinite(p.b) || !std::isfinite(p.a)) vf3Fin = false;
                                    }
                                CHECK(vf1Ok && Near(vf1.at(2, 3).r, 1.0f) && Near(vf1.at(0, 0).g, 0.6f) && Near(vf1.at(0, 0).a, 0.75f),
                                      "External Vulkan EvaluateFeatureNative Frame 1 (Pass 2) matches expected");
                                CHECK(vf2Ok && Near(vf2.at(0, 0).g, 0.6f) && Near(vf2.at(0, 0).a, 0.75f),
                                      "External Vulkan EvaluateFeatureNative Frame 2 (Pass 3 <2 deg) matches expected");
                                CHECK(vf3Ok && vf3Fin && Near(vf3.at(0, 0).a, 0.75f),
                                      "External Vulkan EvaluateFeatureNative Frame 3 (Pass 0+1 + MV + MatrixBuffer) finite & valid");
                                CHECK(fnRelease(extHandle) == 1u, "External Vulkan ReleaseFeature succeeded");
                                auto destroyVkTex = [&](VkTex& o) {
                                    if (o.view) vkDestroyImageView(extDev, o.view, nullptr);
                                    if (o.img) vkDestroyImage(extDev, o.img, nullptr);
                                    if (o.mem) vkFreeMemory(extDev, o.mem, nullptr);
                                    if (o.stg) vkDestroyBuffer(extDev, o.stg, nullptr);
                                    if (o.stgMem) vkFreeMemory(extDev, o.stgMem, nullptr);
                                };
                                for (int i = 0; i < 5; ++i) destroyVkTex(tex[i]);
                                destroyVkTex(outTex);
                                if (matBuf) vkDestroyBuffer(extDev, matBuf, nullptr);
                                if (matMem) vkFreeMemory(extDev, matMem, nullptr);
                                if (rbBuf) vkDestroyBuffer(extDev, rbBuf, nullptr);
                                if (rbMem) vkFreeMemory(extDev, rbMem, nullptr);
                                if (vPool) vkDestroyCommandPool(extDev, vPool, nullptr);
                            }
                        }
                        fnShutdown();
                        VkFence postFence = VK_NULL_HANDLE;
                        VkFenceCreateInfo fci{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO, nullptr, 0};
                        bool alive = (vkQueueWaitIdle(extQ) == VK_SUCCESS) &&
                                     (vkCreateFence(extDev, &fci, nullptr, &postFence) == VK_SUCCESS);
                        if (postFence != VK_NULL_HANDLE) vkDestroyFence(extDev, postFence, nullptr);
                        CHECK(alive, "Caller-owned Vulkan device/queue remain valid after DLL Shutdown");
                        vkDestroyDevice(extDev, nullptr);
                    }
                }
                vkDestroyInstance(inst, nullptr);
            }
        }
    }
    CHECK(FreeLibrary(mod) != 0, "FreeLibrary(warppulse.dll) succeeded");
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
