#pragma once
#include <cstdint>
#include <string>
namespace warppulse::wrapper {
enum class WarpPulseGpuArch { Unknown, Rdna1_Gfx9, Rdna2_Gfx10, Rdna3_Gfx11, Rdna4_Gfx12, NonAmd };
struct WarpPulseArchFeatures {
 bool shaderInt64 = false;
 bool shaderBufferInt64Atomics = false;
 bool subgroupVote = false;
 bool subgroupShuffle = false;
 bool subgroupBallot = false;
 bool int64ShaderOps = false;
 uint32_t highestShaderModel = 0;
 uint32_t subgroupSize = 0;
 uint32_t maxComputeWorkGroupSize = 0;
 uint32_t maxComputeWorkGroupInvocations = 0;
};
struct WarpPulseGpuDesc {
 uint16_t vendorId = 0;
 uint16_t deviceId = 0;
 WarpPulseArchFeatures features;
};
inline const char* archName(WarpPulseGpuArch a) noexcept {
 switch (a) {
 case WarpPulseGpuArch::Rdna1_Gfx9: return "Rdna1_Gfx9";
 case WarpPulseGpuArch::Rdna2_Gfx10: return "Rdna2_Gfx10";
 case WarpPulseGpuArch::Rdna3_Gfx11: return "Rdna3_Gfx11";
 case WarpPulseGpuArch::Rdna4_Gfx12: return "Rdna4_Gfx12";
 case WarpPulseGpuArch::NonAmd: return "NonAmd";
 default: return "Unknown";
 }
}
WarpPulseGpuArch classifyArch(uint16_t vendorId, uint16_t deviceId) noexcept;
WarpPulseGpuArch classifyArch(const WarpPulseGpuDesc& d) noexcept;
uint32_t waveSizeFor(WarpPulseGpuArch a) noexcept;
bool hasNative64BitAtomics(const WarpPulseGpuDesc& d) noexcept;
const char* shaderVariantFor(WarpPulseGpuArch a) noexcept;
std::string archToString(WarpPulseGpuArch a);
}
