#include "warppulse_types.h"
#include <cstdint>
namespace warppulse::wp {
namespace fatbin_desc {
inline constexpr uint64_t kBlob0Ptr = 0;
inline constexpr uint32_t kBlob0Size = 40176u;
inline constexpr uint64_t kBlob1Ptr = 0;
inline constexpr uint32_t kBlob1Size = 124592u;
inline constexpr uint64_t kBlob2Ptr = 0;
inline constexpr uint32_t kBlob2Size = 16168u;
inline constexpr uint64_t kBlob3Ptr = 0;
inline constexpr uint32_t kBlob3Size = 46168u;
}
uint32_t WPWarpPulse_SetupShaderDescriptor(WPWarpPulseCore* core) {
 core->f08 = fatbin_desc::kBlob0Ptr;
 core->f10 = fatbin_desc::kBlob0Size;
 core->f18 = fatbin_desc::kBlob1Ptr;
 core->f20 = fatbin_desc::kBlob1Size;
 core->f28 = fatbin_desc::kBlob2Ptr;
 core->f30 = fatbin_desc::kBlob2Size;
 core->f38 = fatbin_desc::kBlob3Ptr;
 *reinterpret_cast<uint32_t*>(&core->f40) = fatbin_desc::kBlob3Size;
 core->label = "fatbin";
 return 0;
}
}
