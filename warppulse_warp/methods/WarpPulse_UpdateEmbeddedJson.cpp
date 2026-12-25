#include <cstdint>
#include <cstring>
#include "warppulse_warp_stubs.h"
namespace sl::warppulse {
namespace {
constexpr const char kSourceFile[] =
 "C:\\JF141tB-J\\0\\warplink\\sdk\\source\\plugins\\wp.warppulse\\warppulseEntry.cpp";
constexpr const char kFuncName[] = "updateEmbeddedJSON";
using PFunWpGetFeatureRequirements = bool (*)(uint32_t featureId,
 FeatureRequirementsDesc* req);
using PFunUpdateCommonEmbeddedJson = void (*)(JsonValue* extConfig,
 const FeatureRequirementsDesc* req);
constexpr const char* kVkInstanceExtensions[3] = {
 "VK_KHR_get_physical_device_properties2",
 "VK_KHR_external_memory_capabilities",
 "VK_KHR_external_semaphore_capabilities",
};
constexpr const char* kVkDeviceExtensions[10] = {
 "VK_NVX_binary_import",
 "VK_EXT_buffer_device_address",
 "VK_NVX_image_view_handle",
 "VK_KHR_push_descriptor",
 "VK_KHR_timeline_semaphore",
 "VK_KHR_maintenance4",
 "VK_KHR_external_memory",
 "VK_KHR_external_semaphore",
 "VK_KHR_external_memory_win32",
 "VK_KHR_external_semaphore_win32",
};
}
void UpdateEmbeddedJson(JsonValue* extConfig) {
 WarpPulseContext* core = gCore;
 IParameters* params = (gPluginContext != nullptr) ? gPluginContext->parameters : nullptr;
 if (params != nullptr) {
 void* wpReqPtr = nullptr;
 PFunWpGetFeatureRequirements wpGetReq = nullptr;
 if (params->getPointerParam("wp.param.common.WPGetFeatureRequirements", &wpReqPtr)) {
 wpGetReq = reinterpret_cast<PFunWpGetFeatureRequirements>(wpReqPtr);
 }
 void* updateCommonPtr = nullptr;
 if (params->getPointerParam("wp.param.common.updateCommonEmbeddedJSONConfig",
 &updateCommonPtr) &&
 updateCommonPtr != nullptr) {
 FeatureRequirementsDesc req{};
 req.minOsMajor = 10u;
 req.minOsBuild = 0x4A61u;
 req.flags2AC = 0x200u;
 req.buildTag = "17026aaf3";
 req.minArch = 0x160u;
 req.flag294 = 1u;
 req.flags248 = 0x400000u;
 req.requiredTags[0] = {0x35u, 2u};
 req.requiredTags[1] = {0x04u, 2u};
 req.requiredTags[2] = {0x00u, 2u};
 req.requiredTags[3] = {0x02u, 2u};
 req.requiredTags[4] = {0x01u, 2u};
 req.requiredTags[5] = {0x36u, 2u};
 req.requiredTags[6] = {0x17u, 2u};
 if (wpGetReq != nullptr && !wpGetReq(0x0Fu, &req)) {
 SlLogEmit(ConsoleForeground::eYellow, kSourceFile, 0x12Cu, kFuncName,
 LogType::eWarn, 0u,
 "Failed to query WP feature requirements for WarpPulse");
 }
 auto updateCommon = reinterpret_cast<PFunUpdateCommonEmbeddedJson>(updateCommonPtr);
 updateCommon(extConfig, &req);
 }
 }
 uint32_t supportedAdapters = 0u;
 if (JsonHasKey(extConfig, "supportedAdapters")) {
 const uint8_t* node = JsonAtKey(extConfig, "supportedAdapters");
 if (node != nullptr) {
 JsonGetUInt32(node, &supportedAdapters);
 }
 }
 core->supportedAdaptersMask = supportedAdapters;
 JsonSetStringPath(extConfig, "external.version.sl", "2.12.0");
 if (params != nullptr) {
 PFunQueryFileVersion queryVer = QueryFileVersionFn(params);
 if (queryVer != nullptr) {
 MsvcSsoString fileVer{};
 fileVer.capacity = 0x0Fu;
 queryVer("warppulse_core.dll", "FileVersion", &fileVer);
 char normalized[64]{};
 const char* src = fileVer.c_str();
 size_t len = (fileVer.size < sizeof(normalized) - 1)
 ? static_cast<size_t>(fileVer.size)
 : (sizeof(normalized) - 1);
 for (size_t i = 0; i < len; ++i) {
 normalized[i] = (src[i] == ',') ? '.' : src[i];
 }
 normalized[len] = '\0';
 JsonSetStringPath(extConfig, "external.version.wp", normalized);
 SsoStringFree(&fileVer);
 }
 }
 JsonSetBoolPath(extConfig, "external.vsync.required", false);
 JsonSetBoolPath(extConfig, "external.vsync.supported", false);
 if (core->supportedAdaptersMask != 0u) {
 JsonSetStringListPath(extConfig, "external.vk.instance.extensions",
 kVkInstanceExtensions, 3u);
 JsonSetStringListPath(extConfig, "external.vk.device.extensions",
 kVkDeviceExtensions, 10u);
 JsonSetUIntPath(extConfig, "external.vk.device.queues.graphics.count", 1u);
 JsonSetUIntPath(extConfig, "external.vk.device.queues.compute.count", 1u);
 }
}
}
