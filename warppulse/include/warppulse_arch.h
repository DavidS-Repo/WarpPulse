#pragma once
#include <cstdint>
#include <string>
namespace warppulse::wrapper {
enum class WarpPulseGpuVendor { Unknown, Amd, Nvidia, Intel };
enum class WarpPulseGpuArch { Unknown, Rdna1_Gfx9, Rdna2_Gfx10, Rdna3_Gfx11, Rdna4_Gfx12, NonAmd };
enum class WarpPulseNvidiaArch { Unknown, Pascal_Sm61, Turing_Sm75, Ampere_Sm86, Ada_Sm89, Blackwell_Sm120 };
enum class WarpPulseIntelArch { Unknown, Dg1_XeLp, Alchemist_XeHpg, Battlemage_Xe2Hpg };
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
inline const char* nvidiaArchName(WarpPulseNvidiaArch a) noexcept {
 switch (a) {
 case WarpPulseNvidiaArch::Pascal_Sm61: return "Pascal_Sm61";
 case WarpPulseNvidiaArch::Turing_Sm75: return "Turing_Sm75";
 case WarpPulseNvidiaArch::Ampere_Sm86: return "Ampere_Sm86";
 case WarpPulseNvidiaArch::Ada_Sm89: return "Ada_Sm89";
 case WarpPulseNvidiaArch::Blackwell_Sm120: return "Blackwell_Sm120";
 default: return "Unknown";
 }
}
inline const char* intelArchName(WarpPulseIntelArch a) noexcept {
 switch (a) {
 case WarpPulseIntelArch::Dg1_XeLp: return "Dg1_XeLp";
 case WarpPulseIntelArch::Alchemist_XeHpg: return "Alchemist_XeHpg";
 case WarpPulseIntelArch::Battlemage_Xe2Hpg: return "Battlemage_Xe2Hpg";
 default: return "Unknown";
 }
}
WarpPulseGpuVendor classifyVendor(uint16_t vendorId) noexcept;
WarpPulseGpuArch classifyArch(uint16_t vendorId, uint16_t deviceId) noexcept;
WarpPulseGpuArch classifyArch(const WarpPulseGpuDesc& d) noexcept;
WarpPulseNvidiaArch classifyNvidiaArch(uint16_t vendorId, uint16_t deviceId) noexcept;
WarpPulseIntelArch classifyIntelArch(uint16_t vendorId, uint16_t deviceId) noexcept;
uint32_t waveSizeFor(WarpPulseGpuArch a) noexcept;
uint32_t effectiveWaveSize(const WarpPulseGpuDesc& d) noexcept;
bool hasNative64BitAtomics(const WarpPulseGpuDesc& d) noexcept;
const char* shaderVariantFor(WarpPulseGpuArch a) noexcept;
std::string archToString(WarpPulseGpuArch a);
}
