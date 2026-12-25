#include "warppulse_types.h"
#include "warppulse_vtable.h"
#include <cstdint>
#include <cstring>
namespace warppulse::wp {
static int32_t FeatureStateVtable_PopulateParameters(void* ) {
 return 1;
}
static void* FeatureStateVtable_GetPayload(void* self) {
 return reinterpret_cast<void*>(reinterpret_cast<uintptr_t>(self) + 8);
}
static uint32_t FeatureStateVtable_GetPayloadSize(void* ) {
 return 0x198;
}
static const WpShaderParameterStructVtable kFeatureStateVtable = {
 nullptr,
 &FeatureStateVtable_PopulateParameters,
 &FeatureStateVtable_GetPayload,
 &FeatureStateVtable_GetPayloadSize,
};
WarpPulseFeatureEntry* FeatureState_ctor(WarpPulseFeatureEntry* entry) {
 entry->outputWidth = -1;
 entry->outputHeight = -1;
 entry->stateField0 = 0;
 entry->gpuObject = nullptr;
 entry->backbuffer = nullptr;
 entry->backbufferSubrect = Subrect{0, 0, 0, 0};
 entry->hudlessColor = nullptr;
 entry->hudlessSubrect = Subrect{0, 0, 0, 0};
 entry->uiColorAlpha = nullptr;
 entry->uiSubrect = Subrect{0, 0, 0, 0};
 entry->motionVectors = nullptr;
 entry->mvSubrect = Subrect{0, 0, 0, 0};
 entry->depth = nullptr;
 entry->depthSubrect = Subrect{0, 0, 0, 0};
 entry->noWarpMask = nullptr;
 entry->noWarpSubrect = Subrect{0, 0, 0, 0};
 entry->output = nullptr;
 entry->outputSubrect = Subrect{0, 0, 0, 0};
 entry->scatterBuffer = nullptr;
 entry->stateVtable =
 const_cast<WpShaderParameterStructVtable*>(&kFeatureStateVtable);
 entry->seedCounter = 0xA501;
 entry->flag1B0 = -1;
 std::memset(&entry->kernelBlock, 0, sizeof(WarpPulseKernelParamsBlock));
 return entry;
}
}
