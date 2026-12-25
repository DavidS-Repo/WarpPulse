#include <cstdint>
#include "warppulse_predict_plugin.h"
#include "warppulse_predict_stubs.h"
namespace sl::predict {
int32_t Predict_GetInternalSharedData(PredictInternalSharedData* data) {
 if (data != nullptr && data->base.structType == kPredictInternalSharedDataGuid) {
 data->fnSlot20 = reinterpret_cast<void*>(&slPredictSetMarker);
 data->fnSlot28 = reinterpret_cast<void*>(&slPredictGetCameraDataInternal);
 data->fnSlot30 = reinterpret_cast<void*>(&Predict_SetSleepFence);
 data->fnSlot38 = nullptr;
 data->fnSlot40 = reinterpret_cast<void*>(&Predict_GetFrameSimTimeDeltaUs);
 data->fnSlot48 = reinterpret_cast<void*>(&Predict_RegisterCameraDataCallback);
 if (data->base.structVersion > 6u) {
 data->base.structVersion = 6u;
 }
 return 0;
 }
 SlLogEmit(ConsoleForeground::eRed,
 "C:\\JF141tB-J\\0\\warplink\\sdk\\source\\plugins\\wp.predict\\predictEntry.cpp",
 0x1FBu, "getSharedData", LogType::eError, 1u,
 "Invalid request is made for shared data");
 return 1;
}
}
