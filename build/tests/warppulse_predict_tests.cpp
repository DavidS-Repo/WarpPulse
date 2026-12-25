#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include "warppulse_predict_plugin.h"
#include "warppulse_predict_stubs.h"
namespace {
using namespace sl::predict;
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
Float4x4 Identity4x4() {
    Float4x4 m{};
    m.m[0] = m.m[5] = m.m[10] = m.m[15] = 1.0f;
    return m;
}
struct MockParamsTable {
    void** vtable;
    std::map<std::string, void*> ptrs;
    std::map<std::string, uint32_t> uints;
};
void MockSetPtrParam(IParameters* self, const char* k, void* v) {
    reinterpret_cast<MockParamsTable*>(self)->ptrs[k ? k : ""] = v;
}
void MockSetUIntParam(IParameters* self, const char* k, uint32_t v) {
    reinterpret_cast<MockParamsTable*>(self)->uints[k ? k : ""] = v;
}
bool MockGetPtrParam(IParameters* self, const char* k, void** out) {
    auto* t = reinterpret_cast<MockParamsTable*>(self);
    auto it = t->ptrs.find(k ? k : "");
    if (it == t->ptrs.end()) return false;
    if (out) *out = it->second;
    return true;
}
void* g_paramsVtbl[8] = {
    reinterpret_cast<void*>(&MockSetPtrParam),
    nullptr,
    reinterpret_cast<void*>(&MockSetUIntParam),
    nullptr, nullptr, nullptr, nullptr,
    reinterpret_cast<void*>(&MockGetPtrParam),
};
struct MockFrameToken {
    void** vtable;
    BaseStructure base;
    uint32_t frameId;
};
uint32_t MockGetFrameIndex(IFrameToken* self) {
    return reinterpret_cast<MockFrameToken*>(self)->frameId;
}
void* g_ftVtbl[1] = { reinterpret_cast<void*>(&MockGetFrameIndex) };
MockFrameToken MakeFrameToken(uint32_t id) {
    MockFrameToken ft{};
    ft.vtable = g_ftVtbl;
    ft.base.next = nullptr;
    ft.base.structType = kFrameTokenGuid;
    ft.base.structVersion = 1u;
    ft.frameId = id;
    return ft;
}
struct CompCap {
    int sleepModeCalls = 0;
    int sleepCalls = 0;
    int markerCalls = 0;
    uint32_t lastMarker = 0;
    uint32_t lastFrame = 0;
    int waitFenceCalls = 0;
    uint64_t fenceValToReturn = 0;
    int latReportCalls = 0;
    int sleepStatusCalls = 0;
};
CompCap g_compCap;
int32_t MockGetFinishedFrame(ICompute*, uint32_t* out) { if (out) *out = 99u; return 0; }
uint64_t MockGetFenceVal(ICompute*, void*) { return g_compCap.fenceValToReturn; }
int32_t MockWaitCpuFence(ICompute*, void*, uint32_t) { ++g_compCap.waitFenceCalls; return 0; }
int32_t MockSetSleepMode(ICompute*, const PredictOptions*) { ++g_compCap.sleepModeCalls; return 0; }
int32_t MockGetLatReport(ICompute*, PredictState*) { ++g_compCap.latReportCalls; return 0; }
int32_t MockGetSleepStatus(ICompute*, PredictState*) { ++g_compCap.sleepStatusCalls; return 0; }
int32_t MockSleep(ICompute*) { ++g_compCap.sleepCalls; return 0; }
int32_t MockSetPredictMarker(ICompute*, uint32_t m, uint32_t f) {
    ++g_compCap.markerCalls;
    g_compCap.lastMarker = m;
    g_compCap.lastFrame = f;
    return 0;
}
void* g_compVtbl[84] = {};
void InitCompVtbl() {
    std::memset(g_compVtbl, 0, sizeof(g_compVtbl));
    g_compVtbl[0x058 / 8] = reinterpret_cast<void*>(&MockGetFinishedFrame);
    g_compVtbl[0x0C8 / 8] = reinterpret_cast<void*>(&MockGetFenceVal);
    g_compVtbl[0x0D0 / 8] = reinterpret_cast<void*>(&MockWaitCpuFence);
    g_compVtbl[0x278 / 8] = reinterpret_cast<void*>(&MockSetSleepMode);
    g_compVtbl[0x280 / 8] = reinterpret_cast<void*>(&MockGetLatReport);
    g_compVtbl[0x288 / 8] = reinterpret_cast<void*>(&MockGetSleepStatus);
    g_compVtbl[0x290 / 8] = reinterpret_cast<void*>(&MockSleep);
    g_compVtbl[0x298 / 8] = reinterpret_cast<void*>(&MockSetPredictMarker);
}
struct MockCompute { void** vtable; };
int g_regEvalCalls = 0;
uint32_t g_regEvalFeature = 0;
void MockRegEval(uint32_t fid, void*, void*) { ++g_regEvalCalls; g_regEvalFeature = fid; }
int g_pclSetCalls = 0;
int32_t MockPclSetData(const BaseStructure*, void*) { ++g_pclSetCalls; return 0; }
int g_pclGetCalls = 0;
int32_t MockPclGetData(void*, BaseStructure* out, void*) {
    ++g_pclGetCalls;
    *reinterpret_cast<uint32_t*>(reinterpret_cast<uint8_t*>(out) + 0x20) = 0x1234u;
    return 0;
}
struct TestFixture {
    PluginContext pctx{};
    PredictContext rctx{};
    MockParamsTable params{g_paramsVtbl, {}, {}};
    MockCompute comp{g_compVtbl};
    CameraRingEntry<PredictCameraData> camEntries[kCameraRingSize]{};
    CameraRingEntry<PredictPredictedCameraData> predEntries[kCameraRingSize]{};
    TestFixture() {
        InitCompVtbl();
        gStubHooks = StubHooks{};
        g_compCap = CompCap{};
        g_regEvalCalls = 0;
        g_pclSetCalls = 0;
        g_pclGetCalls = 0;
        gNonNvidiaWarnedOnce = 0;
        gLogEnabled = 0;
        gLogInterface = nullptr;
        pctx.parameters = reinterpret_cast<IParameters*>(&params);
        pctx.device = reinterpret_cast<void*>(0xD3D12);
        rctx.compute = reinterpret_cast<ICompute*>(&comp);
        rctx.registerEvaluateCallbacks = &MockRegEval;
        rctx.pclSetData = &MockPclSetData;
        rctx.pclGetData = &MockPclGetData;
        rctx.cameraRing.first = camEntries;
        rctx.cameraRing.last  = camEntries + kCameraRingSize;
        rctx.cameraRing.end   = camEntries + kCameraRingSize;
        rctx.predictedCameraRing.first = predEntries;
        rctx.predictedCameraRing.last  = predEntries + kCameraRingSize;
        rctx.predictedCameraRing.end   = predEntries + kCameraRingSize;
        rctx.lowLatencyAvailable = 1u;
        rctx.flashIndicatorDriverControlled = 1u;
        gPluginContext = &pctx;
        gCore = &rctx;
    }
    ~TestFixture() {
        gPluginContext = nullptr;
        gCore = nullptr;
        gStubHooks = StubHooks{};
    }
};
}
static void TestR1() {
    Section("[R1] wpGetPluginFunction dispatch");
    struct { const char* name; void* fn; } expected[] = {
        {"slOnPluginLoad",                 reinterpret_cast<void*>(&slOnPluginLoad)},
        {"slOnPluginShutdown",             reinterpret_cast<void*>(&slOnPluginShutdown)},
        {"slOnPluginStartup",              reinterpret_cast<void*>(&slOnPluginStartup)},
        {"slSetData",                      reinterpret_cast<void*>(&slSetData)},
        {"wpGetData",                      reinterpret_cast<void*>(&wpGetData)},
        {"slPredictGetState",               reinterpret_cast<void*>(&slPredictGetState)},
        {"slPredictSetMarker",              reinterpret_cast<void*>(&slPredictSetMarker)},
        {"slPredictSleep",                  reinterpret_cast<void*>(&slPredictSleep)},
        {"slPredictSetOptions",             reinterpret_cast<void*>(&slPredictSetOptions)},
        {"slPredictSetCameraData",          reinterpret_cast<void*>(&slPredictSetCameraData)},
        {"slPredictGetPredictedCameraData", reinterpret_cast<void*>(&slPredictGetPredictedCameraData)},
    };
    for (const auto& e : expected) {
        CHECK(wpGetPluginFunction(e.name) == e.fn, e.name);
    }
    CHECK(wpGetPluginFunction("slUnknown") == nullptr, "unknown -> null");
    CHECK(wpGetPluginFunction("") == nullptr, "empty -> null");
}
static void TestR2() {
    Section("[R2] slOnPluginLoad / Startup / Shutdown");
    gPluginLoaded = 0;
    gPluginContext = nullptr;
    gCore = nullptr;
    gStubHooks = StubHooks{};
    g_regEvalCalls = 0;
    InitCompVtbl();
    MockParamsTable params{g_paramsVtbl, {}, {}};
    MockCompute comp{g_compVtbl};
    params.ptrs["wp.param.common.registerEvaluateCallbacks"] = reinterpret_cast<void*>(&MockRegEval);
    params.ptrs["wp.param._deprecated_predict_pcl.wpGetData"] = reinterpret_cast<void*>(&MockPclGetData);
    params.ptrs["wp.param._deprecated_predict_pcl.slSetData"] = reinterpret_cast<void*>(&MockPclSetData);
    params.ptrs["wp.param.common.computeAPI"] = &comp;
    const char* outJson = nullptr;
    bool loaded = slOnPluginLoad(reinterpret_cast<IParameters*>(&params), "{}", &outJson);
    CHECK(loaded && gPluginLoaded == 1, "slOnPluginLoad succeeds");
    CHECK(gPluginContext != nullptr && gCore != nullptr, "contexts allocated");
    CHECK(std::strcmp(gPluginContext->pluginName.c_str(), "wp.predict") == 0, "pluginName == wp.predict");
    CHECK(gPluginContext->apiVersionMajor == 2u && gPluginContext->apiVersionMinor == 12u, "API 2.12");
    gStubHooks.onGetJsonEngineType = [](const JsonValue*, uint32_t* out) { *out = 2u; return true; };
    gStubHooks.onGetJsonFrameLimitUs = [](const JsonValue*, uint32_t* out) { *out = 16667u; return true; };
    gStubHooks.onGetJsonUseMarkers = [](const JsonValue*, uint8_t* out) { *out = 1u; return true; };
    bool started = slOnPluginStartup("{}", reinterpret_cast<void*>(0xD3D12));
    CHECK(started, "slOnPluginStartup succeeds");
    CHECK(gCore->engineType == 2u, "Unity engineType detected");
    CHECK(gCore->jsonFrameLimitUs == 16667u, "frameLimitUs read");
    CHECK(gCore->hasJsonUseMarkersToOptimize == 1u && gCore->jsonUseMarkersToOptimize == 1u,
          "useMarkersToOptimize read");
    CHECK(params.ptrs["wp.param.predict.getData"] == reinterpret_cast<void*>(&Predict_GetInternalSharedData),
          "wp.param.predict.getData published");
    slOnPluginShutdown();
    CHECK(g_regEvalCalls == 1 && g_regEvalFeature == kFeaturePredict, "feature 3 callbacks unregistered");
    CHECK(gPluginContext->extConfig == nullptr && gPluginContext->loaderJSON == nullptr &&
          gPluginContext->pluginJSON == nullptr, "JSON freed & nulled");
    ::operator delete(gPluginContext);
    ::operator delete(gCore);
    gPluginContext = nullptr;
    gCore = nullptr;
    gPluginLoaded = 0;
    gStubHooks = StubHooks{};
}
static void TestR3() {
    Section("[R3] slSetData / SetOptions / GetData / GetState");
    TestFixture f;
    PredictOptions badKey{};
    badKey.base.structType = kPredictOptionsGuid;
    badKey.base.structVersion = 1u;
    badKey.virtualKey = 0x41u;
    CHECK(slPredictSetOptions(&badKey) == Result::eErrorInvalidKey, "bad virtualKey -> 0x19");
    PredictOptions opts{};
    opts.base.structType = kPredictOptionsGuid;
    opts.base.structVersion = 1u;
    opts.mode = 2u;
    opts.frameLimitUs = 8333u;
    opts.virtualKey = 0x7Cu;
    CHECK(slPredictSetOptions(&opts) == Result::eOk, "valid options -> eOk");
    CHECK(f.rctx.constants.mode == 2u && f.rctx.lowLatencyActive == 1u, "mode & active stored");
    CHECK(g_pclSetCalls == 1 && g_compCap.sleepModeCalls == 1, "PCL + setSleepMode called");
    PredictState state{};
    state.base.structType = kPredictStateGuid;
    state.base.structVersion = 1u;
    CHECK(slPredictGetState(&state) == Result::eOk, "slPredictGetState -> eOk");
    CHECK(state.lowLatencyAvailable == 1u && state.latencyReportAvailable == 1u, "availability flags set");
    CHECK(state.flashIndicatorDriverControlled == 1u, "flashIndicatorDriverControlled copied");
    CHECK(state.statsWindowMessage == 0x1234u, "PCL statsWindowMessage read back");
    CHECK(g_compCap.latReportCalls == 1 && g_compCap.sleepStatusCalls == 1, "compute queries invoked");
    f.pctx.device = nullptr;
    CHECK(slPredictGetState(&state) == Result::eErrorNotInitialized, "null device -> 0x15");
}
static void TestR4() {
    Section("[R4] slPredictSetMarker & slPredictSleep");
    TestFixture f;
    gStubHooks.onQueryPerfFrequency = []() -> int64_t { return 10000000LL; };
    gStubHooks.onQueryPerfCounter   = []() -> int64_t { return 12345LL; };
    MockFrameToken ft = MakeFrameToken(5u);
    Result rc0 = slPredictSetMarker(0u , reinterpret_cast<IFrameToken*>(&ft));
    CHECK(rc0 == Result::eOk, "SimStart marker -> eOk");
    CHECK(f.rctx.simStartRing[5].frameId == 5u && f.rctx.simStartRing[5].timestampNs == 1234500LL,
          "SimStart recorded in 120-entry ring");
    f.rctx.sleepFenceOwner = reinterpret_cast<void*>(0x1);
    f.rctx.sleepFence      = reinterpret_cast<void*>(0x2);
    f.rctx.sleepFenceValue = 10u;
    g_compCap.fenceValToReturn = 7u;
    Result rc2 = slPredictSetMarker(2u , reinterpret_cast<IFrameToken*>(&ft));
    CHECK(rc2 == Result::eOk && g_compCap.waitFenceCalls == 1, "RenderSubmitStart waited on sleepFence");
    Result rcSleep = slPredictSleep(reinterpret_cast<IFrameToken*>(&ft));
    CHECK(rcSleep == Result::eOk && g_compCap.sleepCalls == 1, "slPredictSleep -> compute->sleep");
}
static void TestR5() {
    Section("[R5] Predict_GetInternalSharedData (0x3C370)");
    TestFixture f;
    PredictInternalSharedData req{};
    req.base.structType = kPredictInternalSharedDataGuid;
    req.base.structVersion = 99u;
    CHECK(Predict_GetInternalSharedData(&req) == 0, "valid GUID -> 0");
    CHECK(req.base.structVersion == 6u, "structVersion clamped to 6");
    CHECK(req.fnSlot20 == reinterpret_cast<void*>(&slPredictSetMarker), "fnSlot20 == slPredictSetMarker");
    CHECK(req.fnSlot28 == reinterpret_cast<void*>(&slPredictGetCameraDataInternal), "fnSlot28 == slPredictGetCameraDataInternal");
    CHECK(req.fnSlot30 == reinterpret_cast<void*>(&Predict_SetSleepFence), "fnSlot30 == Predict_SetSleepFence");
    CHECK(req.fnSlot38 == nullptr, "fnSlot38 == nullptr");
    CHECK(req.fnSlot40 == reinterpret_cast<void*>(&Predict_GetFrameSimTimeDeltaUs), "fnSlot40 == Predict_GetFrameSimTimeDeltaUs");
    CHECK(req.fnSlot48 == reinterpret_cast<void*>(&Predict_RegisterCameraDataCallback), "fnSlot48 == Predict_RegisterCameraDataCallback");
    PredictInternalSharedData bad{};
    bad.base.structType = kPredictOptionsGuid;
    CHECK(Predict_GetInternalSharedData(&bad) == 1, "invalid GUID -> 1");
}
static void TestR6() {
    Section("[R6] Predict_ExtrapolateCameraData (0x3C490)");
    Float4x4 prev = Identity4x4();
    PredictCameraData cur{};
    cur.worldToView = Identity4x4();
    cur.worldToView.m[12] = 1.0f;
    cur.worldToView.m[13] = 2.0f;
    cur.worldToView.m[14] = 3.0f;
    cur.viewToClip = Identity4x4();
    cur.viewToClip.m[0] = 2.5f;
    PredictPredictedCameraData pred{};
    CHECK(Predict_ExtrapolateCameraData(&cur, &prev, 10u, &pred) == 0, "extrapolate returns 0");
    CHECK(Near(pred.predictedViewToWorld.m[12], -2.0f) &&
          Near(pred.predictedViewToWorld.m[13], -4.0f) &&
          Near(pred.predictedViewToWorld.m[14], -6.0f) &&
          Near(pred.predictedViewToWorld.m[15], 1.0f),
          "constant-velocity position extrapolation (-2,-4,-6,1)");
    CHECK(Near(pred.viewToClip.m[0], 2.5f), "viewToClip passed through");
}
static void TestR7() {
    Section("[R7] 6-entry CameraRing / SetCameraData / GetPredictedCameraData");
    TestFixture f;
    static int s_cbCalls = 0;
    static uint32_t s_cbFrame = 0;
    s_cbCalls = 0; s_cbFrame = 0;
    f.rctx.cameraDataCallback = [](uint32_t fid, const PredictCameraData*) {
        ++s_cbCalls; s_cbFrame = fid;
    };
    MockFrameToken ft1 = MakeFrameToken(1u);
    PredictPredictedCameraData outPred{};
    CHECK(slPredictGetPredictedCameraData(nullptr, reinterpret_cast<IFrameToken*>(&ft1), &outPred)
              == Result::eErrorInvalidIntegration,
          "miss -> 0x26");
    CHECK(f.rctx.predictedCameraRequested == 1u, "predictedCameraRequested set to 1");
    PredictCameraData cam{};
    cam.base.structType = kPredictCameraDataGuid;
    cam.base.structVersion = 1u;
    cam.worldToView = Identity4x4();
    cam.worldToView.m[12] = 5.0f;
    cam.viewToClip = Identity4x4();
    CHECK(slPredictSetCameraData(nullptr, reinterpret_cast<IFrameToken*>(&ft1), &cam) == Result::eOk,
          "SetCameraData frame 1 -> eOk");
    CHECK(f.camEntries[1].frameId == 1u && f.predEntries[1].frameId == 1u,
          "both 6-entry rings populated at slot 1");
    CHECK(s_cbCalls == 1 && s_cbFrame == 1u, "cameraDataCallback invoked");
    CHECK(slPredictGetPredictedCameraData(nullptr, reinterpret_cast<IFrameToken*>(&ft1), &outPred)
              == Result::eOk,
          "GetPredictedCameraData hit -> eOk");
    CHECK(Near(outPred.predictedViewToWorld.m[12], -10.0f), "predicted X == -10.0");
    MockFrameToken ft7 = MakeFrameToken(7u);
    CHECK(slPredictSetCameraData(nullptr, reinterpret_cast<IFrameToken*>(&ft7), &cam) == Result::eOk,
          "SetCameraData frame 7 -> eOk");
    CHECK(f.camEntries[1].frameId == 7u, "ring wraps cleanly (7 % 6 == 1)");
}
static void TestR8() {
    Section("[R8] Release-3 tail: CameraRing_Get (0x3E480), GetCameraDataInternal (0x3CBE0) & shared callbacks");
    TestFixture f;
    gStubHooks.onQueryPerfFrequency = []() -> int64_t { return 10000000LL; };
    gStubHooks.onQueryPerfCounter   = []() -> int64_t { return 50000LL; };
    CameraLookupResult missEarly = CameraRing_Get(&f.rctx.cameraRing, 2u);
    CHECK(missEarly.valid == 0u, "CameraRing_Get miss frame 2 -> valid==0");
    CameraLookupResult missLate = CameraRing_Get(&f.rctx.cameraRing, 8u);
    CHECK(missLate.valid == 0u, "CameraRing_Get miss frame 8 -> valid==0");
    PredictCameraData outCam{};
    CHECK(slPredictGetCameraDataInternal(nullptr, 8u, &outCam) == Result::eErrorInvalidIntegration,
          "slPredictGetCameraDataInternal miss -> 0x26");
    PredictCameraData inCam{};
    inCam.base.structType    = kPredictCameraDataGuid;
    inCam.base.structVersion = 1u;
    inCam.worldToView        = Identity4x4();
    inCam.worldToView.m[12]  = 42.0f;
    CameraRing_Insert(&f.rctx.cameraRing, 8u, &inCam);
    CHECK(slPredictGetCameraDataInternal(nullptr, 8u, &outCam) == Result::eOk,
          "slPredictGetCameraDataInternal hit -> eOk");
    CHECK(Near(outCam.worldToView.m[12], 42.0f), "CameraRing_Get returns stored worldToView.m[12]");
    void* fakeFence = reinterpret_cast<void*>(0x12345678ULL);
    void* fakeOwner = reinterpret_cast<void*>(0x87654321ULL);
    CHECK(Predict_SetSleepFence(nullptr, fakeFence, 77u, fakeOwner) == 0, "Predict_SetSleepFence returns 0");
    CHECK(f.rctx.sleepFence == fakeFence && f.rctx.sleepFenceValue == 77u && f.rctx.sleepFenceOwner == fakeOwner,
          "sleepFence / Value / Owner stored at +0x7A0/+0x7A8/+0x7B0");
    int64_t deltaUs = -1;
    CHECK(Predict_GetFrameSimTimeDeltaUs(1u, &deltaUs) == Result::eErrorInvalidIntegration,
          "frameId < 2 -> 0x26");
    f.rctx.simStartRing[10].frameId     = 10u;
    f.rctx.simStartRing[10].timestampNs = 16667000LL;
    CHECK(Predict_GetFrameSimTimeDeltaUs(10u, &deltaUs) == Result::eErrorInvalidIntegration,
          "missing prev frame -> 0x26");
    f.rctx.simStartRing[9].frameId      = 9u;
    f.rctx.simStartRing[9].timestampNs  = 10000000LL;
    CHECK(Predict_GetFrameSimTimeDeltaUs(10u, &deltaUs) == Result::eOk,
          "consecutive SimStart frames -> eOk");
    CHECK(deltaUs == 6667LL, "simStart delta == 6667 us");
    static int s_regCbCalls = 0;
    static uint32_t s_regCbFrame = 0;
    s_regCbCalls = 0;
    s_regCbFrame = 0;
    auto cb = [](uint32_t fid, const PredictCameraData*) {
        ++s_regCbCalls;
        s_regCbFrame = fid;
    };
    CHECK(Predict_RegisterCameraDataCallback(cb) == 0, "Predict_RegisterCameraDataCallback returns 0");
    CHECK(f.rctx.cameraDataCallback == cb, "cameraDataCallback stored");
    MockFrameToken ft11 = MakeFrameToken(11u);
    CHECK(slPredictSetCameraData(nullptr, reinterpret_cast<IFrameToken*>(&ft11), &inCam) == Result::eOk,
          "SetCameraData frame 11 -> eOk");
    CHECK(s_regCbCalls == 1 && s_regCbFrame == 11u, "registered callback fired for frame 11");
}
static void TestR9() {
    Section("[R9] Release-6 CSV parity closure: UpdateEmbeddedJson ()");
    gPluginContext = nullptr;
    UpdateEmbeddedJson(nullptr);
    CHECK(true, "UpdateEmbeddedJson with null gPluginContext is safe");
    TestFixture f;
    static int s_updCalls = 0;
    static std::string s_lastHash;
    s_updCalls = 0;
    s_lastHash.clear();
    struct MockGpuInfo {
        uint32_t words[20]{};
    } gpuInfo{};
    gpuInfo.words[0]  = 1u;
    gpuInfo.words[2]  = 560u;
    gpuInfo.words[4]  = 0u;
    gpuInfo.words[10] = 0x170u;
    auto mockUpdateCommon = +[](JsonValue*, const void* info) {
        ++s_updCalls;
        if (info != nullptr) {
            s_lastHash = static_cast<const char*>(info);
        }
    };
    f.params.ptrs["wp.param.common.gpuInfo"] = &gpuInfo;
    f.params.ptrs["wp.param.common.updateCommonEmbeddedJSONConfig"] =
        reinterpret_cast<void*>(mockUpdateCommon);
    UpdateEmbeddedJson(nullptr);
    CHECK(s_updCalls == 1 && s_lastHash == "17026aaf3",
          "UpdateEmbeddedJson invokes updateCommonEmbeddedJSONConfig with commit hash");
    gpuInfo.words[2] = 450u;
    UpdateEmbeddedJson(nullptr);
    CHECK(s_updCalls == 2, "UpdateEmbeddedJson handles old driverMajor <= 0x1C7");
}
int main() {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    std::printf("================================================================\n");
    std::printf("warppulse_predict_tests — Release-3 plugin implementation (wp.predict.dll)\n");
    std::printf("================================================================\n");
    TestR1();
    TestR2();
    TestR3();
    TestR4();
    TestR5();
    TestR6();
    TestR7();
    TestR8();
    TestR9();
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
