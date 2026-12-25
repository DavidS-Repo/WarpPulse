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
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <string>
#include <vector>
#include "warppulse_backend_d3d12.h"
#include "warppulse_backend_vulkan.h"
#include "warppulse_interfaces.h"
#include "warppulse_params.h"
#include "warppulse_warp_plugin.h"
#include "warppulse_predict_plugin.h"
using Microsoft::WRL::ComPtr;
namespace fs = std::filesystem;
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
bool Near(float a, float b, float eps = 1e-4f) {
    return std::fabs(a - b) <= eps;
}
void SetIdentity(float m[16]) {
    for (int i = 0; i < 16; ++i) m[i] = (i % 5 == 0) ? 1.0f : 0.0f;
}
void MakeYaw(float rad, float m[16]) {
    SetIdentity(m);
    const float c = std::cos(rad), s = std::sin(rad);
    m[0] = c; m[2] = s; m[8] = -s; m[10] = c;
}
void MakePerspective(float m[16]) {
    std::memset(m, 0, sizeof(float) * 16);
    m[0] = 1.0f; m[5] = 1.0f; m[10] = 100.0f / 99.9f; m[11] = 1.0f; m[14] = -10.0f / 99.9f;
}
struct StackFrameToken {
    void** vtable;
    sl::predict::BaseStructure base;
    uint32_t frameId;
};
static uint32_t GetFrameIndex(sl::predict::IFrameToken* self) {
    return reinterpret_cast<StackFrameToken*>(self)->frameId;
}
static void* g_ftVtbl[1] = { reinterpret_cast<void*>(&GetFrameIndex) };
static StackFrameToken MakeFrameToken(uint32_t id) {
    StackFrameToken ft{};
    ft.vtable = g_ftVtbl;
    ft.base.structType = sl::predict::kFrameTokenGuid;
    ft.base.structVersion = 1u;
    ft.frameId = id;
    return ft;
}
struct StackParamEntry {
    std::string key;
    int32_t i32 = 0;
    void* ptr = nullptr;
    int kind = 0;
};
struct StackParams final : warppulse::wp::WPParameter {
    std::vector<StackParamEntry> entries;
    StackParamEntry* find(const char* name) {
        for (auto& e : entries) if (e.key == name) return &e;
        return nullptr;
    }
    void setI32(const char* name, int32_t v) {
        if (auto* e = find(name)) { e->i32 = v; e->kind = 1; return; }
        entries.push_back(StackParamEntry{name, v, nullptr, 1});
    }
    void setPtr(const char* name, void* v) {
        if (auto* e = find(name)) { e->ptr = v; e->kind = 4; return; }
        entries.push_back(StackParamEntry{name, 0, v, 4});
    }
    int GetByName(const char* name, void* out) override {
        auto* e = find(name);
        if (!e) return 0;
        if (e->kind == 1) { *static_cast<int32_t*>(out) = e->i32; return 1; }
        if (e->kind == 4) { *static_cast<void**>(out) = e->ptr; return 1; }
        return 0;
    }
};
using FnGetPluginFn       = void* (*)(const char*);
using FnPredictInit        = uint32_t (*)();
using FnPredictGetShared   = int32_t (*)(void*);
using FnPredictShut        = void (*)();
using FnLwInit            = uint32_t (*)(void*, void*, void*);
using FnLwEval            = int32_t (*)(void*, uint32_t);
using FnLwGetStats        = void (*)(int32_t*, int32_t*, int32_t*, uint32_t*);
using FnLwShut            = void (*)();
using FnNgxInitExtD3D12   = uint32_t (*)(void*, void*, const char*);
using FnNgxInitExtVulkan  = uint32_t (*)(void*, void*, void*, uint32_t, const char*);
using FnNgxCreateFeature  = uint32_t (*)(uint32_t, void*, void**);
using FnNgxEvaluateNative = uint32_t (*)(void*, const void*, void*, const void*);
using FnNgxReleaseFeature = uint32_t (*)(const void*);
using FnNgxWaitForGpu     = uint32_t (*)(void*);
using FnNgxShutdown       = void (*)();
using FnSetCam            = sl::predict::Result (*)(void*, sl::predict::IFrameToken*, const sl::predict::PredictCameraData*);
using FnGetPred           = sl::predict::Result (*)(void*, sl::predict::IFrameToken*, sl::predict::PredictPredictedCameraData*);
using FnSetOpts           = sl::warppulse::Result (*)(const sl::warppulse::ViewportHandle*, const sl::warppulse::WarpPulseOptions*);
using FnPreSub            = sl::warppulse::Result (*)(void*);
struct StackExports {
    FnGetPluginFn       fnPredictGetFn  = nullptr;
    FnPredictInit        fnPredictInit   = nullptr;
    FnPredictGetShared   fnPredictShared = nullptr;
    FnPredictShut        fnPredictShut   = nullptr;
    FnGetPluginFn       fnLwGetFn      = nullptr;
    FnLwInit            fnLwInit       = nullptr;
    FnLwEval            fnLwEval       = nullptr;
    FnLwGetStats        fnLwStats      = nullptr;
    FnLwShut            fnLwShut       = nullptr;
    FnNgxInitExtD3D12   fnNgxInitExt   = nullptr;
    FnNgxInitExtVulkan  fnNgxInitExtVk = nullptr;
    FnNgxCreateFeature  fnNgxCreate    = nullptr;
    FnNgxEvaluateNative fnNgxEvalNat   = nullptr;
    FnNgxReleaseFeature fnNgxRelease   = nullptr;
    FnNgxWaitForGpu     fnNgxWaitGpu   = nullptr;
    FnNgxShutdown       fnNgxShut      = nullptr;
    FnSetCam            slSetCam       = nullptr;
    FnGetPred           wpGetPred      = nullptr;
    FnSetOpts           slSetOpts      = nullptr;
    FnPreSub            slPreSub       = nullptr;
};
struct StackTestData {
    static constexpr uint32_t W = 16u;
    static constexpr uint32_t H = 16u;
    uint64_t dummyHud = 1u, dummyDep = 2u, dummyOut = 3u, dummyUi = 4u, dummyMask = 5u;
    float idMat[16]{}, perspMat[16]{}, yaw1Deg[16]{}, yaw10Deg[16]{};
    StackParams params;
    sl::warppulse::ViewportHandle vp{};
    sl::warppulse::WarpPulseOptions opts{};
    std::vector<float> hudData;
    std::vector<float> uiData;
    std::vector<float> depData;
    std::vector<uint8_t> maskData;
    StackTestData() {
        SetIdentity(idMat);
        MakePerspective(perspMat);
        MakeYaw(0.01745329f, yaw1Deg);
        MakeYaw(0.1745329f, yaw10Deg);
        params.setI32("WarpPulse.Output.Width", static_cast<int32_t>(W));
        params.setI32("WarpPulse.Output.Height", static_cast<int32_t>(H));
        params.setPtr("HudlessColor", &dummyHud);
        params.setPtr("Depth", &dummyDep);
        params.setPtr("Output", &dummyOut);
        params.setPtr("UIColorAlpha", &dummyUi);
        params.setPtr("NoWarpMask", &dummyMask);
        params.setPtr("WarpPulse.WorldToViewMatrix", idMat);
        params.setPtr("WarpPulse.ViewToClipMatrix", perspMat);
        params.setPtr("WarpPulse.PrevRenderedViewToClipMatrix", perspMat);
        params.setPtr("WarpPulse.PrevRenderedWorldToViewMatrix", idMat);
        params.setI32("WarpPulse.DepthInverted", 1);
        vp.base.structType = sl::warppulse::kViewportHandleGuid;
        vp.base.structVersion = 1u;
        opts.base.structType = sl::warppulse::kWarpPulseOptionsGuid;
        opts.base.structVersion = 2u;
        hudData.resize(W * H * 4u);
        uiData.assign(W * H * 4u, 0.0f);
        depData.assign(W * H, 0.5f);
        maskData.assign(W * H, 0u);
        for (uint32_t y = 0; y < H; ++y) {
            for (uint32_t x = 0; x < W; ++x) {
                const size_t i = (static_cast<size_t>(y) * W + x) * 4u;
                hudData[i + 0] = 0.2f; hudData[i + 1] = 0.3f; hudData[i + 2] = 0.4f; hudData[i + 3] = 0.75f;
            }
        }
        hudData[(3u * W + 2u) * 4u + 0] = 1.0f;
        hudData[(3u * W + 2u) * 4u + 1] = 0.0f;
        hudData[(3u * W + 2u) * 4u + 2] = 0.0f;
        uiData[0] = 0.0f; uiData[1] = 1.0f; uiData[2] = 0.0f; uiData[3] = 0.5f;
        maskData[0] = 1u;
    }
};
FnNgxEvaluateNative g_fnNgxEvalNat = nullptr;
StackParams*        g_activeParams = nullptr;
warppulse::wrapper::D3D12NativeResourceBindings g_activeBindings{};
warppulse::wrapper::VulkanNativeResourceBindings g_activeVkBindings{};
uint32_t            g_lastNgxEvalRc = 0u;
static uint32_t NgxEvalBridge(void* cmdList, void* handle, const char* ) {
    if (!g_fnNgxEvalNat || !g_activeParams) return 0u;
    g_lastNgxEvalRc = g_fnNgxEvalNat(cmdList, handle, g_activeParams, &g_activeBindings);
    return g_lastNgxEvalRc;
}
static uint32_t NgxEvalBridgeVk(void* cmdBuf, void* handle, const char* ) {
    if (!g_fnNgxEvalNat || !g_activeParams) return 0u;
    g_lastNgxEvalRc = g_fnNgxEvalNat(cmdBuf, handle, g_activeParams, &g_activeVkBindings);
    return g_lastNgxEvalRc;
}
uint32_t AlignUp(uint32_t v, uint32_t a) { return (v + a - 1u) & ~(a - 1u); }
uint32_t CountDebugErrors(ID3D12Device* dev) {
    ComPtr<ID3D12InfoQueue> iq;
    if (FAILED(dev->QueryInterface(IID_PPV_ARGS(&iq))) || !iq) return 0u;
    const UINT64 count = iq->GetNumStoredMessages();
    uint32_t errs = 0u;
    for (UINT64 i = 0; i < count; ++i) {
        SIZE_T len = 0;
        iq->GetMessage(i, nullptr, &len);
        if (len == 0) continue;
        std::vector<uint8_t> buf(len);
        auto* msg = reinterpret_cast<D3D12_MESSAGE*>(buf.data());
        if (SUCCEEDED(iq->GetMessage(i, msg, &len))) {
            if (msg->Severity == D3D12_MESSAGE_SEVERITY_ERROR ||
                msg->Severity == D3D12_MESSAGE_SEVERITY_CORRUPTION) {
                ++errs;
                std::printf("  D3D12 ERROR: %s\n", msg->pDescription ? msg->pDescription : "(null)");
            }
        }
    }
    return errs;
}
void VerifyDistBundle(const fs::path& distDir) {
    std::error_code ec;
    CHECK(fs::is_directory(distDir, ec), "dist directory exists");
    int dllCount = 0;
    int dxilCount = 0;
    int spvCount = 0;
    int headerCount = 0;
    int forbiddenCount = 0;
    for (const auto& entry : fs::recursive_directory_iterator(distDir, ec)) {
        if (!entry.is_regular_file()) continue;
        const std::string name = entry.path().filename().string();
        std::string lower = name;
        std::transform(lower.begin(), lower.end(), lower.begin(),
                       [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        const std::string ext = entry.path().extension().string();
        std::string lowerExt = ext;
        std::transform(lowerExt.begin(), lowerExt.end(), lowerExt.begin(),
                       [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        if (lower == "warppulse_core.dll" || lower == "wp.warppulse.dll" ||
            lower == "wp.predict.dll" || lowerExt == ".ptx" || lowerExt == ".c") {
            ++forbiddenCount;
            std::printf("  FORBIDDEN FILE IN DIST: %s\n", name.c_str());
        } else if (lowerExt == ".dll") {
            ++dllCount;
        } else if (lowerExt == ".dxil") {
            ++dxilCount;
        } else if (lowerExt == ".spv") {
            ++spvCount;
        } else if (lowerExt == ".h") {
            ++headerCount;
        }
    }
    CHECK(dllCount == 4, "dist bundle contains exactly 4 DLLs (incl. warppulse_amd)");
    CHECK(dxilCount == 20 && spvCount == 20, "dist bundle contains 20 arch-tiered shader blobs (4 arch x 4 passes + 4 generic root)");
    CHECK(headerCount == 9, "dist bundle contains all 9 public headers (incl. warppulse_arch.h)");
    CHECK(forbiddenCount == 0, "dist bundle contains zero third-party DLLs, .ptx, or .c files");
}
void RunD3D12StackTest(const StackExports& ex, StackTestData& data,
                       const char* shaderDir, bool wantDebug) {
    constexpr uint32_t W = StackTestData::W;
    constexpr uint32_t H = StackTestData::H;
    ComPtr<IDXGIFactory4> factory;
    ComPtr<ID3D12Device> device;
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
                    device = cand;
                    break;
                }
            }
        }
    }
    CHECK(device != nullptr, "Created caller-owned D3D12 SM 6.6 device");
    if (!device) return;
    D3D12_COMMAND_QUEUE_DESC qd{}; qd.Type = D3D12_COMMAND_LIST_TYPE_DIRECT;
    ComPtr<ID3D12CommandQueue> queue;
    CHECK(SUCCEEDED(device->CreateCommandQueue(&qd, IID_PPV_ARGS(&queue))), "Created D3D12 command queue");
    CHECK(ex.fnNgxInitExt(device.Get(), queue.Get(), shaderDir) == 1u,
          "WarpPulse_InitExternalD3D12 succeeded");
    void* wpHandle = nullptr;
    CHECK(ex.fnNgxCreate(15u, &data.params, &wpHandle) == 1u && wpHandle != nullptr,
          "WP CreateFeature succeeded");
    CHECK(ex.fnPredictInit() == 1u, "warppulse_predict_plugin InitContext succeeded");
    CHECK(ex.fnLwInit(reinterpret_cast<void*>(ex.fnPredictShared),
                      reinterpret_cast<void*>(&NgxEvalBridge),
                      wpHandle) == 1u,
          "warppulse_warp_plugin InitContext succeeded");
    ComPtr<ID3D12CommandAllocator> alloc;
    ComPtr<ID3D12GraphicsCommandList> cmd;
    CHECK(SUCCEEDED(device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&alloc))) &&
          SUCCEEDED(device->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, alloc.Get(), nullptr, IID_PPV_ARGS(&cmd))),
          "Created command allocator and list");
    auto makeTex = [&](DXGI_FORMAT fmt, D3D12_RESOURCE_FLAGS fl, D3D12_RESOURCE_STATES st, ComPtr<ID3D12Resource>& out) {
        D3D12_HEAP_PROPERTIES hp{}; hp.Type = D3D12_HEAP_TYPE_DEFAULT;
        D3D12_RESOURCE_DESC rd{}; rd.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
        rd.Width = W; rd.Height = H; rd.DepthOrArraySize = 1; rd.MipLevels = 1;
        rd.Format = fmt; rd.SampleDesc.Count = 1; rd.Flags = fl;
        return SUCCEEDED(device->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &rd, st, nullptr, IID_PPV_ARGS(&out)));
    };
    auto makeBuf = [&](UINT64 sz, D3D12_HEAP_TYPE ht, D3D12_RESOURCE_STATES st, ComPtr<ID3D12Resource>& out) {
        D3D12_HEAP_PROPERTIES hp{}; hp.Type = ht;
        D3D12_RESOURCE_DESC rd{}; rd.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
        rd.Width = sz; rd.Height = 1; rd.DepthOrArraySize = 1; rd.MipLevels = 1;
        rd.SampleDesc.Count = 1; rd.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
        return SUCCEEDED(device->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &rd, st, nullptr, IID_PPV_ARGS(&out)));
    };
    auto uploadTex = [&](DXGI_FORMAT fmt, UINT bpp, const void* src, ComPtr<ID3D12Resource>& tex, ComPtr<ID3D12Resource>& stg) {
        makeTex(fmt, D3D12_RESOURCE_FLAG_NONE, D3D12_RESOURCE_STATE_COPY_DEST, tex);
        const UINT rb = W * bpp, pt = AlignUp(rb, D3D12_TEXTURE_DATA_PITCH_ALIGNMENT);
        makeBuf(static_cast<UINT64>(pt) * H, D3D12_HEAP_TYPE_UPLOAD, D3D12_RESOURCE_STATE_GENERIC_READ, stg);
        uint8_t* mp = nullptr;
        if (SUCCEEDED(stg->Map(0, nullptr, reinterpret_cast<void**>(&mp)))) {
            const auto* sb = static_cast<const uint8_t*>(src);
            for (uint32_t y = 0; y < H; ++y) std::memcpy(mp + static_cast<size_t>(y) * pt, sb + static_cast<size_t>(y) * rb, rb);
            stg->Unmap(0, nullptr);
        }
        D3D12_TEXTURE_COPY_LOCATION dLoc{}; dLoc.pResource = tex.Get(); dLoc.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
        D3D12_TEXTURE_COPY_LOCATION sLoc{}; sLoc.pResource = stg.Get(); sLoc.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
        sLoc.PlacedFootprint.Footprint = {fmt, W, H, 1, pt};
        cmd->CopyTextureRegion(&dLoc, 0, 0, 0, &sLoc, nullptr);
        D3D12_RESOURCE_BARRIER b{}; b.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
        b.Transition = {tex.Get(), D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES,
                        D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE};
        cmd->ResourceBarrier(1, &b);
    };
    ComPtr<ID3D12Resource> dHud, dUi, dDep, dMask, dOut, dRb;
    ComPtr<ID3D12Resource> sHud, sUi, sDep, sMask;
    const UINT outPitch = AlignUp(W * 16u, D3D12_TEXTURE_DATA_PITCH_ALIGNMENT);
    uploadTex(DXGI_FORMAT_R32G32B32A32_FLOAT, 16u, data.hudData.data(), dHud, sHud);
    uploadTex(DXGI_FORMAT_R32G32B32A32_FLOAT, 16u, data.uiData.data(), dUi, sUi);
    uploadTex(DXGI_FORMAT_R32_FLOAT, 4u, data.depData.data(), dDep, sDep);
    uploadTex(DXGI_FORMAT_R8_UINT, 1u, data.maskData.data(), dMask, sMask);
    makeTex(DXGI_FORMAT_R32G32B32A32_FLOAT, D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS,
            D3D12_RESOURCE_STATE_UNORDERED_ACCESS, dOut);
    makeBuf(static_cast<UINT64>(outPitch) * H, D3D12_HEAP_TYPE_READBACK, D3D12_RESOURCE_STATE_COPY_DEST, dRb);
    cmd->Close();
    {
        ID3D12CommandList* lists[1] = {cmd.Get()};
        queue->ExecuteCommandLists(1, lists);
        CHECK(ex.fnNgxWaitGpu(nullptr) == 1u, "Initial texture upload completed");
    }
    g_activeParams = &data.params;
    g_activeBindings = warppulse::wrapper::D3D12NativeResourceBindings{};
    g_activeBindings.hudless = dHud.Get();
    g_activeBindings.ui = dUi.Get();
    g_activeBindings.depth = dDep.Get();
    g_activeBindings.noWarpMask = dMask.Get();
    g_activeBindings.output = dOut.Get();
    g_activeBindings.scatterW = W;
    g_activeBindings.scatterH = H;
    CHECK(ex.slSetOpts(&data.vp, &data.opts) == sl::warppulse::Result::eOk, "slWarpPulseSetOptions returned eOk");
    auto runStackFrame = [&](uint32_t frameId, int isRendered, float* w2vMat, std::vector<float>& outPx) {
        StackFrameToken ft = MakeFrameToken(frameId);
        sl::predict::PredictCameraData cam{};
        cam.base.structType = sl::predict::kPredictCameraDataGuid;
        cam.base.structVersion = 1u;
        std::memcpy(&cam.worldToView, w2vMat, sizeof(float) * 16);
        std::memcpy(&cam.viewToClip, data.perspMat, sizeof(float) * 16);
        ex.slSetCam(nullptr, reinterpret_cast<sl::predict::IFrameToken*>(&ft), &cam);
        sl::predict::PredictPredictedCameraData pred{};
        ex.wpGetPred(nullptr, reinterpret_cast<sl::predict::IFrameToken*>(&ft), &pred);
        if (FAILED(alloc->Reset()) || FAILED(cmd->Reset(alloc.Get(), nullptr))) return false;
        data.params.setPtr("WarpPulse.WorldToViewMatrix", w2vMat);
        data.params.setI32("WarpPulse.IsRenderedFrame", isRendered);
        g_lastNgxEvalRc = 0u;
        const int32_t lwRc = ex.fnLwEval(cmd.Get(), frameId);
        const sl::warppulse::Result preRc = ex.slPreSub(queue.Get());
        if (lwRc != 0 || preRc != sl::warppulse::Result::eOk || g_lastNgxEvalRc != 1u) {
            cmd->Close();
            return false;
        }
        D3D12_RESOURCE_BARRIER ob{}; ob.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
        ob.Transition = {dOut.Get(), D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES,
                         D3D12_RESOURCE_STATE_UNORDERED_ACCESS, D3D12_RESOURCE_STATE_COPY_SOURCE};
        cmd->ResourceBarrier(1, &ob);
        D3D12_TEXTURE_COPY_LOCATION sc{}; sc.pResource = dOut.Get(); sc.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
        D3D12_TEXTURE_COPY_LOCATION dc{}; dc.pResource = dRb.Get(); dc.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
        dc.PlacedFootprint.Footprint = {DXGI_FORMAT_R32G32B32A32_FLOAT, W, H, 1, outPitch};
        cmd->CopyTextureRegion(&dc, 0, 0, 0, &sc, nullptr);
        D3D12_RESOURCE_BARRIER rb{}; rb.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
        rb.Transition = {dOut.Get(), D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES,
                         D3D12_RESOURCE_STATE_COPY_SOURCE, D3D12_RESOURCE_STATE_UNORDERED_ACCESS};
        cmd->ResourceBarrier(1, &rb);
        if (FAILED(cmd->Close())) return false;
        ID3D12CommandList* lists[1] = {cmd.Get()};
        queue->ExecuteCommandLists(1, lists);
        if (ex.fnNgxWaitGpu(nullptr) != 1u) return false;
        uint8_t* mp = nullptr; D3D12_RANGE rr{0, static_cast<SIZE_T>(outPitch) * H};
        if (FAILED(dRb->Map(0, &rr, reinterpret_cast<void**>(&mp)))) return false;
        outPx.resize(W * H * 4u);
        for (uint32_t y = 0; y < H; ++y) {
            std::memcpy(outPx.data() + static_cast<size_t>(y) * W * 4u,
                        mp + static_cast<size_t>(y) * outPitch, W * 16u);
        }
        D3D12_RANGE wr{0, 0}; dRb->Unmap(0, &wr);
        return true;
    };
    std::vector<float> px1, px2, px3;
    const bool f1Ok = runStackFrame(1u, 1, data.idMat, px1);
    const bool f2Ok = runStackFrame(2u, 0, data.yaw1Deg, px2);
    const bool f3Ok = runStackFrame(3u, 0, data.yaw10Deg, px3);
    CHECK(f1Ok && Near(px1[(3u * W + 2u) * 4u + 0], 1.0f) && Near(px1[1], 0.65f) && Near(px1[3], 0.75f),
          "3-DLL Frame 1 (Pass 2) preserves marker, UI composite, and alpha");
    CHECK(f2Ok && Near(px2[1], 0.65f) && Near(px2[3], 0.75f),
          "3-DLL Frame 2 (Pass 3 <2 deg) preserves NoWarpMask UI and alpha");
    bool f3Finite = true;
    for (float v : px3) if (!std::isfinite(v)) f3Finite = false;
    CHECK(f3Ok && f3Finite && Near(px3[3], 0.75f),
          "3-DLL Frame 3 (Pass 0+1 >5 deg) produces all-finite output & preserves alpha");
    struct StackStats {
        int32_t  pclMarkers   = 0;
        int32_t  fenceWaits   = 0;
        int32_t  wpEvals     = 0;
        uint32_t hasHandshake = 0u;
    } stats{};
    ex.fnLwStats(&stats.pclMarkers, &stats.fenceWaits, &stats.wpEvals, &stats.hasHandshake);
    CHECK(stats.hasHandshake == 1u, "Live wp.predict -> wp.warppulse shared-data handshake succeeded");
    CHECK(stats.pclMarkers >= 12 && stats.fenceWaits == 3 && stats.wpEvals == 3,
          "WarpLink telemetry/fence/eval counters match 3 frames");
    CHECK(ex.fnNgxRelease(wpHandle) == 1u, "WP ReleaseFeature succeeded");
    ex.fnLwShut();
    ex.fnPredictShut();
    ex.fnNgxShut();
    if (wantDebug) {
        CHECK(CountDebugErrors(device.Get()) == 0u, "D3D12 debug layer reported 0 errors");
    }
    ComPtr<ID3D12Fence> postFence;
    HANDLE ev = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    const bool alive = SUCCEEDED(device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&postFence))) &&
                       ev != nullptr &&
                       SUCCEEDED(queue->Signal(postFence.Get(), 1)) &&
                       SUCCEEDED(postFence->SetEventOnCompletion(1, ev)) &&
                       WaitForSingleObject(ev, 5000u) == WAIT_OBJECT_0;
    if (ev) CloseHandle(ev);
    CHECK(alive, "Caller-owned D3D12 device/queue remain valid after 3-DLL shutdown");
}
void RunVulkanStackTest(const StackExports& ex, StackTestData& data, const char* shaderDir) {
    constexpr uint32_t W = StackTestData::W;
    constexpr uint32_t H = StackTestData::H;
    VkApplicationInfo ai{VK_STRUCTURE_TYPE_APPLICATION_INFO, nullptr, "warplink_stack_vk", 1, nullptr, 0, VK_API_VERSION_1_3};
    VkInstanceCreateInfo ici{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO, nullptr, 0, &ai, 0, nullptr, 0, nullptr};
    VkInstance vkInst = VK_NULL_HANDLE;
    if (vkCreateInstance(&ici, nullptr, &vkInst) != VK_SUCCESS) return;
    uint32_t pdCount = 0;
    vkEnumeratePhysicalDevices(vkInst, &pdCount, nullptr);
    std::vector<VkPhysicalDevice> pds(pdCount);
    if (pdCount > 0) vkEnumeratePhysicalDevices(vkInst, &pdCount, pds.data());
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
    if (chosenPd == VK_NULL_HANDLE) {
        vkDestroyInstance(vkInst, nullptr);
        return;
    }
    float prio = 1.0f;
    VkDeviceQueueCreateInfo qci{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO, nullptr, 0, chosenQf, 1, &prio};
    VkPhysicalDeviceVulkan12Features en12{};
    en12.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES;
    en12.shaderBufferInt64Atomics = VK_TRUE;
    VkPhysicalDeviceFeatures2 en2{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2, &en12, {}};
    en2.features.shaderInt64 = VK_TRUE;
    VkDeviceCreateInfo dci{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO, &en2, 0, 1, &qci, 0, nullptr, 0, nullptr, nullptr};
    VkDevice vkDev = VK_NULL_HANDLE;
    if (vkCreateDevice(chosenPd, &dci, nullptr, &vkDev) != VK_SUCCESS) {
        vkDestroyInstance(vkInst, nullptr);
        return;
    }
    VkQueue vkQ = VK_NULL_HANDLE;
    vkGetDeviceQueue(vkDev, chosenQf, 0, &vkQ);
    CHECK(ex.fnNgxInitExtVk(chosenPd, vkDev, vkQ, chosenQf, shaderDir) == 1u,
          "Vulkan WarpPulse_InitExternalVulkan succeeded");
    void* vkNgxHandle = nullptr;
    CHECK(ex.fnNgxCreate(15u, &data.params, &vkNgxHandle) == 1u && vkNgxHandle != nullptr,
          "Vulkan WP CreateFeature succeeded");
    CHECK(ex.fnPredictInit() == 1u, "Vulkan warppulse_predict_plugin InitContext succeeded");
    CHECK(ex.fnLwInit(reinterpret_cast<void*>(ex.fnPredictShared),
                      reinterpret_cast<void*>(&NgxEvalBridgeVk),
                      vkNgxHandle) == 1u,
          "Vulkan warppulse_warp_plugin InitContext succeeded");
    CHECK(ex.slSetOpts(&data.vp, &data.opts) == sl::warppulse::Result::eOk,
          "Vulkan slWarpPulseSetOptions returned eOk");
    auto findMem = [&](uint32_t filter, VkMemoryPropertyFlags props) -> uint32_t {
        VkPhysicalDeviceMemoryProperties mp{};
        vkGetPhysicalDeviceMemoryProperties(chosenPd, &mp);
        for (uint32_t i = 0; i < mp.memoryTypeCount; ++i) {
            if ((filter & (1u << i)) != 0u && (mp.memoryTypes[i].propertyFlags & props) == props) return i;
        }
        return UINT32_MAX;
    };
    auto makeVkBuf = [&](VkDeviceSize sz, VkBufferUsageFlags usage, VkMemoryPropertyFlags props,
                         VkBuffer& b, VkDeviceMemory& m) {
        VkBufferCreateInfo bi{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, nullptr, 0, sz, usage, VK_SHARING_MODE_EXCLUSIVE, 0, nullptr};
        if (vkCreateBuffer(vkDev, &bi, nullptr, &b) != VK_SUCCESS) return false;
        VkMemoryRequirements mr{}; vkGetBufferMemoryRequirements(vkDev, b, &mr);
        const uint32_t mt = findMem(mr.memoryTypeBits, props);
        if (mt == UINT32_MAX) return false;
        VkMemoryAllocateInfo mai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, nullptr, mr.size, mt};
        if (vkAllocateMemory(vkDev, &mai, nullptr, &m) != VK_SUCCESS) return false;
        vkBindBufferMemory(vkDev, b, m, 0);
        return true;
    };
    struct VkTex { VkImage img = VK_NULL_HANDLE; VkDeviceMemory mem = VK_NULL_HANDLE; VkImageView view = VK_NULL_HANDLE; VkBuffer stg = VK_NULL_HANDLE; VkDeviceMemory stgMem = VK_NULL_HANDLE; };
    auto makeImg = [&](VkFormat fmt, VkImageUsageFlags usage, VkTex& o) {
        VkImageCreateInfo ii{}; ii.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
        ii.imageType = VK_IMAGE_TYPE_2D; ii.format = fmt; ii.extent = {W, H, 1u};
        ii.mipLevels = 1; ii.arrayLayers = 1; ii.samples = VK_SAMPLE_COUNT_1_BIT;
        ii.tiling = VK_IMAGE_TILING_OPTIMAL; ii.usage = usage; ii.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
        if (vkCreateImage(vkDev, &ii, nullptr, &o.img) != VK_SUCCESS) return false;
        VkMemoryRequirements mr{}; vkGetImageMemoryRequirements(vkDev, o.img, &mr);
        const uint32_t mt = findMem(mr.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
        if (mt == UINT32_MAX) return false;
        VkMemoryAllocateInfo mai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, nullptr, mr.size, mt};
        if (vkAllocateMemory(vkDev, &mai, nullptr, &o.mem) != VK_SUCCESS) return false;
        vkBindImageMemory(vkDev, o.img, o.mem, 0);
        VkImageViewCreateInfo vi{}; vi.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
        vi.image = o.img; vi.viewType = VK_IMAGE_VIEW_TYPE_2D; vi.format = fmt;
        vi.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        return vkCreateImageView(vkDev, &vi, nullptr, &o.view) == VK_SUCCESS;
    };
    auto vkBarrier = [&](VkCommandBuffer cb, VkImage img, VkImageLayout ol, VkImageLayout nl,
                         VkAccessFlags sa, VkAccessFlags da, VkPipelineStageFlags ss, VkPipelineStageFlags ds) {
        VkImageMemoryBarrier b{}; b.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
        b.oldLayout = ol; b.newLayout = nl; b.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED; b.image = img;
        b.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        b.srcAccessMask = sa; b.dstAccessMask = da;
        vkCmdPipelineBarrier(cb, ss, ds, 0, 0, nullptr, 0, nullptr, 1, &b);
    };
    auto uploadVkTex = [&](VkCommandBuffer cb, VkFormat fmt, uint32_t bpp, const void* src, VkTex& o) {
        const VkDeviceSize bytes = static_cast<VkDeviceSize>(W) * H * bpp;
        makeVkBuf(bytes, VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                  VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, o.stg, o.stgMem);
        void* p = nullptr;
        if (vkMapMemory(vkDev, o.stgMem, 0, bytes, 0, &p) == VK_SUCCESS) {
            std::memcpy(p, src, static_cast<size_t>(bytes));
            vkUnmapMemory(vkDev, o.stgMem);
        }
        makeImg(fmt, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, o);
        vkBarrier(cb, o.img, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                  0, VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);
        VkBufferImageCopy r{}; r.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}; r.imageExtent = {W, H, 1u};
        vkCmdCopyBufferToImage(cb, o.stg, o.img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &r);
        vkBarrier(cb, o.img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                  VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT,
                  VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
    };
    VkTex vTex[4]{}, vOut{};
    VkBuffer vRbBuf = VK_NULL_HANDLE;
    VkDeviceMemory vRbMem = VK_NULL_HANDLE;
    const VkDeviceSize rbBytes = static_cast<VkDeviceSize>(W) * H * 16u;
    VkCommandPool vPool = VK_NULL_HANDLE;
    VkCommandPoolCreateInfo vcpci{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO, nullptr,
                                  VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT, chosenQf};
    bool vOk = (vkCreateCommandPool(vkDev, &vcpci, nullptr, &vPool) == VK_SUCCESS);
    VkCommandBuffer vCmd = VK_NULL_HANDLE;
    if (vOk) {
        VkCommandBufferAllocateInfo vcbai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, nullptr, vPool,
                                          VK_COMMAND_BUFFER_LEVEL_PRIMARY, 1};
        vOk = (vkAllocateCommandBuffers(vkDev, &vcbai, &vCmd) == VK_SUCCESS);
    }
    if (vOk) {
        VkCommandBufferBeginInfo vbi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO, nullptr,
                                     VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT, nullptr};
        vkBeginCommandBuffer(vCmd, &vbi);
        uploadVkTex(vCmd, VK_FORMAT_R32G32B32A32_SFLOAT, 16u, data.hudData.data(), vTex[0]);
        uploadVkTex(vCmd, VK_FORMAT_R32G32B32A32_SFLOAT, 16u, data.uiData.data(), vTex[1]);
        uploadVkTex(vCmd, VK_FORMAT_R32_SFLOAT, 4u, data.depData.data(), vTex[2]);
        uploadVkTex(vCmd, VK_FORMAT_R8_UINT, 1u, data.maskData.data(), vTex[3]);
        makeImg(VK_FORMAT_R32G32B32A32_SFLOAT, VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT, vOut);
        vkBarrier(vCmd, vOut.img, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_GENERAL,
                  0, VK_ACCESS_SHADER_WRITE_BIT, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
        makeVkBuf(rbBytes, VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                  VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, vRbBuf, vRbMem);
        vkEndCommandBuffer(vCmd);
        vOk = (ex.fnNgxWaitGpu(vCmd) == 1u);
    }
    CHECK(vOk, "Vulkan initial texture upload completed");
    g_activeVkBindings = warppulse::wrapper::VulkanNativeResourceBindings{};
    g_activeVkBindings.hudlessView = vTex[0].view;
    g_activeVkBindings.uiView = vTex[1].view;
    g_activeVkBindings.depthView = vTex[2].view;
    g_activeVkBindings.noWarpMaskView = vTex[3].view;
    g_activeVkBindings.outputView = vOut.view;
    g_activeVkBindings.scatterW = W;
    g_activeVkBindings.scatterH = H;
    auto runVkStackFrame = [&](uint32_t frameId, int isRendered, float* w2vMat, std::vector<float>& outPx) {
        StackFrameToken ft = MakeFrameToken(frameId);
        sl::predict::PredictCameraData cam{};
        cam.base.structType = sl::predict::kPredictCameraDataGuid;
        cam.base.structVersion = 1u;
        std::memcpy(&cam.worldToView, w2vMat, sizeof(float) * 16);
        std::memcpy(&cam.viewToClip, data.perspMat, sizeof(float) * 16);
        ex.slSetCam(nullptr, reinterpret_cast<sl::predict::IFrameToken*>(&ft), &cam);
        sl::predict::PredictPredictedCameraData pred{};
        ex.wpGetPred(nullptr, reinterpret_cast<sl::predict::IFrameToken*>(&ft), &pred);
        vkResetCommandBuffer(vCmd, 0);
        VkCommandBufferBeginInfo vbi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO, nullptr,
                                     VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT, nullptr};
        vkBeginCommandBuffer(vCmd, &vbi);
        data.params.setPtr("WarpPulse.WorldToViewMatrix", w2vMat);
        data.params.setI32("WarpPulse.IsRenderedFrame", isRendered);
        g_lastNgxEvalRc = 0u;
        const int32_t lwRc = ex.fnLwEval(vCmd, frameId);
        const sl::warppulse::Result preRc = ex.slPreSub(vkQ);
        if (lwRc != 0 || preRc != sl::warppulse::Result::eOk || g_lastNgxEvalRc != 1u) {
            vkEndCommandBuffer(vCmd);
            return false;
        }
        vkBarrier(vCmd, vOut.img, VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                  VK_ACCESS_SHADER_WRITE_BIT, VK_ACCESS_TRANSFER_READ_BIT,
                  VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);
        VkBufferImageCopy r{}; r.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}; r.imageExtent = {W, H, 1u};
        vkCmdCopyImageToBuffer(vCmd, vOut.img, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, vRbBuf, 1, &r);
        vkBarrier(vCmd, vOut.img, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_LAYOUT_GENERAL,
                  VK_ACCESS_TRANSFER_READ_BIT, VK_ACCESS_SHADER_WRITE_BIT,
                  VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
        vkEndCommandBuffer(vCmd);
        if (ex.fnNgxWaitGpu(vCmd) != 1u) return false;
        void* p = nullptr;
        if (vkMapMemory(vkDev, vRbMem, 0, rbBytes, 0, &p) != VK_SUCCESS) return false;
        outPx.resize(W * H * 4u);
        std::memcpy(outPx.data(), p, static_cast<size_t>(rbBytes));
        vkUnmapMemory(vkDev, vRbMem);
        return true;
    };
    std::vector<float> vp1, vp2, vp3;
    const bool vf1Ok = runVkStackFrame(1u, 1, data.idMat, vp1);
    const bool vf2Ok = runVkStackFrame(2u, 0, data.yaw1Deg, vp2);
    const bool vf3Ok = runVkStackFrame(3u, 0, data.yaw10Deg, vp3);
    CHECK(vf1Ok && Near(vp1[(3u * W + 2u) * 4u + 0], 1.0f) && Near(vp1[1], 0.65f) && Near(vp1[3], 0.75f),
          "Vulkan 3-DLL Frame 1 (Pass 2) preserves marker, UI composite, and alpha");
    CHECK(vf2Ok && Near(vp2[1], 0.65f) && Near(vp2[3], 0.75f),
          "Vulkan 3-DLL Frame 2 (Pass 3 <2 deg) preserves NoWarpMask UI and alpha");
    bool vf3Finite = true;
    for (float v : vp3) if (!std::isfinite(v)) vf3Finite = false;
    CHECK(vf3Ok && vf3Finite && Near(vp3[3], 0.75f),
          "Vulkan 3-DLL Frame 3 (Pass 0+1 >5 deg) produces all-finite output & preserves alpha");
    struct VkStackStats {
        int32_t  pcl = 0;
        int32_t  fw  = 0;
        int32_t  wp = 0;
        uint32_t hs  = 0u;
    } vstats{};
    ex.fnLwStats(&vstats.pcl, &vstats.fw, &vstats.wp, &vstats.hs);
    CHECK(vstats.hs == 1u, "Vulkan live wp.predict -> wp.warppulse shared-data handshake succeeded");
    CHECK(vstats.pcl >= 12 && vstats.fw == 3 && vstats.wp == 3,
          "Vulkan WarpLink telemetry/fence/eval counters match 3 frames");
    CHECK(ex.fnNgxRelease(vkNgxHandle) == 1u, "Vulkan WP ReleaseFeature succeeded");
    ex.fnLwShut();
    ex.fnPredictShut();
    ex.fnNgxShut();
    VkFence vPostFence = VK_NULL_HANDLE;
    VkFenceCreateInfo fci{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO, nullptr, 0};
    const bool vAlive = (vkQueueWaitIdle(vkQ) == VK_SUCCESS) &&
                        (vkCreateFence(vkDev, &fci, nullptr, &vPostFence) == VK_SUCCESS);
    if (vPostFence != VK_NULL_HANDLE) vkDestroyFence(vkDev, vPostFence, nullptr);
    CHECK(vAlive, "Caller-owned Vulkan device/queue remain valid after 3-DLL shutdown");
    auto destroyVkTex = [&](VkTex& o) {
        if (o.view) vkDestroyImageView(vkDev, o.view, nullptr);
        if (o.img) vkDestroyImage(vkDev, o.img, nullptr);
        if (o.mem) vkFreeMemory(vkDev, o.mem, nullptr);
        if (o.stg) vkDestroyBuffer(vkDev, o.stg, nullptr);
        if (o.stgMem) vkFreeMemory(vkDev, o.stgMem, nullptr);
    };
    for (int i = 0; i < 4; ++i) destroyVkTex(vTex[i]);
    destroyVkTex(vOut);
    if (vRbBuf) vkDestroyBuffer(vkDev, vRbBuf, nullptr);
    if (vRbMem) vkFreeMemory(vkDev, vRbMem, nullptr);
    if (vPool) vkDestroyCommandPool(vkDev, vPool, nullptr);
    vkDestroyDevice(vkDev, nullptr);
    vkDestroyInstance(vkInst, nullptr);
}
}
int main(int argc, char** argv) {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    bool useDist = false;
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--dist") == 0) useDist = true;
    }
    std::printf("================================================================\n");
    std::printf("warplink_stack_dll_tests — 3-DLL dynamic-loader E2E (%s)\n",
                useDist ? "dist bundle" : "build dir");
    std::printf("================================================================\n");
    char dbgEnv[16]{};
    const bool wantDebug = (GetEnvironmentVariableA("WARPPULSE_D3D12_DEBUG", dbgEnv, sizeof(dbgEnv)) > 0 && dbgEnv[0] == '1');
    if (wantDebug) {
        ComPtr<ID3D12Debug> dbg;
        if (SUCCEEDED(D3D12GetDebugInterface(IID_PPV_ARGS(&dbg))) && dbg) {
            dbg->EnableDebugLayer();
        }
    }
    std::string predictPath = SL_PREDICT_CLEANROOM_DLL_PATH;
    std::string lwPath     = SL_WARPPULSE_CLEANROOM_DLL_PATH;
    std::string wpPath    = WARPPULSE_CLEANROOM_DLL_PATH;
    std::string shaderDir  = WARPPULSE_SHADER_DIR;
    HMODULE hPredict = nullptr;
    HMODULE hLw     = nullptr;
    HMODULE hNgx    = nullptr;
    if (useDist) {
        const fs::path distDir = fs::path(WARPPULSE_DIST_DIR);
        VerifyDistBundle(distDir);
        predictPath = (distDir / "warppulse_predict_plugin.dll").string();
        lwPath     = (distDir / "warppulse_warp_plugin.dll").string();
        wpPath    = (distDir / "warppulse.dll").string();
        shaderDir  = (distDir / "shaders").string();
        const DWORD flags = LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32;
        hPredict = LoadLibraryExA(predictPath.c_str(), nullptr, flags);
        hLw     = LoadLibraryExA(lwPath.c_str(), nullptr, flags);
        hNgx    = LoadLibraryExA(wpPath.c_str(), nullptr, flags);
    } else {
        hPredict = LoadLibraryA(predictPath.c_str());
        hLw     = LoadLibraryA(lwPath.c_str());
        hNgx    = LoadLibraryA(wpPath.c_str());
    }
    CHECK(hPredict && hLw && hNgx, "Loaded all 3  DLLs");
    if (!hPredict || !hLw || !hNgx) return 1;
    StackExports ex{};
    ex.fnPredictGetFn  = reinterpret_cast<FnGetPluginFn>(GetProcAddress(hPredict, "wpGetPluginFunction"));
    ex.fnPredictInit   = reinterpret_cast<FnPredictInit>(GetProcAddress(hPredict, "WarpPulse_Predict_InitContext"));
    ex.fnPredictShared = reinterpret_cast<FnPredictGetShared>(GetProcAddress(hPredict, "WarpPulse_Predict_GetInternalSharedData"));
    ex.fnPredictShut   = reinterpret_cast<FnPredictShut>(GetProcAddress(hPredict, "WarpPulse_Predict_ShutdownContext"));
    ex.fnLwGetFn      = reinterpret_cast<FnGetPluginFn>(GetProcAddress(hLw, "wpGetPluginFunction"));
    ex.fnLwInit       = reinterpret_cast<FnLwInit>(GetProcAddress(hLw, "WarpPulse_Warp_InitContext"));
    ex.fnLwEval       = reinterpret_cast<FnLwEval>(GetProcAddress(hLw, "WarpPulse_Warp_Evaluate"));
    ex.fnLwStats      = reinterpret_cast<FnLwGetStats>(GetProcAddress(hLw, "WarpPulse_Warp_GetStats"));
    ex.fnLwShut       = reinterpret_cast<FnLwShut>(GetProcAddress(hLw, "WarpPulse_Warp_ShutdownContext"));
    ex.fnNgxInitExt   = reinterpret_cast<FnNgxInitExtD3D12>(GetProcAddress(hNgx, "WarpPulse_InitExternalD3D12"));
    ex.fnNgxInitExtVk = reinterpret_cast<FnNgxInitExtVulkan>(GetProcAddress(hNgx, "WarpPulse_InitExternalVulkan"));
    ex.fnNgxCreate    = reinterpret_cast<FnNgxCreateFeature>(GetProcAddress(hNgx, "WarpPulse_CreateFeature"));
    ex.fnNgxEvalNat   = reinterpret_cast<FnNgxEvaluateNative>(GetProcAddress(hNgx, "WarpPulse_EvaluateFeatureNative"));
    ex.fnNgxRelease   = reinterpret_cast<FnNgxReleaseFeature>(GetProcAddress(hNgx, "WarpPulse_ReleaseFeature"));
    ex.fnNgxWaitGpu   = reinterpret_cast<FnNgxWaitForGpu>(GetProcAddress(hNgx, "WarpPulse_WaitForGpu"));
    ex.fnNgxShut      = reinterpret_cast<FnNgxShutdown>(GetProcAddress(hNgx, "WarpPulse_Shutdown"));
    g_fnNgxEvalNat    = ex.fnNgxEvalNat;
    CHECK(ex.fnPredictGetFn && ex.fnPredictInit && ex.fnPredictShared && ex.fnPredictShut &&
          ex.fnLwGetFn && ex.fnLwInit && ex.fnLwEval && ex.fnLwStats && ex.fnLwShut &&
          ex.fnNgxInitExt && ex.fnNgxInitExtVk && ex.fnNgxCreate && ex.fnNgxEvalNat &&
          ex.fnNgxRelease && ex.fnNgxWaitGpu && ex.fnNgxShut,
          "Resolved all exports across the 3  DLLs");
    ex.slSetCam  = reinterpret_cast<FnSetCam>(ex.fnPredictGetFn("slPredictSetCameraData"));
    ex.wpGetPred = reinterpret_cast<FnGetPred>(ex.fnPredictGetFn("slPredictGetPredictedCameraData"));
    ex.slSetOpts = reinterpret_cast<FnSetOpts>(ex.fnLwGetFn("slWarpPulseSetOptions"));
    ex.slPreSub  = reinterpret_cast<FnPreSub>(ex.fnLwGetFn("slWarpPulsePreSubmit"));
    CHECK(ex.slSetCam && ex.wpGetPred && ex.slSetOpts && ex.slPreSub,
          "Resolved WarpLink plugin functions via wpGetPluginFunction");
    StackTestData data;
    RunD3D12StackTest(ex, data, shaderDir.c_str(), wantDebug);
    RunVulkanStackTest(ex, data, shaderDir.c_str());
    CHECK(FreeLibrary(hNgx) != 0, "FreeLibrary(warppulse.dll) succeeded");
    CHECK(FreeLibrary(hLw) != 0, "FreeLibrary(warppulse_warp_plugin.dll) succeeded");
    CHECK(FreeLibrary(hPredict) != 0, "FreeLibrary(warppulse_predict_plugin.dll) succeeded");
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
