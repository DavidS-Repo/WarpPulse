#include "warppulse_backend.h"
#include "warppulse_backend_vulkan.h"
#include "warppulse_runtime_adapter.h"
#include <cmath>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <vector>
namespace warppulse::wp { uint32_t gInstanceCounter = 0x4000u; }
using namespace warppulse::wrapper;
using namespace warppulse::warp_ref;
static int failures = 0;
#define CHECK(c, ...) do { if (!(c)) { ++failures; std::printf("FAIL %d %s\n", __LINE__, #c); } } while (0)
static void SetIdentity(float m[16]) { for (int i = 0; i < 16; ++i) m[i] = (i % 5 == 0) ? 1.0f : 0.0f; }
static void MakeYaw(float rad, float m[16]) {
    SetIdentity(m);
    const float c = std::cos(rad), s = std::sin(rad);
    m[0] = c; m[2] = s; m[8] = -s; m[10] = c;
}
static warppulse::wp::WarpPulseKernelParamsBlock MakeBlock(uint32_t w, uint32_t h) {
    warppulse::wp::WarpPulseKernelParamsBlock blk{};
    blk.outDimA = w; blk.outDimB = h;
    blk.depthDimDup[0] = w; blk.depthDimDup[1] = h;
    blk.outputSubrect[2] = static_cast<int32_t>(w); blk.outputSubrect[3] = static_cast<int32_t>(h);
    blk.backbufferSubrect[2] = static_cast<int32_t>(w); blk.backbufferSubrect[3] = static_cast<int32_t>(h);
    blk.hudlessSubrect[2] = static_cast<int32_t>(w); blk.hudlessSubrect[3] = static_cast<int32_t>(h);
    blk.uiSubrect[2] = static_cast<int32_t>(w); blk.uiSubrect[3] = static_cast<int32_t>(h);
    blk.depthSubrect[2] = static_cast<int32_t>(w); blk.depthSubrect[3] = static_cast<int32_t>(h);
    blk.noWarpSubrect[2] = static_cast<int32_t>(w); blk.noWarpSubrect[3] = static_cast<int32_t>(h);
    blk.seed = 257u; blk.radiusR = 3.0f; blk.flag3D0 = true;
    SetIdentity(blk.camRelMatrixA); SetIdentity(blk.camRelMatrixB);
    return blk;
}
static bool ImagesMatch(const Image2D<Float4>& a, const Image2D<Float4>& b, float eps = 1e-4f) {
    if (a.width() != b.width() || a.height() != b.height()) return false;
    for (uint32_t y = 0; y < a.height(); ++y)
        for (uint32_t x = 0; x < a.width(); ++x) {
            const auto& pa = a.at(x, y); const auto& pb = b.at(x, y);
            if (!std::isfinite(pb.r) || !std::isfinite(pb.g) || !std::isfinite(pb.b) || !std::isfinite(pb.a)) return false;
            if (std::fabs(pa.r - pb.r) > eps || std::fabs(pa.g - pb.g) > eps ||
                std::fabs(pa.b - pb.b) > eps || std::fabs(pa.a - pb.a) > eps) {
                std::printf("    mismatch (%u,%u): ref=(%.4f,%.4f,%.4f,%.4f) got=(%.4f,%.4f,%.4f,%.4f)\n",
                            x, y, pa.r, pa.g, pa.b, pa.a, pb.r, pb.g, pb.b, pb.a);
                return false;
            }
        }
    return true;
}
int main() {
    const char* g = std::getenv("WARPPULSE_EMULATE_GFX");
    std::fprintf(stderr, "emulate gfx=%s\n", g ? g : "gfx12");
    VulkanWarpPulseBackend be(WARPPULSE_SHADER_DIR);
    std::fprintf(stderr, "backend constructed available=%d err=%s\n", (int)be.isAvailable(), be.lastError().c_str());
    CHECK(be.isAvailable());
    std::printf("  arch=%s wave=%u variant=%s\n", be.archName(), waveSizeFor(be.arch()), shaderVariantFor(be.arch()));
    if (g && std::strcmp(g, "gfx9") == 0)  { CHECK(be.arch() == WarpPulseGpuArch::Rdna1_Gfx9);  CHECK(waveSizeFor(be.arch()) == 32u); }
    if (g && std::strcmp(g, "gfx10") == 0) { CHECK(be.arch() == WarpPulseGpuArch::Rdna2_Gfx10); CHECK(waveSizeFor(be.arch()) == 32u); }
    if (g && std::strcmp(g, "gfx11") == 0) { CHECK(be.arch() == WarpPulseGpuArch::Rdna3_Gfx11); CHECK(waveSizeFor(be.arch()) == 32u); }
    if (!g || std::strcmp(g, "gfx12") == 0) { CHECK(be.arch() == WarpPulseGpuArch::Rdna4_Gfx12); CHECK(waveSizeFor(be.arch()) == 64u); }
    // Variant blobs exist on disk for the emulated variant.
    const std::string variantDir = std::string(WARPPULSE_SHADER_DIR) + "/" + shaderVariantFor(be.arch());
    for (const char* n : {"pass0_depth_scatter.spv", "pass1_gather_inpaint_composite.spv",
                          "pass2_passthrough_composite.spv", "pass3_fast_single_gather.spv"}) {
        CHECK(std::filesystem::is_regular_file(variantDir + "/" + n));
    }
    if (!be.isAvailable()) { std::printf("%d failures\n", failures); return 1; }
    // Real dispatch + CPU parity on GFX12 silicon using the emulated variant's SPIR-V.
    // Proves variant load + dispatch only; driver behaviour is untested on hardware.
    CpuRefWarpPulseBackend cpu;
    WarpPulseRuntimeAdapter cpuAdapter(cpu);
    WarpPulseRuntimeAdapter vkAdapter(be);
    constexpr uint32_t W = 16u, H = 16u;
    Image2D<Float4> hudless(W, H, Float4{0.15f, 0.25f, 0.35f, 0.8f});
    Image2D<Float4> backbuffer(W, H, Float4{0.9f, 0.1f, 0.2f, 1.0f});
    Image2D<Float4> ui(W, H, Float4{0.0f, 0.0f, 0.0f, 0.0f});
    Image2D<float> depth(W, H, 0.5f);
    Image2D<uint8_t> mask(W, H, 0u);
    for (uint32_t y = 0; y < H; ++y)
        for (uint32_t x = 0; x < W; ++x) {
            hudless.at(x, y) = Float4{static_cast<float>(x) / 15.0f, static_cast<float>(y) / 15.0f, 0.3f, 0.75f};
            depth.at(x, y) = 0.25f + 0.5f * (static_cast<float>(x) / 15.0f);
        }
    ui.at(0, 0) = Float4{0.0f, 1.0f, 0.0f, 0.5f};
    ui.at(5, 7) = Float4{1.0f, 1.0f, 0.0f, 0.25f};
    mask.at(0, 0) = 1u;
    Image2D<ScatterEntry> scatterCpu(W, H);
    Image2D<Float4> outCpu(W, H), outVk(W, H);
    WarpPulseResourceBindings resCpu{&backbuffer, &hudless, &ui, &depth, &mask, &scatterCpu, &outCpu};
    WarpPulseResourceBindings resVk{&backbuffer, &hudless, &ui, &depth, &mask, nullptr, &outVk};
    auto blk = MakeBlock(W, H);
    cpuAdapter.EvaluatePassthrough(blk, resCpu);
    vkAdapter.EvaluatePassthrough(blk, resVk);
    CHECK(ImagesMatch(outCpu, outVk), "emulated Pass 2 == CPU ref");
    cpuAdapter.EvaluateScatterGather(blk, resCpu);
    vkAdapter.EvaluateScatterGather(blk, resVk);
    CHECK(ImagesMatch(outCpu, outVk), "emulated Pass 0+1 identity == CPU ref");
    MakeYaw(0.1745329f, blk.camRelMatrixB);
    cpuAdapter.EvaluateScatterGather(blk, resCpu);
    vkAdapter.EvaluateScatterGather(blk, resVk);
    CHECK(ImagesMatch(outCpu, outVk), "emulated Pass 0+1 10deg == CPU ref");
    CHECK(!be.deviceLost(), "no Vulkan device lost during emulated dispatch");
    std::printf("  dispatch+parity on %s variant (GFX12 silicon; driver behaviour untested on hardware)\n", shaderVariantFor(be.arch()));
    std::printf("%d checks, %d failures\n", 12, failures);
    std::printf("%s\n", failures ? "FAILURES PRESENT" : "ALL TESTS PASSED");
    return failures ? 1 : 0;
}
