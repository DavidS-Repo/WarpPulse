#include "warppulse_arch.h"
#include <algorithm>
namespace warppulse::wrapper {
namespace {
bool inSet(uint16_t id, std::initializer_list<uint16_t> s) {
 return std::any_of(s.begin(), s.end(), [id](uint16_t v) { return v == id; });
}
}
WarpPulseGpuVendor classifyVendor(uint16_t vendorId) noexcept {
 switch (vendorId) {
 case 0x1002u: return WarpPulseGpuVendor::Amd;
 case 0x10DEu: return WarpPulseGpuVendor::Nvidia;
 case 0x8086u: return WarpPulseGpuVendor::Intel;
 default: return WarpPulseGpuVendor::Unknown;
 }
}
WarpPulseGpuArch classifyArch(uint16_t vendorId, uint16_t deviceId) noexcept {
 if (vendorId != 0x1002u) return WarpPulseGpuArch::NonAmd;
 if (deviceId >= 0x7550u && deviceId <= 0x759Fu) return WarpPulseGpuArch::Rdna4_Gfx12;
 if (deviceId >= 0x7440u && deviceId <= 0x74FFu) return WarpPulseGpuArch::Rdna3_Gfx11;
 if (deviceId == 0x73f0u) return WarpPulseGpuArch::Rdna3_Gfx11;
 if (inSet(deviceId, {0x73a1,0x73a2,0x73a3,0x73a5,0x73ab,0x73ae,0x73af,0x73bf,0x73c3,0x73ce,0x73df,0x73e0,0x73e1,0x73e3,0x73ef,0x73ff,0x7421,0x7422,0x7423,0x7424,0x743f}))
 return WarpPulseGpuArch::Rdna2_Gfx10;
 if (deviceId >= 0x7300u && deviceId <= 0x736Fu) return WarpPulseGpuArch::Rdna1_Gfx9;
 return WarpPulseGpuArch::Unknown;
}
WarpPulseGpuArch classifyArch(const WarpPulseGpuDesc& d) noexcept { return classifyArch(d.vendorId, d.deviceId); }
WarpPulseNvidiaArch classifyNvidiaArch(uint16_t vendorId, uint16_t deviceId) noexcept {
 if (vendorId != 0x10DEu) return WarpPulseNvidiaArch::Unknown;
 if ((deviceId >= 0x1B00u && deviceId <= 0x1CFFu) || (deviceId >= 0x1D00u && deviceId <= 0x1D5Fu))
 return WarpPulseNvidiaArch::Pascal_Sm61;
 if ((deviceId >= 0x1E00u && deviceId <= 0x1FFFu) || (deviceId >= 0x2180u && deviceId <= 0x21FFu))
 return WarpPulseNvidiaArch::Turing_Sm75;
 if (deviceId >= 0x2200u && deviceId <= 0x25FFu)
 return WarpPulseNvidiaArch::Ampere_Sm86;
 if (deviceId >= 0x2600u && deviceId <= 0x28FFu)
 return WarpPulseNvidiaArch::Ada_Sm89;
 if (deviceId >= 0x2B00u && deviceId <= 0x2FFFu)
 return WarpPulseNvidiaArch::Blackwell_Sm120;
 return WarpPulseNvidiaArch::Unknown;
}
WarpPulseIntelArch classifyIntelArch(uint16_t vendorId, uint16_t deviceId) noexcept {
 if (vendorId != 0x8086u) return WarpPulseIntelArch::Unknown;
 if (deviceId >= 0x4905u && deviceId <= 0x490Fu) return WarpPulseIntelArch::Dg1_XeLp;
 if (deviceId >= 0x5690u && deviceId <= 0x56CFu) return WarpPulseIntelArch::Alchemist_XeHpg;
 if (deviceId >= 0xE200u && deviceId <= 0xE22Fu) return WarpPulseIntelArch::Battlemage_Xe2Hpg;
 return WarpPulseIntelArch::Unknown;
}
uint32_t waveSizeFor(WarpPulseGpuArch a) noexcept {
 switch (a) {
 case WarpPulseGpuArch::Rdna4_Gfx12: return 64u;
 case WarpPulseGpuArch::Rdna1_Gfx9:
 case WarpPulseGpuArch::Rdna2_Gfx10:
 case WarpPulseGpuArch::Rdna3_Gfx11: return 32u;
 default: return 0u;
 }
}
uint32_t effectiveWaveSize(const WarpPulseGpuDesc& d) noexcept {
 const uint32_t amdWave = waveSizeFor(classifyArch(d));
 if (amdWave != 0u) return amdWave;
 if (d.vendorId == 0x10DEu) return 32u;
 if (d.features.subgroupSize != 0u) return d.features.subgroupSize;
 if (d.vendorId == 0x8086u && classifyIntelArch(d.vendorId, d.deviceId) != WarpPulseIntelArch::Unknown) return 16u;
 return 0u;
}
bool hasNative64BitAtomics(const WarpPulseGpuDesc& d) noexcept {
 if (d.features.int64ShaderOps) return true;
 return d.features.shaderInt64 && d.features.shaderBufferInt64Atomics;
}
const char* shaderVariantFor(WarpPulseGpuArch a) noexcept {
 switch (a) {
 case WarpPulseGpuArch::Rdna4_Gfx12: return "gfx12";
 case WarpPulseGpuArch::Rdna3_Gfx11: return "gfx11";
 case WarpPulseGpuArch::Rdna2_Gfx10: return "gfx10";
 case WarpPulseGpuArch::Rdna1_Gfx9: return "gfx9";
 default: return "generic";
 }
}
std::string archToString(WarpPulseGpuArch a) { return archName(a); }
}
