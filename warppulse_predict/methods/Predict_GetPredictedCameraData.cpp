#include <cstdint>
#include "warppulse_predict_plugin.h"
#include "warppulse_predict_stubs.h"
namespace sl::predict {
Result slPredictGetPredictedCameraData(void* ,
 IFrameToken* frameToken,
 PredictPredictedCameraData* outData) {
 PredictContext* core = gCore;
 core->predictedCameraRequested = 1u;
 const uint32_t frameId = frameToken->getFrameIndex();
 const PredictedCameraLookupResult res =
 PredictedCameraRing_Get(&core->predictedCameraRing, frameId);
 if (res.valid == 0u) {
 SlLogEmit(ConsoleForeground::eYellow,
 "C:\\JF141tB-J\\0\\warplink\\sdk\\source\\plugins\\wp.predict\\predictEntry.cpp",
 0x296u, "slPredictGetPredictedCameraData", LogType::eWarn, 1u,
 "Could not get predicted camera data for frame %d", frameId);
 return Result::eErrorInvalidIntegration;
 }
 *outData = res.data;
 return Result::eOk;
}
}
