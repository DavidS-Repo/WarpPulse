#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#include "warppulse_exports.h"
#include "warppulse_runtime_adapter.h"
namespace warppulse::wp {
uint32_t gInstanceCounter = 0x3000u;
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
}
static void TestA1_ConstantsPacking() {
    Section("[A1] WarpPulseGpuConstants (320 B) packing");
    warppulse::wp::WarpPulseKernelParamsBlock blk{};
    blk.outDimA = 1920u;
    blk.outDimB = 1080u;
    blk.depthDimDup[0] = 1920u;
    blk.depthDimDup[1] = 1080u;
    blk.seed = 257u;
    blk.radiusR = 3.5f;
    blk.frameId = 99u;
    blk.flag3D0 = true;
    blk.backbufferFlag = true;
    blk.flag3E6 = 1u;
    SetIdentity(blk.camRelMatrixA);
    SetIdentity(blk.camRelMatrixB);
    const auto c = warppulse::wrapper::PackKernelParamsToGpuConstants(blk, true);
    CHECK(c.outAndDepthDim[0] == 1920u && c.outAndDepthDim[1] == 1080u, "outDim packed");
    CHECK(c.outAndDepthDim[2] == 1920u && c.outAndDepthDim[3] == 1080u, "depthDim packed");
    CHECK(c.seedRadiusFrame[0] == 257u && c.seedRadiusFrame[2] == 99u, "seed & frameId packed");
    float unpackedR = 0.0f;
    std::memcpy(&unpackedR, &c.seedRadiusFrame[1], sizeof(unpackedR));
    CHECK(Near(unpackedR, 3.5f), "radiusR bit-preserved");
    CHECK(c.boolFlags[0] == 1u && c.boolFlags[1] == 1u && c.boolFlags[2] == 1u && c.boolFlags[3] == 1u,
          "all boolean flags packed");
}
static void TestA2_BindingTable() {
    Section("[A2] WarpPulseBindingTable metadata");
    using namespace warppulse::wrapper;
    CHECK(kPassBindings[0].pass == WarpPass::Pass0_DepthScatter &&
              (kPassBindings[0].uavMask & 1u) != 0u,
          "Pass 0 binds scatter UAV u0");
    CHECK(kPassBindings[1].pass == WarpPass::Pass1_GatherInpaintComposite &&
              kPassBindings[1].uavMask == 3u,
          "Pass 1 binds scatter UAV u0 and output UAV u1");
    CHECK(kPassBindings[2].pass == WarpPass::Pass2_PassthroughComposite &&
              kPassBindings[2].uavMask == 2u,
          "Pass 2 binds output UAV u1");
    CHECK(kPassBindings[3].pass == WarpPass::Pass3_FastSingleGather &&
              kPassBindings[3].uavMask == 2u,
          "Pass 3 binds output UAV u1");
}
static void TestA3_RecorderStubs() {
    Section("[A3] D3D12 & Vulkan command recorder stubs");
    using namespace warppulse::wrapper;
    warppulse::wp::WarpPulseKernelParamsBlock blk{};
    blk.outDimA = 1920u;
    blk.outDimB = 1080u;
    blk.depthDimDup[0] = 1920u;
    blk.depthDimDup[1] = 1080u;
    WarpPulseResourceBindings res{};
    D3D12CommandRecorderStub d3d12;
    WarpPulseRuntimeAdapter d3dAdapter(d3d12);
    d3dAdapter.EvaluateScatterGather(blk, res);
    CHECK(d3d12.commands().size() == 3u &&
              d3d12.commands()[0].pass == WarpPass::Pass0_DepthScatter &&
              d3d12.commands()[1].kind == RecordedCommand::Kind::ScatterBarrier &&
              d3d12.commands()[2].pass == WarpPass::Pass1_GatherInpaintComposite,
          "D3D12 records Pass 0 -> ScatterBarrier -> Pass 1");
    CHECK(d3d12.commands()[0].grid.x == 128u && d3d12.commands()[0].grid.y == 72u,
          "D3D12 Pass 0 scatter grid is 128x72");
    VulkanCommandRecorderStub vk;
    WarpPulseRuntimeAdapter vkAdapter(vk);
    vkAdapter.EvaluateFastPromote(blk, res);
    vkAdapter.EvaluatePassthrough(blk, res);
    CHECK(vk.commands().size() == 2u &&
              vk.commands()[0].pass == WarpPass::Pass3_FastSingleGather &&
              vk.commands()[1].pass == WarpPass::Pass2_PassthroughComposite,
          "Vulkan records Pass 3 and Pass 2");
    CHECK(vk.commands()[0].grid.x == 120u && vk.commands()[0].grid.y == 68u,
          "Vulkan Pass 3 output grid is 120x68");
}
static void TestA4_CpuRefBackend() {
    Section("[A4] WarpPulseRuntimeAdapter on CpuRefWarpPulseBackend");
    using namespace warppulse::wrapper;
    using namespace warppulse::warp_ref;
    constexpr uint32_t W = 8u, H = 8u;
    Image2D<Float4> hudless(W, H, Float4{0.1f, 0.2f, 0.3f, 0.5f});
    hudless.at(2, 3) = Float4{1.0f, 0.0f, 0.0f, 0.5f};
    Image2D<Float4> ui(W, H, Float4{0.0f, 0.0f, 0.0f, 0.0f});
    ui.at(0, 0) = Float4{0.0f, 1.0f, 0.0f, 0.5f};
    Image2D<float> depth(W, H, 0.5f);
    Image2D<ScatterEntry> scatter(W, H);
    Image2D<Float4> output(W, H);
    warppulse::wp::WarpPulseKernelParamsBlock blk{};
    blk.outDimA = W;
    blk.outDimB = H;
    blk.depthDimDup[0] = W;
    blk.depthDimDup[1] = H;
    blk.outputSubrect[2] = static_cast<int32_t>(W);
    blk.outputSubrect[3] = static_cast<int32_t>(H);
    blk.hudlessSubrect[2] = static_cast<int32_t>(W);
    blk.hudlessSubrect[3] = static_cast<int32_t>(H);
    blk.uiSubrect[2] = static_cast<int32_t>(W);
    blk.uiSubrect[3] = static_cast<int32_t>(H);
    blk.depthSubrect[2] = static_cast<int32_t>(W);
    blk.depthSubrect[3] = static_cast<int32_t>(H);
    SetIdentity(blk.camRelMatrixA);
    SetIdentity(blk.camRelMatrixB);
    WarpPulseResourceBindings res{};
    res.hudless = &hudless;
    res.ui = &ui;
    res.depth = &depth;
    res.scatterBuf = &scatter;
    res.output = &output;
    CpuRefWarpPulseBackend cpu;
    WarpPulseRuntimeAdapter adapter(cpu);
    adapter.EvaluatePassthrough(blk, res);
    CHECK(Near(output.at(2, 3).r, 1.0f) && Near(output.at(0, 0).a, 0.5f),
          "CpuRef adapter Pass 2 preserves marker & hudless.a");
    adapter.EvaluateFastPromote(blk, res);
    CHECK(Near(output.at(2, 3).r, 1.0f) && Near(output.at(0, 0).g, 0.6f),
          "CpuRef adapter Pass 3 preserves marker & composites UI");
    adapter.EvaluateScatterGather(blk, res);
    CHECK(Near(output.at(2, 3).r, 1.0f) && Near(output.at(0, 0).g, 0.6f),
          "CpuRef adapter Pass 0+1 preserves marker & composites UI");
}
namespace {
struct AdapterParamEntry {
    std::string key;
    int32_t     i32 = 0;
    uint32_t    u32 = 0;
    float       f32 = 0.0f;
    void*       ptr = nullptr;
    int         kind = 0;
};
struct AdapterMockParams final : warppulse::wp::WPParameter {
    std::vector<AdapterParamEntry> entries;
    AdapterParamEntry* find(const char* name) {
        for (auto& e : entries) {
            if (e.key == name) return &e;
        }
        return nullptr;
    }
    void setI32(const char* name, int32_t v) {
        if (auto* e = find(name)) { e->i32 = v; e->kind = 1; return; }
        entries.push_back(AdapterParamEntry{name, v, 0, 0.0f, nullptr, 1});
    }
    void setF32(const char* name, float v) {
        if (auto* e = find(name)) { e->f32 = v; e->kind = 3; return; }
        entries.push_back(AdapterParamEntry{name, 0, 0, v, nullptr, 3});
    }
    void setPtr(const char* name, void* v) {
        if (auto* e = find(name)) { e->ptr = v; e->kind = 4; return; }
        entries.push_back(AdapterParamEntry{name, 0, 0, 0.0f, v, 4});
    }
    int GetByName(const char* name, void* out) override {
        auto* e = find(name);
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
void MakeYawMatrix(float rad, float m[16]) {
    SetIdentity(m);
    const float c = std::cos(rad);
    const float s = std::sin(rad);
    m[0] = c;
    m[2] = s;
    m[8] = -s;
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
}
static void TestA5_LiveNgxLifecycle() {
    Section("[A5] Live WPWarpPulseCore + LaunchService lifecycle (Pass 3, Pass 0+1, Pass 2)");
    using namespace warppulse::wrapper;
    using namespace warppulse::warp_ref;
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
    WarpPulseResourceBindings res{};
    res.hudless = &hudless;
    res.ui = &ui;
    res.depth = &depth;
    res.noWarpMask = &mask;
    res.scatterBuf = &scatter;
    res.output = &output;
    uint64_t dummyResHud = 0x1001u, dummyResDepth = 0x1002u, dummyResOut = 0x1003u;
    uint64_t dummyResUi = 0x1004u, dummyResMask = 0x1005u;
    float idMat[16]{}, perspMat[16]{}, yaw1Deg[16]{}, yaw10Deg[16]{};
    SetIdentity(idMat);
    MakePerspectiveMatrix(perspMat);
    MakeYawMatrix(0.01745329f, yaw1Deg);
    MakeYawMatrix(0.1745329f, yaw10Deg);
    AdapterMockParams params;
    params.setI32("WarpPulse.Output.Width", static_cast<int32_t>(W));
    params.setI32("WarpPulse.Output.Height", static_cast<int32_t>(H));
    params.setPtr("HudlessColor", &dummyResHud);
    params.setPtr("Depth", &dummyResDepth);
    params.setPtr("Output", &dummyResOut);
    params.setPtr("UIColorAlpha", &dummyResUi);
    params.setPtr("NoWarpMask", &dummyResMask);
    params.setPtr("WarpPulse.WorldToViewMatrix", idMat);
    params.setPtr("WarpPulse.ViewToClipMatrix", perspMat);
    params.setPtr("WarpPulse.PrevRenderedViewToClipMatrix", perspMat);
    params.setPtr("WarpPulse.PrevRenderedWorldToViewMatrix", idMat);
    params.setI32("WarpPulse.DepthInverted", 1);
    D3D12CommandRecorderStub rec;
    WarpPulseRuntimeAdapter recAdapter(rec);
    CHECK(recAdapter.Init(0u) == 1u && recAdapter.isInitialized(),
          "Live adapter Init returns 1");
    warppulse::wp::FeatureHandle recHandle = nullptr;
    CHECK(recAdapter.CreateFeature(15u, &params, &recHandle) == 1u && recHandle != nullptr,
          "Live adapter CreateFeature returns 1");
    const auto* recKey = static_cast<const warppulse::wp::FeatureRegistryKey*>(recHandle);
    rec.clear();
    params.setPtr("WarpPulse.WorldToViewMatrix", yaw1Deg);
    params.setI32("WarpPulse.IsRenderedFrame", 0);
    CHECK(recAdapter.EvaluateFeature(nullptr, recKey, &params, res) == 1u,
          "EvaluateFeature <2 deg succeeds");
    bool sawP3 = false, sawScatter = false;
    for (const auto& cmd : rec.commands()) {
        if (cmd.kind == RecordedCommand::Kind::Dispatch && cmd.pass == WarpPass::Pass3_FastSingleGather) sawP3 = true;
        if (cmd.kind == RecordedCommand::Kind::Dispatch && cmd.pass == WarpPass::Pass0_DepthScatter) sawScatter = true;
        if (cmd.kind == RecordedCommand::Kind::ScatterBarrier) sawScatter = true;
    }
    CHECK(sawP3 && !sawScatter,
          "EvaluateFeature <2 deg deterministically dispatches Pass 3 without scatter");
    CHECK(rec.commands().size() == 1u &&
              rec.commands()[0].kind == RecordedCommand::Kind::Dispatch &&
              rec.commands()[0].pass == WarpPass::Pass3_FastSingleGather,
          "EvaluateFeature <2 deg issues exactly 1 dispatch (no spurious 1x1 pre-pass)");
    rec.clear();
    params.setPtr("WarpPulse.WorldToViewMatrix", yaw10Deg);
    params.setI32("WarpPulse.IsRenderedFrame", 0);
    CHECK(recAdapter.EvaluateFeature(nullptr, recKey, &params, res) == 1u,
          "EvaluateFeature >5 deg succeeds");
    bool sawP0 = false, sawBarrier = false, sawP1 = false;
    for (const auto& cmd : rec.commands()) {
        if (cmd.kind == RecordedCommand::Kind::Dispatch && cmd.pass == WarpPass::Pass0_DepthScatter) sawP0 = true;
        else if (sawP0 && cmd.kind == RecordedCommand::Kind::ScatterBarrier) sawBarrier = true;
        else if (sawBarrier && cmd.kind == RecordedCommand::Kind::Dispatch && cmd.pass == WarpPass::Pass1_GatherInpaintComposite) sawP1 = true;
    }
    CHECK(sawP0 && sawBarrier && sawP1,
          "EvaluateFeature >5 deg dispatches Pass 0 -> ScatterBarrier -> Pass 1");
    CHECK(rec.commands().size() == 3u,
          "EvaluateFeature >5 deg issues exactly 3 commands (Pass 0 -> Barrier -> Pass 1)");
    rec.clear();
    params.setPtr("WarpPulse.WorldToViewMatrix", idMat);
    params.setI32("WarpPulse.IsRenderedFrame", 1);
    CHECK(recAdapter.EvaluateFeature(nullptr, recKey, &params, res) == 1u,
          "EvaluateFeature rendered frame succeeds");
    CHECK(!rec.commands().empty() &&
              rec.commands()[0].pass == WarpPass::Pass2_PassthroughComposite,
          "EvaluateFeature rendered frame dispatches Pass 2");
    CHECK(rec.commands().size() == 1u,
          "EvaluateFeature rendered frame issues exactly 1 dispatch (no spurious 1x1 pre-pass)");
    CHECK(recAdapter.ReleaseFeature(recKey) == 1u, "Live adapter ReleaseFeature returns 1");
    recAdapter.Shutdown();
    CpuRefWarpPulseBackend cpu;
    WarpPulseRuntimeAdapter cpuAdapter(cpu);
    CHECK(cpuAdapter.Init(0u) == 1u, "CpuRef live adapter Init returns 1");
    warppulse::wp::FeatureHandle cpuHandle = nullptr;
    CHECK(cpuAdapter.CreateFeature(15u, &params, &cpuHandle) == 1u,
          "CpuRef live adapter CreateFeature returns 1");
    const auto* cpuKey = static_cast<const warppulse::wp::FeatureRegistryKey*>(cpuHandle);
    params.setPtr("WarpPulse.WorldToViewMatrix", idMat);
    params.setI32("WarpPulse.IsRenderedFrame", 1);
    CHECK(cpuAdapter.EvaluateFeature(nullptr, cpuKey, &params, res) == 1u,
          "CpuRef live EvaluateFeature Pass 2 succeeds");
    CHECK(Near(output.at(2, 3).r, 1.0f) && Near(output.at(0, 0).g, 0.6f) &&
              Near(output.at(0, 0).a, 0.75f),
          "CpuRef live Pass 2 preserves marker, UI composite, and hudless.a");
    cpuAdapter.ReleaseFeature(cpuKey);
    cpuAdapter.Shutdown();
}
static void TestA6_CleanRoomCApiShim() {
    Section("[A6] Clean-room C-ABI WP export shim");
    uint32_t minArch = 0u, minOs = 0u;
    CHECK(WarpPulse_GetFeatureRequirements(15u, &minArch, &minOs) == 1u &&
              minArch == 0x160u && minOs == 0x4A61u,
          "GetFeatureRequirements(15) returns arch 0x160 / OS 0x4A61");
    CHECK(WarpPulse_Init(0u) == 1u, "C-ABI Init returns 1");
    AdapterMockParams params;
    params.setI32("WarpPulse.Output.Width", 8);
    params.setI32("WarpPulse.Output.Height", 8);
    void* handle = nullptr;
    CHECK(WarpPulse_CreateFeature(15u, &params, &handle) == 1u && handle != nullptr,
          "C-ABI CreateFeature returns 1");
    CHECK(WarpPulse_ReleaseFeature(handle) == 1u, "C-ABI ReleaseFeature returns 1");
    WarpPulse_Shutdown();
}
int main() {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    std::printf("================================================================\n");
    std::printf("wrapper_adapter_tests — Release-6  wrapper scaffolding\n");
    std::printf("================================================================\n");
    TestA1_ConstantsPacking();
    TestA2_BindingTable();
    TestA3_RecorderStubs();
    TestA4_CpuRefBackend();
    TestA5_LiveNgxLifecycle();
    TestA6_CleanRoomCApiShim();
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
