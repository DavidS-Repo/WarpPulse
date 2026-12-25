#include "warppulse_arch.h"
#include <cstdio>
using namespace warppulse::wrapper;
static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { ++failures; std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #cond); } } while (0)
int main() {
    using A = WarpPulseGpuArch;
    CHECK(classifyArch(0x1002, 0x7550) == A::Rdna4_Gfx12);
    CHECK(classifyArch(0x1002, 0x7590) == A::Rdna4_Gfx12);
    CHECK(classifyArch(0x1002, 0x75a0) == A::Unknown);
    CHECK(classifyArch(0x1002, 0x744c) == A::Rdna3_Gfx11);
    CHECK(classifyArch(0x1002, 0x747e) == A::Rdna3_Gfx11);
    CHECK(classifyArch(0x1002, 0x7480) == A::Rdna3_Gfx11);
    CHECK(classifyArch(0x1002, 0x73f0) == A::Rdna3_Gfx11);
    CHECK(classifyArch(0x1002, 0x73af) == A::Rdna2_Gfx10);
    CHECK(classifyArch(0x1002, 0x73bf) == A::Rdna2_Gfx10);
    CHECK(classifyArch(0x1002, 0x73df) == A::Rdna2_Gfx10);
    CHECK(classifyArch(0x1002, 0x73ff) == A::Rdna2_Gfx10);
    CHECK(classifyArch(0x1002, 0x743f) == A::Rdna2_Gfx10);
    CHECK(classifyArch(0x1002, 0x731f) == A::Rdna1_Gfx9);
    CHECK(classifyArch(0x1002, 0x7340) == A::Rdna1_Gfx9);
    CHECK(classifyArch(0x1002, 0x7360) == A::Rdna1_Gfx9);
    CHECK(classifyArch(0x1002, 0x1234) == A::Unknown);
    CHECK(classifyArch(0x10de, 0x2684) == A::NonAmd);
    CHECK(classifyArch(0x8086, 0x4692) == A::NonAmd);
    CHECK(waveSizeFor(A::Rdna4_Gfx12) == 64u);
    CHECK(waveSizeFor(A::Rdna3_Gfx11) == 32u);
    CHECK(waveSizeFor(A::Rdna2_Gfx10) == 32u);
    CHECK(waveSizeFor(A::Rdna1_Gfx9) == 32u);
    CHECK(waveSizeFor(A::NonAmd) == 0u);
    WarpPulseGpuDesc d; d.vendorId = 0x1002; d.deviceId = 0x7550;
    d.features.shaderInt64 = true; d.features.shaderBufferInt64Atomics = true;
    CHECK(hasNative64BitAtomics(d));
    d.features.shaderBufferInt64Atomics = false;
    CHECK(!hasNative64BitAtomics(d));
    d.features.int64ShaderOps = true;
    CHECK(hasNative64BitAtomics(d));
    CHECK(std::string(shaderVariantFor(A::Rdna4_Gfx12)) == "gfx12");
    CHECK(std::string(shaderVariantFor(A::Rdna1_Gfx9)) == "gfx9");
    CHECK(std::string(shaderVariantFor(A::NonAmd)) == "generic");
    CHECK(std::string(archName(A::Rdna4_Gfx12)) == "Rdna4_Gfx12");
    std::printf("%s (%d failures)\n", failures ? "FAILURES PRESENT" : "ALL TESTS PASSED", failures);
    return failures ? 1 : 0;
}
