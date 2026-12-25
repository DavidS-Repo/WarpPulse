#include <cstdint>
#include "warppulse_predict_plugin.h"
#include "warppulse_predict_stubs.h"
namespace sl::predict {
Result slPredictSleep(IFrameToken* frameToken) {
 PredictMarkerStruct markerStruct{};
 markerStruct.base.next = (frameToken != nullptr)
 ? frameToken->asBaseStructure()
 : nullptr;
 markerStruct.base.structType = kPredictMarkerGuid;
 markerStruct.base.structVersion = 1u;
 markerStruct.marker = 0x1000u;
 return slSetData(&markerStruct.base, nullptr);
}
}
