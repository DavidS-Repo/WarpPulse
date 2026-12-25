#include <cstdint>
#include "warppulse_predict_plugin.h"
#include "warppulse_predict_stubs.h"
namespace sl::predict {
namespace {
constexpr const char kSourceFile[] =
 "C:\\JF141tB-J\\0\\warplink\\sdk\\source\\plugins\\wp.predict\\predictEntry.cpp";
}
Result slPredictGetCameraDataInternal(void* ,
 uint32_t frameId,
 PredictCameraData* outData) {
 const CameraLookupResult res = CameraRing_Get(&gCore->cameraRing, frameId);
 if (res.valid != 0u) {
 *outData = res.data;
 return Result::eOk;
 }
 SlLogEmit(ConsoleForeground::eYellow, kSourceFile, 0x275u,
 "slPredictGetCameraDataInternal", LogType::eWarn, 1u,
 "Could not get camera data for frame %d", frameId);
 return Result::eErrorInvalidIntegration;
}
}
