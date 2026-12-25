#include <cmath>
#include <cstdint>
#include <cstdio>
#include "warppulse_matrix.h"
#include "warppulse_types.h"
#include "warppulse_warp_ref.h"
namespace {
using namespace warppulse::warp_ref;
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
bool IsFiniteColor(const Float4& c) {
    return std::isfinite(c.r) && std::isfinite(c.g) && std::isfinite(c.b) && std::isfinite(c.a);
}
}
static void TestW1() {
    Section("[W1] WarpPulseKernelParamsBlock (408 B) & grid math");
    static_assert(sizeof(warppulse::wp::WarpPulseKernelParamsBlock) == 408u);
    const volatile size_t paramBlockSize = sizeof(warppulse::wp::WarpPulseKernelParamsBlock);
    CHECK(paramBlockSize == 408u,
          "WarpPulseKernelParamsBlock == 408 bytes");
    const Grid2D sg = ComputeScatterGrid(1920u, 1080u);
    CHECK(sg.x == 128u && sg.y == 72u, "scatter grid 1920x1080 == 128x72");
    const Grid2D og = ComputeOutputGrid(1920u, 1080u);
    CHECK(og.x == 120u && og.y == 68u, "output grid 1920x1080 == 120x68");
}
static void TestW2() {
    Section("[W2] Pass 2 (blob2) passthrough + UI composite");
    Image2D<Float4> hudless(4, 4, Float4{0.2f, 0.4f, 0.6f, 1.0f});
    Image2D<Float4> ui(4, 4, Float4{0.0f, 0.0f, 0.0f, 0.0f});
    ui.at(1, 1) = Float4{1.0f, 0.0f, 0.0f, 0.5f};
    Image2D<Float4> out(4, 4);
    RunPass2_PassthroughComposite(hudless, nullptr, false, 0, 0, out);
    CHECK(Near(out.at(1, 1).r, 0.2f) && Near(out.at(1, 1).b, 0.6f), "no-UI passthrough matches");
    RunPass2_PassthroughComposite(hudless, &ui, false, 0, 0, out);
    CHECK(Near(out.at(1, 1).r, 0.6f) && Near(out.at(1, 1).g, 0.2f) && Near(out.at(1, 1).b, 0.3f),
          "straight-alpha UI composite");
    RunPass2_PassthroughComposite(hudless, &ui, true, 0, 0, out);
    CHECK(Near(out.at(1, 1).r, 1.1f) && Near(out.at(1, 1).g, 0.2f) && Near(out.at(1, 1).b, 0.3f),
          "premultiplied-alpha UI composite");
}
static void TestW6_ScatterPacking() {
    Section("[W6] 64-bit scatter-buffer packing & depth-inversion priority");
    const uint64_t nearRev = PackScatterEntry64(-3, 5, 0.8f, true, false);
    const uint64_t farRev  = PackScatterEntry64(1, -2, 0.2f, true, false);
    CHECK(nearRev > farRev, "reverse-Z near (0.8) beats far (0.2) in uint64 max");
    const uint64_t nearStd = PackScatterEntry64(-3, 5, 0.2f, false, false);
    const uint64_t farStd  = PackScatterEntry64(1, -2, 0.8f, false, false);
    CHECK(nearStd > farStd, "standard-Z near (0.2) beats far (0.8) in uint64 max");
    const uint64_t masked = PackScatterEntry64(0, 0, 0.0f, false, true);
    int16_t dx = 0, dy = 0;
    uint32_t key = 0;
    bool isMasked = false;
    UnpackScatterEntry64(nearStd, dx, dy, key, isMasked);
    CHECK(dx == -3 && dy == 5 && !isMasked, "unpacks signed (dx, dy) and mask flag");
    UnpackScatterEntry64(masked, dx, dy, key, isMasked);
    CHECK(isMasked && masked >= kScatterNoWarpSentinel,
          "NoWarpMask sentinel sets bit 32");
}
static void TestW7_Release6Refinements() {
    Section("[W7] Release-6 refinements: hudless.a, backbufferFlag, subrects, seed/radiusR");
    const Float4 base{0.2f, 0.4f, 0.6f, 0.25f};
    const Float4 ui{1.0f, 0.0f, 0.0f, 0.5f};
    const Float4 straight = CompositeUiPixel(base, ui, false);
    const Float4 premul   = CompositeUiPixel(base, ui, true);
    CHECK(Near(straight.a, 0.25f) && Near(premul.a, 0.25f),
          "CompositeUiPixel preserves base.a (hudless.a) for straight & premultiplied UI");
    constexpr uint32_t W = 6, H = 6;
    Image2D<Float4> hudless(W, H, Float4{0.1f, 0.1f, 0.1f, 1.0f});
    Image2D<Float4> backbuf(W, H, Float4{0.3f, 0.7f, 0.9f, 0.8f});
    Image2D<Float4> uiImg(W, H, Float4{1.0f, 0.0f, 0.0f, 1.0f});
    Image2D<float>  depth(W, H, 0.5f);
    Image2D<ScatterEntry> scatter(W, H);
    float id[16];
    SetIdentity(id);
    PassOptions bbOpts{};
    bbOpts.backbufferFlag = true;
    Image2D<Float4> out(W, H);
    RunPass2_PassthroughComposite(hudless, &uiImg, &backbuf, bbOpts, out);
    CHECK(Near(out.at(1, 1).g, 0.7f) && Near(out.at(1, 1).a, 0.8f),
          "Pass 2 backbufferFlag bypasses hudless+UI");
    RunPass3_FastSingleGatherWarp(hudless, depth, nullptr, &uiImg, &backbuf, id, bbOpts, out);
    CHECK(Near(out.at(2, 2).g, 0.7f) && Near(out.at(2, 2).a, 0.8f),
          "Pass 3 backbufferFlag bypasses hudless+UI");
    RunPass0_DepthScatter(depth, id, bbOpts, scatter);
    RunPass1_FullGatherInpaintComposite(hudless, scatter, nullptr, &uiImg, &backbuf, bbOpts, out);
    CHECK(Near(out.at(3, 3).g, 0.7f) && Near(out.at(3, 3).a, 0.8f),
          "Pass 1 backbufferFlag bypasses hudless+UI");
    PassOptions srOpts{};
    srOpts.outputSubrect  = Subrect2D{1, 1, 3, 3};
    srOpts.hudlessSubrect = Subrect2D{2, 2, 3, 3};
    hudless.at(2, 2) = Float4{0.9f, 0.2f, 0.4f, 1.0f};
    Image2D<Float4> srOut(W, H, Float4{0.0f, 0.0f, 0.0f, 1.0f});
    RunPass3_FastSingleGatherWarp(hudless, depth, nullptr, nullptr, nullptr, id, srOpts, srOut);
    CHECK(Near(srOut.at(1, 1).r, 0.9f) && Near(srOut.at(0, 0).r, 0.0f),
          "Pass 3 honors outputSubrect and hudlessSubrect offsets");
    const uint32_t h0 = HashBlueNoise2D(3u, 4u, 0u);
    const uint32_t h1 = HashBlueNoise2D(3u, 4u, 257u);
    CHECK(h0 != h1 && h0 == HashBlueNoise2D(3u, 4u, 0u),
          "HashBlueNoise2D incorporates seed (+0xC0) deterministically");
    Image2D<ScatterEntry> holeBuf(W, H, ScatterEntry{-1, -1, 1.0f, false});
    holeBuf.at(3, 0) = ScatterEntry{0, 0, 0.5f, true};
    hudless.at(0, 0) = Float4{0.0f, 0.8f, 0.0f, 1.0f};
    PassOptions inpaintOpts{};
    inpaintOpts.seed = 42u;
    inpaintOpts.radiusR = 1.0f;
    RunPass1_FullGatherInpaintComposite(hudless, holeBuf, nullptr, nullptr, nullptr, inpaintOpts, out);
    CHECK(Near(out.at(0, 0).g, 0.8f), "Pass 1 with radiusR=1 falls back when neighbor is >1px away");
}
static void TestW3() {
    Section("[W3] Pass 3 (blob3) fast single-gather warp");
    constexpr uint32_t W = 8, H = 8;
    Image2D<Float4> hudless(W, H, Float4{0.0f, 0.0f, 0.0f, 1.0f});
    Image2D<float> depth(W, H, 0.5f);
    Image2D<uint8_t> mask(W, H, 0u);
    hudless.at(2, 3) = Float4{1.0f, 0.0f, 0.0f, 1.0f};
    float id[16];
    SetIdentity(id);
    Image2D<Float4> out(W, H);
    RunPass3_FastSingleGatherWarp(hudless, depth, &mask, nullptr, id, false, out);
    CHECK(Near(out.at(2, 3).r, 1.0f), "identity warp preserves pixel (2,3)");
    float shift[16];
    SetIdentity(shift);
    shift[3] = -0.5f;
    RunPass3_FastSingleGatherWarp(hudless, depth, &mask, nullptr, shift, false, out);
    CHECK(Near(out.at(4, 3).r, 1.0f), "translation shifts pixel (2,3) -> (4,3)");
    mask.at(4, 3) = 1u;
    RunPass3_FastSingleGatherWarp(hudless, depth, &mask, nullptr, shift, false, out);
    CHECK(Near(out.at(4, 3).r, 0.0f), "NoWarpMask pins pixel (4,3)");
}
static void TestW4() {
    Section("[W4] Pass 0 + Pass 1 (blob0 + blob1) depth-scatter, gather & inpaint");
    constexpr uint32_t W = 8, H = 8;
    Image2D<Float4> hudless(W, H, Float4{0.1f, 0.5f, 0.2f, 1.0f});
    Image2D<float> depth(W, H, 0.5f);
    hudless.at(2, 4) = Float4{1.0f, 0.2f, 0.0f, 1.0f};
    float id[16];
    SetIdentity(id);
    Image2D<ScatterEntry> scatter(W, H);
    Image2D<Float4> out(W, H);
    RunPass0_DepthScatter(depth, id, false, scatter);
    RunPass1_FullGatherInpaintComposite(hudless, scatter, nullptr, nullptr, false, out);
    CHECK(Near(out.at(2, 4).r, 1.0f), "identity scatter+gather preserves (2,4)");
    float shift[16];
    SetIdentity(shift);
    shift[3] = 0.5f;
    RunPass0_DepthScatter(depth, shift, false, scatter);
    CHECK(!scatter.at(0, 4).valid, "disocclusion hole created at (0,4)");
    RunPass1_FullGatherInpaintComposite(hudless, scatter, nullptr, nullptr, false, out);
    CHECK(Near(out.at(4, 4).r, 1.0f), "scattered pixel lands at (4,4)");
    CHECK(IsFiniteColor(out.at(0, 4)) && out.at(0, 4).g > 0.0f, "hole (0,4) inpainted deterministically");
}
static void TestW5() {
    Section("[W5] End-to-end matrix chain integration (MatrixTranspose + InverseRigid)");
    float w2v[16];
    SetIdentity(w2v);
    w2v[12] = 0.25f;
    float invW2V[16];
    warppulse::wp::InverseRigid(invW2V, w2v);
    float camRelA[16];
    float camRelB[16];
    warppulse::wp::MatrixTranspose(camRelA, w2v);
    warppulse::wp::MatrixTranspose(camRelB, invW2V);
    CHECK(Near(camRelA[3], 0.25f) && Near(camRelB[3], -0.25f),
          "transposed rigid matrices carry opposite translation in col 3");
    constexpr uint32_t W = 8, H = 8;
    Image2D<Float4> hudless(W, H, Float4{0.2f, 0.2f, 0.8f, 1.0f});
    Image2D<float> depth(W, H, 0.5f);
    hudless.at(3, 3) = Float4{1.0f, 1.0f, 0.0f, 1.0f};
    Image2D<ScatterEntry> scatter(W, H);
    Image2D<Float4> out(W, H);
    RunPass0_DepthScatter(depth, camRelA, false, scatter);
    RunPass1_FullGatherInpaintComposite(hudless, scatter, nullptr, nullptr, false, out);
    CHECK(Near(out.at(4, 3).r, 1.0f) && Near(out.at(4, 3).g, 1.0f),
          "Pass 0+1 with EvaluateFeature camRelMatrixA shifts (3,3) -> (4,3)");
}
static void TestW8_BoundaryAudit() {
    Section("[W8] Release-22 boundary audit: odd sizes, clamp, MV (t3), seed chain");
    CHECK(ComputeScatterGrid(511u, 289u).x == 35u && ComputeScatterGrid(511u, 289u).y == 20u,
          "scatter grid 511x289 == 35x20");
    CHECK(ComputeOutputGrid(511u, 289u).x == 32u && ComputeOutputGrid(511u, 289u).y == 19u,
          "output grid 511x289 == 32x19");
    CHECK(ComputeScatterGrid(360u, 640u).x == 24u && ComputeScatterGrid(360u, 640u).y == 43u,
          "scatter grid 360x640 (portrait) == 24x43");
    uint32_t ox = 0, oy = 0;
    ClampToSubrect(-5, -3, Subrect2D{32, 18, 192, 108}, 256u, 144u, ox, oy);
    CHECK(ox == 32u && oy == 18u, "ClampToSubrect clamps negative locals to subrect origin");
    ClampToSubrect(999, 999, Subrect2D{32, 18, 192, 108}, 256u, 144u, ox, oy);
    CHECK(ox == 223u && oy == 125u, "ClampToSubrect clamps large locals to subrect far edge");
    const uint32_t h0 = HashBlueNoise2D(5u, 7u, 0u);
    const uint32_t h1 = HashBlueNoise2D(5u, 7u, 257u);
    const uint32_t h2 = HashBlueNoise2D(5u, 7u, 514u);
    CHECK(h0 != h1 && h1 != h2 && h0 != h2, "blue-noise hash differs across +257 seed steps");
    constexpr uint32_t W = 8, H = 8;
    Image2D<Float4> hudless(W, H, Float4{0.0f, 0.0f, 0.0f, 1.0f});
    hudless.at(3, 3) = Float4{1.0f, 0.0f, 0.0f, 1.0f};
    Image2D<float> depth(W, H, 0.5f);
    Image2D<Float2> mvs(W, H, Float2{0.0f, 0.0f});
    mvs.at(4, 3) = Float2{1.0f, 0.0f};
    float id[16];
    SetIdentity(id);
    PassOptions mvOpts{};
    mvOpts.hasMotionVectors = true;
    Image2D<Float4> out(W, H);
    RunPass3_FastSingleGatherWarp(hudless, depth, nullptr, nullptr, nullptr, id, mvOpts, out, &mvs);
    CHECK(Near(out.at(4, 3).r, 1.0f) && Near(out.at(2, 3).r, 0.0f),
          "Pass 3 MotionVectors shift sample (4,3) <- (3,3)");
    PassOptions oobOpts{};
    oobOpts.outputSubrect = Subrect2D{100, 100, 4, 4};
    Image2D<Float4> oobOut(W, H, Float4{0.25f, 0.25f, 0.25f, 1.0f});
    RunPass3_FastSingleGatherWarp(hudless, depth, nullptr, nullptr, nullptr, id, oobOpts, oobOut);
    CHECK(Near(oobOut.at(0, 0).r, 0.25f), "Pass 3 OOB output subrect leaves image untouched");
}
int main() {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    std::printf("================================================================\n");
    std::printf("warp_kernel_tests — Release-4 GPU kernel CPU reference models\n");
    std::printf("================================================================\n");
    TestW1();
    TestW2();
    TestW3();
    TestW4();
    TestW5();
    TestW6_ScatterPacking();
    TestW7_Release6Refinements();
    TestW8_BoundaryAudit();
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
