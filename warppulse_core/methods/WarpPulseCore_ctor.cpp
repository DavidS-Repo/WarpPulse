#include "warppulse_types.h"
#include <cstdint>
#include <new>
namespace warppulse::wp {
void VectorAssignFill(uint64_t** controlBlock, uint64_t count, uint64_t fillValue);
WPWarpPulseCore* WPWarpPulseCore_ctor(WPWarpPulseCore* core, uint32_t deviceType) {
 core->label = rdata::kNaLabel;
 core->f08 = 0;
 core->f10 = 0;
 core->f18 = 0;
 core->f20 = 0;
 core->f28 = 0;
 core->f30 = 0;
 core->f38 = 0;
 *reinterpret_cast<uint32_t*>(&core->f40) = 0;
 core->f68 = 0;
 core->f70 = 0.0f;
 core->listSentinel = nullptr;
 core->liveCount = 0;
 auto* node = static_cast<uint8_t*>(operator new(sizeof(WarpPulseFeatureEntry)));
 *reinterpret_cast<uint64_t*>(node) = reinterpret_cast<uint64_t>(node);
 *reinterpret_cast<uint64_t*>(node + 8) = reinterpret_cast<uint64_t>(node);
 core->listSentinel = node;
 core->bucketVecBegin = 0;
 core->bucketVecEnd = 0;
 core->bucketVecCap = 0;
 core->bucketMask = 7;
 core->bucketCount = 8;
 core->f70 = 1.0f;
 VectorAssignFill(reinterpret_cast<uint64_t**>(&core->bucketVecBegin), 16,
 reinterpret_cast<uint64_t>(core->listSentinel));
 core->service = nullptr;
 core->fB8 = 1;
 core->fC0 = 0;
 core->fC8 = 0;
 core->mipLevel = 3;
 *reinterpret_cast<uint16_t*>(&core->flagD0) = 0x0101;
 core->fD4 = 0;
 core->deviceType = deviceType;
 return core;
}
}
