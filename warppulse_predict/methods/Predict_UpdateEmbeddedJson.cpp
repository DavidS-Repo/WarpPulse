#include <cstdint>
#include "warppulse_predict_plugin.h"
#include "warppulse_predict_stubs.h"
namespace sl::predict {
namespace {
struct GpuInfoHeader {
 uint32_t gpuCount;
 uint32_t pad04;
 uint32_t driverMajor;
 uint32_t pad0C;
 uint32_t driverMinor;
};
using PFunUpdateCommonJson = void (*)(JsonValue* extConfig, const void* info);
}
void UpdateEmbeddedJson(JsonValue* extConfig) {
 uint8_t lowLatencyAvailable = 0u;
 uint8_t flashIndicatorDriverControlled = 0u;
 if (gPluginContext != nullptr && gPluginContext->parameters != nullptr) {
 void* gpuInfoPtr = nullptr;
 void* updateCommonPtr = nullptr;
 if (!gPluginContext->parameters->getPointerParam("wp.param.common.gpuInfo", &gpuInfoPtr)) {
 gpuInfoPtr = nullptr;
 }
 if (!gPluginContext->parameters->getPointerParam(
 "wp.param.common.updateCommonEmbeddedJSONConfig", &updateCommonPtr)) {
 updateCommonPtr = nullptr;
 }
 if (gpuInfoPtr != nullptr) {
 if (updateCommonPtr != nullptr) {
 const char* gitHash = "17026aaf3";
 auto updateCommon = reinterpret_cast<PFunUpdateCommonJson>(updateCommonPtr);
 updateCommon(extConfig, gitHash);
 }
 const auto* info = reinterpret_cast<const GpuInfoHeader*>(gpuInfoPtr);
 if (info->driverMajor > 0x1C7u && info->gpuCount != 0u) {
 const auto* words = reinterpret_cast<const uint32_t*>(gpuInfoPtr);
 for (uint32_t i = 0u; i < info->gpuCount; ++i) {
 const uint32_t arch = words[static_cast<size_t>(i) * 10u + 10u];
 lowLatencyAvailable |= static_cast<uint8_t>(arch > 0x10Fu);
 flashIndicatorDriverControlled |=
 static_cast<uint8_t>(info->driverMajor * 100u + info->driverMinor > 0xC7B2u);
 }
 }
 }
 }
 (void)lowLatencyAvailable;
 (void)flashIndicatorDriverControlled;
}
}
