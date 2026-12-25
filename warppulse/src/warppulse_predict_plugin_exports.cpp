#include "warppulse_predict_plugin_exports.h"
#include <cstring>
#include "warppulse_predict_plugin.h"
#include "warppulse_predict_stubs.h"
namespace {
struct MockObj { void** vtable; };
static int32_t MockPredictSetMarker(sl::predict::ICompute*, uint32_t, uint32_t) {
 return 0;
}
sl::predict::PredictContext g_ctx{};
sl::predict::CameraRingEntry<sl::predict::PredictCameraData>
 g_camSlots[sl::predict::kCameraRingSize]{};
sl::predict::CameraRingEntry<sl::predict::PredictPredictedCameraData>
 g_predSlots[sl::predict::kCameraRingSize]{};
void* g_compVt[84]{};
MockObj g_compObj{ g_compVt };
bool g_initialized = false;
}
extern "C" {
WP_PREDICT_API void* wpGetPluginFunction(const char* functionName) {
 return sl::predict::wpGetPluginFunction(functionName);
}
WP_PREDICT_API uint32_t WarpPulse_Predict_InitContext(void) {
 g_ctx = sl::predict::PredictContext{};
 g_ctx.cameraRing.first = g_camSlots;
 g_ctx.cameraRing.last = g_camSlots + sl::predict::kCameraRingSize;
 g_ctx.cameraRing.end = g_camSlots + sl::predict::kCameraRingSize;
 g_ctx.predictedCameraRing.first = g_predSlots;
 g_ctx.predictedCameraRing.last = g_predSlots + sl::predict::kCameraRingSize;
 g_ctx.predictedCameraRing.end = g_predSlots + sl::predict::kCameraRingSize;
 g_compVt[0x298 / 8] = reinterpret_cast<void*>(&MockPredictSetMarker);
 g_compObj.vtable = g_compVt;
 g_ctx.compute = reinterpret_cast<sl::predict::ICompute*>(&g_compObj);
 sl::predict::gCore = &g_ctx;
 g_initialized = true;
 return 1u;
}
WP_PREDICT_API int32_t WarpPulse_Predict_GetInternalSharedData(void* outSharedData) {
 return sl::predict::Predict_GetInternalSharedData(
 static_cast<sl::predict::PredictInternalSharedData*>(outSharedData));
}
WP_PREDICT_API int32_t WarpPulse_Predict_PushCameraAndPredict(
 uint32_t frameId,
 const float curWorldToView[16],
 const float curViewToClip[16],
 const float prevWorldToView[16],
 float outPredictedWorldToView[16]) {
 if (!g_initialized || !curWorldToView || !curViewToClip ||
 !prevWorldToView || !outPredictedWorldToView) {
 return -1;
 }
 sl::predict::PredictCameraData cam{};
 std::memcpy(cam.worldToView.m, curWorldToView, sizeof(float) * 16);
 std::memcpy(cam.viewToClip.m, curViewToClip, sizeof(float) * 16);
 std::memcpy(cam.prevWorldToView.m, prevWorldToView, sizeof(float) * 16);
 std::memcpy(cam.prevViewToClip.m, curViewToClip, sizeof(float) * 16);
 sl::predict::CameraRing_Insert(&g_ctx.cameraRing, frameId, &cam);
 sl::predict::PredictPredictedCameraData pred{};
 sl::predict::Float4x4 prevMat{};
 std::memcpy(prevMat.m, prevWorldToView, sizeof(float) * 16);
 const int32_t rc = sl::predict::Predict_ExtrapolateCameraData(&cam, &prevMat, frameId, &pred);
 sl::predict::PredictedCameraRing_Insert(&g_ctx.predictedCameraRing, frameId, &pred);
 std::memcpy(outPredictedWorldToView, pred.predictedViewToWorld.m, sizeof(float) * 16);
 return rc;
}
WP_PREDICT_API void WarpPulse_Predict_ShutdownContext(void) {
 if (g_initialized) {
 sl::predict::gCore = nullptr;
 g_initialized = false;
 }
}
}
