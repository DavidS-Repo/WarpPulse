#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#include "warppulse_backend_d3d12.h"
#include "warppulse_backend_vulkan.h"
#include "warppulse_interfaces.h"
#include "warppulse_matrix.h"
#include "warppulse_params.h"
#include "warppulse_types.h"
#include "warppulse_registry.h"
#include "warppulse_runtime_adapter.h"
#include "warppulse_warp_ref.h"
#include "warppulse_warp_plugin.h"
#include "warppulse_warp_stubs.h"
#include "warppulse_predict_plugin.h"
#include "warppulse_predict_stubs.h"
namespace warppulse::wp {
uint32_t gInstanceCounter = 0x2000u;
WPWarpPulseCore* WPWarpPulseCore_ctor(WPWarpPulseCore* self, uint32_t deviceType);
uint32_t WPWarpPulse_CreateFeature(WPWarpPulseCore* core,
                                   uint32_t cmdListId,
                                   uint32_t featureId,
                                   void* paramBlock,
                                   WPParameter* params,
                                   FeatureHandle* outHandle);
uint32_t WPWarpPulse_EvaluateFeature(WPWarpPulseCore* core,
                                     void* cmdList,
                                     const FeatureRegistryKey* handleKey,
                                     WPParameter* params);
void     FeatureRegistry_Clear(RegistryBase* registry);
void     FeatureRegistry_Destroy(RegistryBase* registry);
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
bool Near(float a, float b, float eps = 1e-4f) {
    return std::fabs(a - b) <= eps;
}
void SetIdentity(float m[16]) {
    for (int i = 0; i < 16; ++i) {
        m[i] = (i % 5 == 0) ? 1.0f : 0.0f;
    }
}
void MakeYawRotation(float rad, float m[16]) {
    SetIdentity(m);
    const float c = std::cos(rad);
    const float s = std::sin(rad);
    m[0]  = c;
    m[2]  = s;
    m[8]  = -s;
    m[10] = c;
}
void MakePerspectiveMatrix(float m[16]) {
    std::memset(m, 0, sizeof(float) * 16);
    m[0]  = 1.0f;
    m[5]  = 1.0f;
    m[10] = 100.0f / 99.9f;
    m[11] = 1.0f;
    m[14] = -10.0f / 99.9f;
    m[15] = 0.0f;
}
struct E2EFrameToken {
    void** vtable;
    sl::predict::BaseStructure base;
    uint32_t frameId;
};
static uint32_t E2EGetFrameIndex(sl::predict::IFrameToken* self) {
    return reinterpret_cast<E2EFrameToken*>(self)->frameId;
}
static void* g_e2eFtVtbl[1] = { reinterpret_cast<void*>(&E2EGetFrameIndex) };
static E2EFrameToken MakeE2EFrameToken(uint32_t id) {
    E2EFrameToken ft{};
    ft.vtable = g_e2eFtVtbl;
    ft.base.structType = sl::predict::kFrameTokenGuid;
    ft.base.structVersion = 1u;
    ft.frameId = id;
    return ft;
}
static int32_t MockPredictSetMarker(sl::predict::ICompute*, uint32_t, uint32_t) {
    return 0;
}
struct ParamEntry {
    std::string key;
    int32_t     i32 = 0;
    uint32_t    u32 = 0;
    float       f32 = 0.0f;
    void*       ptr = nullptr;
    int         kind = 0;
};
struct E2EParams : warppulse::wp::WPParameter {
    std::vector<ParamEntry> entries;
    ParamEntry* find(const char* name) {
        for (auto& e : entries) {
            if (e.key == name) return &e;
        }
        return nullptr;
    }
    const ParamEntry* find(const char* name) const {
        for (const auto& e : entries) {
            if (e.key == name) return &e;
        }
        return nullptr;
    }
    void setI32(const char* name, int32_t v) {
        if (auto* e = find(name)) { e->i32 = v; e->kind = 1; return; }
        entries.push_back(ParamEntry{name, v, 0, 0.0f, nullptr, 1});
    }
    void setU32(const char* name, uint32_t v) {
        if (auto* e = find(name)) { e->u32 = v; e->kind = 2; return; }
        entries.push_back(ParamEntry{name, 0, v, 0.0f, nullptr, 2});
    }
    void setF32(const char* name, float v) {
        if (auto* e = find(name)) { e->f32 = v; e->kind = 3; return; }
        entries.push_back(ParamEntry{name, 0, 0, v, nullptr, 3});
    }
    void setPtr(const char* name, void* v) {
        if (auto* e = find(name)) { e->ptr = v; e->kind = 4; return; }
        entries.push_back(ParamEntry{name, 0, 0, 0.0f, v, 4});
    }
    int GetByName(const char* name, void* out) override {
        const ParamEntry* e = find(name);
        if (!e) return 0;
        switch (e->kind) {
            case 1: *static_cast<int32_t*>(out)  = e->i32; return 1;
            case 2: *static_cast<uint32_t*>(out) = e->u32; return 1;
            case 3: *static_cast<float*>(out)    = e->f32; return 1;
            case 4: *static_cast<void**>(out)    = e->ptr; return 1;
            default: return 0;
        }
    }
};
struct E2EService {
    void** vtable = nullptr;
    int    createCalls = 0;
    void*  dummyGpuObj = reinterpret_cast<void*>(static_cast<uintptr_t>(0x12345678));
};
static int32_t MockOnRelease(void*, void*) { return 0; }
static int32_t MockOnCreate(void* self, void*, void*) {
    ++static_cast<E2EService*>(self)->createCalls;
    return 0;
}
static int32_t MockEnsureGpuObj(void* self, void** outObj) {
    auto* s = static_cast<E2EService*>(self);
    *outObj = s->dummyGpuObj;
    return 0;
}
static int32_t g_pclMarkerCalls = 0;
static int32_t g_waitFenceCalls = 0;
static int32_t g_wpEvalCalls   = 0;
static warppulse::wp::WPWarpPulseCore* g_e2eNgxCore   = nullptr;
static warppulse::wp::FeatureHandle    g_e2eNgxHandle = nullptr;
static E2EParams*                      g_e2eNgxParams = nullptr;
static void MockPclStatsMarker(uint32_t, int32_t) {
    ++g_pclMarkerCalls;
}
static int32_t BridgePredictGetSharedData(sl::warppulse::PredictInternalSharedData* out, void*) {
    if (out == nullptr) {
        return 1;
    }
    sl::predict::PredictInternalSharedData rShared{};
    rShared.base.next          = nullptr;
    rShared.base.structType    = sl::predict::kPredictInternalSharedDataGuid;
    rShared.base.structVersion = 6u;
    const int32_t status = sl::predict::Predict_GetInternalSharedData(&rShared);
    if (status != 0) {
        return status;
    }
    out->fnSlot20 = rShared.fnSlot20;
    out->fnSlot28 = rShared.fnSlot28;
    out->fnSlot40 = rShared.fnSlot48;
    return 0;
}
static bool MockGetPointerParam(void*, const char*, void** outPtr) {
    *outPtr = reinterpret_cast<void*>(&BridgePredictGetSharedData);
    return true;
}
static int32_t MockSetPclMarker(void*, uint32_t, int32_t) {
    ++g_pclMarkerCalls;
    return 0;
}
static int32_t MockWaitForFence(void*, void*, uint64_t, const void*) {
    ++g_waitFenceCalls;
    return 0;
}
struct MockObj { void** vtable; };
static void MockSetVoidPointer(void*, const char*, void*) {}
static MockObj* g_mockNgxParamsObj = nullptr;
static uint32_t MockNgxEvaluateFeature(void* cmdList, void*, const char*) {
    ++g_wpEvalCalls;
    if (g_e2eNgxCore != nullptr && g_e2eNgxHandle != nullptr && g_e2eNgxParams != nullptr) {
        warppulse::wp::FeatureRegistryKey bogusKey{};
        const uint32_t rc = warppulse::wp::WPWarpPulse_EvaluateFeature(
            g_e2eNgxCore, cmdList, &bogusKey, g_e2eNgxParams);
        return rc;
    }
    return 1u;
}
}
static void TestE2E_FullFourLayerChain() {
    Section("[E1] Layer 1 (wp.predict) -> Layer 2 (wp.warppulse) -> Layer 3 (warppulse) -> Layer 4 (warp_ref)");
    sl::predict::PredictContext rCtx{};
    sl::predict::CameraRingEntry<sl::predict::PredictCameraData>
        camSlots[sl::predict::kCameraRingSize]{};
    sl::predict::CameraRingEntry<sl::predict::PredictPredictedCameraData>
        predSlots[sl::predict::kCameraRingSize]{};
    rCtx.cameraRing.first = camSlots;
    rCtx.cameraRing.last  = camSlots + sl::predict::kCameraRingSize;
    rCtx.cameraRing.end   = camSlots + sl::predict::kCameraRingSize;
    rCtx.predictedCameraRing.first = predSlots;
    rCtx.predictedCameraRing.last  = predSlots + sl::predict::kCameraRingSize;
    rCtx.predictedCameraRing.end   = predSlots + sl::predict::kCameraRingSize;
    void* predictCompVt[84]{};
    predictCompVt[0x298 / 8] = reinterpret_cast<void*>(&MockPredictSetMarker);
    MockObj predictCompObj{ predictCompVt };
    rCtx.compute = reinterpret_cast<sl::predict::ICompute*>(&predictCompObj);
    sl::predict::gCore = &rCtx;
    float prevW2V[16]{};
    float curSmallW2V[16]{};
    float curLargeW2V[16]{};
    float proj[16]{};
    MakePerspectiveMatrix(proj);
    MakeYawRotation(0.0f, prevW2V);
    MakeYawRotation(0.00872665f, curSmallW2V);
    MakeYawRotation(0.1047198f, curLargeW2V);
    E2EFrameToken ft1 = MakeE2EFrameToken(1u);
    E2EFrameToken ft2 = MakeE2EFrameToken(2u);
    E2EFrameToken ft3 = MakeE2EFrameToken(3u);
    sl::predict::PredictPredictedCameraData predSmall{};
    sl::predict::PredictPredictedCameraData predLarge{};
    CHECK(sl::predict::slPredictGetPredictedCameraData(
              nullptr, reinterpret_cast<sl::predict::IFrameToken*>(&ft1), &predSmall) ==
              sl::predict::Result::eErrorInvalidIntegration,
          "Initial slPredictGetPredictedCameraData miss enables extrapolation");
    sl::predict::PredictCameraData cam{};
    cam.base.structType = sl::predict::kPredictCameraDataGuid;
    cam.base.structVersion = 1u;
    std::memcpy(&cam.worldToView, prevW2V, sizeof(prevW2V));
    std::memcpy(&cam.viewToClip, proj, sizeof(proj));
    CHECK(sl::predict::slPredictSetCameraData(
              nullptr, reinterpret_cast<sl::predict::IFrameToken*>(&ft1), &cam) ==
              sl::predict::Result::eOk,
          "slPredictSetCameraData frame 1 succeeds");
    std::memcpy(&cam.worldToView, curSmallW2V, sizeof(curSmallW2V));
    CHECK(sl::predict::slPredictSetCameraData(
              nullptr, reinterpret_cast<sl::predict::IFrameToken*>(&ft2), &cam) ==
              sl::predict::Result::eOk,
          "slPredictSetCameraData frame 2 (<2 deg) succeeds");
    CHECK(sl::predict::slPredictGetPredictedCameraData(
              nullptr, reinterpret_cast<sl::predict::IFrameToken*>(&ft2), &predSmall) ==
              sl::predict::Result::eOk,
          "slPredictGetPredictedCameraData frame 2 returns eOk");
    std::memcpy(&cam.worldToView, curLargeW2V, sizeof(curLargeW2V));
    CHECK(sl::predict::slPredictSetCameraData(
              nullptr, reinterpret_cast<sl::predict::IFrameToken*>(&ft3), &cam) ==
              sl::predict::Result::eOk,
          "slPredictSetCameraData frame 3 (>5 deg) succeeds");
    CHECK(sl::predict::slPredictGetPredictedCameraData(
              nullptr, reinterpret_cast<sl::predict::IFrameToken*>(&ft3), &predLarge) ==
              sl::predict::Result::eOk,
          "slPredictGetPredictedCameraData frame 3 returns eOk");
    float predSmallW2V[16]{};
    float predLargeW2V[16]{};
    warppulse::wp::InverseRigid(predSmallW2V, predSmall.predictedViewToWorld.m);
    warppulse::wp::InverseRigid(predLargeW2V, predLarge.predictedViewToWorld.m);
    alignas(16) warppulse::wp::WPWarpPulseCore core{};
    warppulse::wp::WPWarpPulseCore_ctor(&core, 0u);
    E2EService svc;
    void* vt[3] = {
        reinterpret_cast<void*>(&MockOnRelease),
        reinterpret_cast<void*>(&MockOnCreate),
        reinterpret_cast<void*>(&MockEnsureGpuObj),
    };
    svc.vtable = vt;
    core.service = reinterpret_cast<warppulse::wp::LaunchService*>(&svc);
    E2EParams params;
    params.setI32("WarpPulse.Output.Width", 8);
    params.setI32("WarpPulse.Output.Height", 8);
    warppulse::wp::FeatureHandle handle = nullptr;
    const uint32_t rc = warppulse::wp::WPWarpPulse_CreateFeature(
        &core, 0u, 15u, nullptr, &params, &handle);
    CHECK(rc == 1u && handle != nullptr, "warppulse_core CreateFeature succeeds for 8x8");
    g_e2eNgxCore   = &core;
    g_e2eNgxHandle = handle;
    g_e2eNgxParams = &params;
    sl::warppulse::WarpPulseContext lwCtx{};
    sl::warppulse::PluginContext lwPlug{};
    void* paramVt[32]{};
    paramVt[0x38 / 8] = reinterpret_cast<void*>(&MockGetPointerParam);
    MockObj lwParamsObj{ paramVt };
    lwPlug.parameters = reinterpret_cast<sl::warppulse::IParameters*>(&lwParamsObj);
    void* computeVt[96]{};
    computeVt[0x298 / 8] = reinterpret_cast<void*>(&MockSetPclMarker);
    MockObj lwComputeObj{ computeVt };
    void* cmdCtxVt[16]{};
    cmdCtxVt[0x68 / 8] = reinterpret_cast<void*>(&MockWaitForFence);
    MockObj lwCmdCtxObj{ cmdCtxVt };
    void* wpParamVt[8]{};
    wpParamVt[0] = reinterpret_cast<void*>(&MockSetVoidPointer);
    MockObj wpParamObj{ wpParamVt };
    g_mockNgxParamsObj = &wpParamObj;
    struct MockNgxContext {
        void* params;
        void* pad08;
        void* pad10;
        void* evaluateFeature;
    };
    MockNgxContext lwNgxObj{ &wpParamObj, nullptr, nullptr,
                             reinterpret_cast<void*>(&MockNgxEvaluateFeature) };
    uint8_t dummyMatrixBuf[0x40]{};
    uint8_t dummyOutputRes[0x40]{};
    lwCtx.compute = reinterpret_cast<sl::warppulse::ICompute*>(&lwComputeObj);
    lwCtx.gameCmdCtx = reinterpret_cast<sl::warppulse::ICommandListContext*>(&lwCmdCtxObj);
    lwCtx.wpContext = reinterpret_cast<decltype(lwCtx.wpContext)>(&lwNgxObj);
    lwCtx.wpFeatureHandle = handle;
    lwCtx.asyncMatrixBuffer = dummyMatrixBuf;
    lwCtx.outputResource1150 = dummyOutputRes;
    lwCtx.setPclStatsMarker = reinterpret_cast<void*>(&MockPclStatsMarker);
    lwCtx.asyncMatrixWatchdogPending = 1u;
    sl::warppulse::gCore = &lwCtx;
    sl::warppulse::gPluginContext = &lwPlug;
    g_pclMarkerCalls = 0;
    g_waitFenceCalls = 0;
    g_wpEvalCalls   = 0;
    sl::warppulse::ViewportHandle vp{};
    vp.base.structType = sl::warppulse::kViewportHandleGuid;
    vp.base.structVersion = 1u;
    sl::warppulse::WarpPulseOptions opts{};
    opts.base.structType    = sl::warppulse::kWarpPulseOptionsGuid;
    opts.base.structVersion = 2u;
    const sl::warppulse::Result optRes = sl::warppulse::slWarpPulseSetOptions(&vp, &opts);
    CHECK(optRes == sl::warppulse::Result::eOk, "slWarpPulseSetOptions returns eOk");
    void* cmdListArr[1] = { reinterpret_cast<void*>(static_cast<uintptr_t>(0xCAFE)) };
    const sl::warppulse::Result evalRes =
        sl::warppulse::EvaluateWarpPulse(nullptr, 1u, 10, cmdListArr);
    CHECK(evalRes == sl::warppulse::Result::eOk, "EvaluateWarpPulse completes with eOk");
    CHECK(lwCtx.predictSharedFnA8 != nullptr, "wp.warppulse completed live wp.predict shared-data handshake");
    CHECK(g_pclMarkerCalls >= 4, "EvaluateWarpPulse emitted pre/post PCL markers");
    CHECK(g_wpEvalCalls == 1, "EvaluateWarpPulse dispatched WP evaluateFeature once");
    CHECK(lwCtx.asyncMatrixFencePending == 1u && lwCtx.asyncMatrixFenceValue == 11u,
          "EvaluateWarpPulse armed asyncMatrixFencePending for frameId+1");
    const sl::warppulse::Result preRes =
        sl::warppulse::slWarpPulsePreSubmit(reinterpret_cast<void*>(static_cast<uintptr_t>(0xBEEF)));
    CHECK(preRes == sl::warppulse::Result::eOk && g_waitFenceCalls == 1 &&
              lwCtx.asyncMatrixFencePending == 0u,
          "slWarpPulsePreSubmit waited on fence and cleared pending flag");
    using namespace warppulse::warp_ref;
    using namespace warppulse::wrapper;
    constexpr uint32_t W = 8u, H = 8u;
    Image2D<Float4> hudless(W, H, Float4{0.1f, 0.2f, 0.3f, 0.75f});
    hudless.at(3, 4) = Float4{1.0f, 0.0f, 0.0f, 0.75f};
    Image2D<float> depth(W, H, 0.5f);
    Image2D<uint8_t> mask(W, H, 0u);
    mask.at(0, 0) = 1u;
    Image2D<Float4> ui(W, H, Float4{0.0f, 0.0f, 0.0f, 0.0f});
    ui.at(0, 0) = Float4{0.0f, 1.0f, 0.0f, 0.5f};
    Image2D<ScatterEntry> scatter(W, H);
    Image2D<Float4> outP2(W, H), outP3(W, H), outP1(W, H);
    uint64_t dummyHud = 0x2001u, dummyDepth = 0x2002u, dummyOut = 0x2003u;
    uint64_t dummyUi = 0x2004u, dummyMask = 0x2005u;
    params.setPtr("HudlessColor", &dummyHud);
    params.setPtr("Depth", &dummyDepth);
    params.setPtr("Output", &dummyOut);
    params.setPtr("UIColorAlpha", &dummyUi);
    params.setPtr("NoWarpMask", &dummyMask);
    params.setPtr("WarpPulse.ViewToClipMatrix", proj);
    params.setPtr("WarpPulse.PrevRenderedViewToClipMatrix", proj);
    params.setPtr("WarpPulse.PrevRenderedWorldToViewMatrix", prevW2V);
    params.setI32("WarpPulse.DepthInverted", 1);
    CpuRefWarpPulseBackend cpuBackend;
    WarpPulseRuntimeAdapter adapter(cpuBackend);
    CHECK(adapter.Init(0u) == 1u, "E2E adapter Init succeeds");
    warppulse::wp::FeatureHandle e2eHandle = nullptr;
    CHECK(adapter.CreateFeature(15u, &params, &e2eHandle) == 1u && e2eHandle != nullptr,
          "E2E adapter CreateFeature succeeds");
    const auto* e2eKey = static_cast<const warppulse::wp::FeatureRegistryKey*>(e2eHandle);
    WarpPulseResourceBindings resP2{nullptr, &hudless, &ui, &depth, &mask, &scatter, &outP2};
    params.setPtr("WarpPulse.WorldToViewMatrix", prevW2V);
    params.setI32("WarpPulse.IsRenderedFrame", 1);
    CHECK(adapter.EvaluateFeature(nullptr, e2eKey, &params, resP2) == 1u,
          "Live EvaluateFeature Pass 2 succeeds");
    CHECK(adapter.lastKernelBlock().outDimA == W, "Live EvaluateFeature populated outDimA");
    CHECK(Near(outP2.at(3, 4).r, 1.0f), "Pass 2 preserves marker pixel");
    CHECK(Near(outP2.at(0, 0).g, 0.6f) && Near(outP2.at(0, 0).a, 0.75f),
          "Pass 2 composites UI and preserves hudless.a");
    WarpPulseResourceBindings resP3{nullptr, &hudless, &ui, &depth, &mask, &scatter, &outP3};
    params.setPtr("WarpPulse.WorldToViewMatrix", predSmallW2V);
    params.setPtr("WarpPulse.ViewToClipMatrix", predSmall.viewToClip.m);
    params.setI32("WarpPulse.IsRenderedFrame", 0);
    CHECK(adapter.EvaluateFeature(nullptr, e2eKey, &params, resP3) == 1u,
          "Live EvaluateFeature Pass 3 succeeds");
    CHECK(Near(outP3.at(0, 0).g, 0.6f) && Near(outP3.at(0, 0).a, 0.75f),
          "Pass 3 respects NoWarpMask and preserves hudless.a");
    WarpPulseResourceBindings resP1{nullptr, &hudless, &ui, &depth, &mask, &scatter, &outP1};
    params.setPtr("WarpPulse.WorldToViewMatrix", predLargeW2V);
    params.setPtr("WarpPulse.ViewToClipMatrix", predLarge.viewToClip.m);
    params.setI32("WarpPulse.IsRenderedFrame", 0);
    CHECK(adapter.EvaluateFeature(nullptr, e2eKey, &params, resP1) == 1u,
          "Live EvaluateFeature Pass 0+1 succeeds");
    bool allFinite = true;
    for (uint32_t y = 0; y < H; ++y) {
        for (uint32_t x = 0; x < W; ++x) {
            const Float4& c = outP1.at(x, y);
            if (!std::isfinite(c.r) || !std::isfinite(c.g) || !std::isfinite(c.b)) {
                allFinite = false;
            }
        }
    }
    CHECK(allFinite, "Pass 0+1 produces all-finite output");
    CHECK(Near(outP1.at(0, 0).g, 0.6f) && Near(outP1.at(0, 0).a, 0.75f),
          "Pass 0+1 respects NoWarpMask and preserves hudless.a");
    CHECK(adapter.ReleaseFeature(e2eKey) == 1u, "E2E adapter ReleaseFeature succeeds");
    adapter.Shutdown();
    warppulse::wp::FeatureRegistry_Clear(
        reinterpret_cast<warppulse::wp::RegistryBase*>(&core.f70));
    warppulse::wp::FeatureRegistry_Destroy(
        reinterpret_cast<warppulse::wp::RegistryBase*>(&core.f70));
}
static void TestE2E_LiveGpuWarpLinkChain() {
    Section("[E2] Live GPU WarpLink E2E (wp.predict -> async MatrixBuffer + MV -> D3D12/Vulkan)");
    using namespace warppulse::warp_ref;
    using namespace warppulse::wrapper;
    D3D12WarpPulseBackend d3dGpu(WARPPULSE_SHADER_DIR);
    VulkanWarpPulseBackend vkGpu(WARPPULSE_SHADER_DIR);
    CHECK(d3dGpu.isAvailable(), "E2E D3D12 backend available");
    CHECK(vkGpu.isAvailable(),  "E2E Vulkan 1.3 backend available");
    if (!d3dGpu.isAvailable() || !vkGpu.isAvailable()) return;
    WarpPulseMatrixBufferGpu asyncMatBuf{};
    MakeYawRotation(0.01745329f, asyncMatBuf.camRelMatrixA);
    MakeYawRotation(0.1745329f,  asyncMatBuf.camRelMatrixB);
    constexpr uint32_t W = 16u, H = 16u;
    Image2D<Float4> hudless(W, H, Float4{0.2f, 0.3f, 0.4f, 0.9f});
    Image2D<Float4> backbuffer(W, H, Float4{0.8f, 0.1f, 0.1f, 1.0f});
    Image2D<Float4> ui(W, H, Float4{0.0f, 0.0f, 0.0f, 0.0f});
    Image2D<float>  depth(W, H, 0.5f);
    Image2D<uint8_t> mask(W, H, 0u);
    Image2D<Float2> mv(W, H, Float2{0.0f, 0.0f});
    for (uint32_t y = 4; y < 12; ++y) {
        for (uint32_t x = 4; x < 12; ++x) {
            hudless.at(x, y) = Float4{0.9f, 0.5f, 0.1f, 1.0f};
            depth.at(x, y) = 0.85f;
            mv.at(x, y) = Float2{2.0f, -1.0f};
        }
    }
    uint64_t dummyHud = 1u, dummyDepth = 2u, dummyOut = 3u, dummyUi = 4u, dummyMask = 5u;
    E2EParams params;
    params.setI32("WarpPulse.Output.Width", static_cast<int32_t>(W));
    params.setI32("WarpPulse.Output.Height", static_cast<int32_t>(H));
    params.setPtr("HudlessColor", &dummyHud);
    params.setPtr("Depth", &dummyDepth);
    params.setPtr("Output", &dummyOut);
    params.setPtr("UIColorAlpha", &dummyUi);
    params.setPtr("NoWarpMask", &dummyMask);
    params.setPtr("WarpPulse.MatrixBuffer", &asyncMatBuf);
    params.setI32("WarpPulse.DepthInverted", 1);
    params.setI32("WarpPulse.IsRenderedFrame", 0);
    CpuRefWarpPulseBackend cpu;
    WarpPulseRuntimeAdapter cpuAd(cpu), d3dAd(d3dGpu), vkAd(vkGpu);
    CHECK(cpuAd.Init(0u) == 1u && d3dAd.Init(0u) == 1u && vkAd.Init(0u) == 1u, "E2E GPU adapters Init == 1");
    warppulse::wp::FeatureHandle hCpu = nullptr, hD3d = nullptr, hVk = nullptr;
    CHECK(cpuAd.CreateFeature(15u, &params, &hCpu) == 1u &&
              d3dAd.CreateFeature(15u, &params, &hD3d) == 1u &&
              vkAd.CreateFeature(15u, &params, &hVk) == 1u,
          "E2E GPU adapters CreateFeature == 1");
    const auto* kCpu = static_cast<const warppulse::wp::FeatureRegistryKey*>(hCpu);
    const auto* kD3d = static_cast<const warppulse::wp::FeatureRegistryKey*>(hD3d);
    const auto* kVk  = static_cast<const warppulse::wp::FeatureRegistryKey*>(hVk);
    Image2D<ScatterEntry> scatter(W, H);
    Image2D<Float4> outCpu(W, H), outCpuNoMv(W, H), outD3d(W, H), outVk(W, H);
    WarpPulseResourceBindings rCpuNoMv{&backbuffer, &hudless, &ui, &depth, &mask, &scatter, &outCpuNoMv, nullptr, nullptr};
    WarpPulseResourceBindings rCpu{&backbuffer, &hudless, &ui, &depth, &mask, &scatter, &outCpu, &mv, nullptr};
    WarpPulseResourceBindings rD3d{&backbuffer, &hudless, &ui, &depth, &mask, nullptr, &outD3d, &mv, nullptr};
    WarpPulseResourceBindings rVk{&backbuffer, &hudless, &ui, &depth, &mask, nullptr, &outVk, &mv, nullptr};
    CHECK(cpuAd.EvaluateFeature(nullptr, kCpu, &params, rCpuNoMv) == 1u &&
              cpuAd.EvaluateFeature(nullptr, kCpu, &params, rCpu) == 1u &&
              d3dAd.EvaluateFeature(nullptr, kD3d, &params, rD3d) == 1u &&
              vkAd.EvaluateFeature(nullptr, kVk,  &params, rVk) == 1u,
          "E2E live GPU EvaluateFeature with async MatrixBuffer + MV == 1");
    bool mvDiffers = false;
    bool d3dOk = true, vkOk = true;
    for (uint32_t y = 0; y < H; ++y) {
        for (uint32_t x = 0; x < W; ++x) {
            const auto& p0 = outCpuNoMv.at(x, y);
            const auto& pc = outCpu.at(x, y);
            const auto& pd = outD3d.at(x, y);
            const auto& pv = outVk.at(x, y);
            if (std::fabs(p0.r - pc.r) > 1e-4f || std::fabs(p0.g - pc.g) > 1e-4f) mvDiffers = true;
            if (!Near(pc.r, pd.r) || !Near(pc.g, pd.g) || !Near(pc.b, pd.b) || !Near(pc.a, pd.a)) d3dOk = false;
            if (!Near(pc.r, pv.r) || !Near(pc.g, pv.g) || !Near(pc.b, pv.b) || !Near(pc.a, pv.a)) vkOk = false;
        }
    }
    CHECK(mvDiffers, "E2E dynamic MotionVectors visibly change output vs zero-MV");
    CHECK(d3dOk,     "E2E live GPU async MatrixBuffer + MV: D3D12 == CPU ref");
    CHECK(vkOk,      "E2E live GPU async MatrixBuffer + MV: Vulkan == CPU ref");
    CHECK(!d3dGpu.deviceRemoved() && !vkGpu.deviceLost(), "E2E GPU backends had 0 device removals / TDR");
    cpuAd.ReleaseFeature(kCpu); d3dAd.ReleaseFeature(kD3d); vkAd.ReleaseFeature(kVk);
    cpuAd.Shutdown(); d3dAd.Shutdown(); vkAd.Shutdown();
}
int main() {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    std::printf("================================================================\n");
    std::printf("pipeline_e2e_tests — Release-10 full 4-layer + live GPU E2E\n");
    std::printf("================================================================\n");
    TestE2E_FullFourLayerChain();
    TestE2E_LiveGpuWarpLinkChain();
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
