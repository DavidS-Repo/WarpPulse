#include "warppulse_exports.h"
#include <memory>
#include <string>
#include "warppulse_backend_d3d11.h"
#include "warppulse_backend_d3d12.h"
#include "warppulse_backend_vulkan.h"
#include "warppulse_runtime_adapter.h"
#ifdef WARPPULSE_DLL_EXPORTS
namespace warppulse::wp {
uint32_t gInstanceCounter = 0x5000u;
}
#endif
namespace {
warppulse::wrapper::CpuRefWarpPulseBackend& DefaultCpuBackend() {
 static warppulse::wrapper::CpuRefWarpPulseBackend s_cpu;
 return s_cpu;
}
std::unique_ptr<warppulse::wrapper::WarpPulseRuntimeAdapter>& AdapterSlot() {
 static std::unique_ptr<warppulse::wrapper::WarpPulseRuntimeAdapter> s_adapter;
 return s_adapter;
}
std::unique_ptr<warppulse::wrapper::IWarpPulseGpuBackend>& OwnedGpuBackendSlot() {
 static std::unique_ptr<warppulse::wrapper::IWarpPulseGpuBackend> s_ownedGpu;
 return s_ownedGpu;
}
std::string& LastErrorSlot() {
 static std::string s_lastError;
 return s_lastError;
}
warppulse::wrapper::IWarpPulseGpuBackend* g_overrideBackend = nullptr;
uint32_t g_ownedApiType = 0xFFFFFFFFu;
warppulse::wrapper::WarpPulseRuntimeAdapter& EnsureAdapter() {
 auto& slot = AdapterSlot();
 if (!slot) {
 auto* backend = (g_overrideBackend != nullptr)
 ? g_overrideBackend
 : static_cast<warppulse::wrapper::IWarpPulseGpuBackend*>(&DefaultCpuBackend());
 slot = std::make_unique<warppulse::wrapper::WarpPulseRuntimeAdapter>(*backend);
 }
 return *slot;
}
}
extern "C" {
void WarpPulse_SetBackend(void* backendPtr) {
 AdapterSlot().reset();
 g_overrideBackend = static_cast<warppulse::wrapper::IWarpPulseGpuBackend*>(backendPtr);
 g_ownedApiType = 0xFFFFFFFFu;
}
uint32_t WarpPulse_Init(uint32_t deviceType) {
 return EnsureAdapter().Init(deviceType);
}
uint32_t WarpPulse_InitWithGpu(uint32_t deviceType, const char* shaderDir) {
 AdapterSlot().reset();
 OwnedGpuBackendSlot().reset();
 LastErrorSlot().clear();
 g_overrideBackend = nullptr;
 g_ownedApiType = 0xFFFFFFFFu;
 if (shaderDir != nullptr && shaderDir[0] != '\0') {
 if (deviceType == 2u) {
 auto vk = std::make_unique<warppulse::wrapper::VulkanWarpPulseBackend>(shaderDir);
 if (vk->isAvailable()) {
 g_overrideBackend = vk.get();
 OwnedGpuBackendSlot() = std::move(vk);
 g_ownedApiType = 2u;
 } else {
 LastErrorSlot() = vk->lastError();
 }
 } else if (deviceType == 1u) {
 auto d3d11 = std::make_unique<warppulse::wrapper::D3D11On12WarpPulseBackend>(shaderDir);
 if (d3d11->isAvailable()) {
 g_overrideBackend = d3d11.get();
 OwnedGpuBackendSlot() = std::move(d3d11);
 g_ownedApiType = 1u;
 } else {
 LastErrorSlot() = d3d11->lastError();
 }
 } else {
 auto d3d = std::make_unique<warppulse::wrapper::D3D12WarpPulseBackend>(shaderDir);
 if (d3d->isAvailable()) {
 g_overrideBackend = d3d.get();
 OwnedGpuBackendSlot() = std::move(d3d);
 g_ownedApiType = 0u;
 } else {
 LastErrorSlot() = d3d->lastError();
 }
 }
 }
 return EnsureAdapter().Init(deviceType);
}
uint32_t WarpPulse_InitExternalD3D12(
 void* d3d12Device, void* d3d12Queue, const char* shaderDir) {
 AdapterSlot().reset();
 OwnedGpuBackendSlot().reset();
 LastErrorSlot().clear();
 g_overrideBackend = nullptr;
 g_ownedApiType = 0xFFFFFFFFu;
 if (d3d12Device == nullptr || d3d12Queue == nullptr ||
 shaderDir == nullptr || shaderDir[0] == '\0') {
 LastErrorSlot() = "InitExternalD3D12: null device, queue, or shaderDir";
 return static_cast<uint32_t>(warppulse::wp::WPResult::kResultFail05);
 }
 auto d3d = std::make_unique<warppulse::wrapper::D3D12WarpPulseBackend>(
 static_cast<ID3D12Device*>(d3d12Device),
 static_cast<ID3D12CommandQueue*>(d3d12Queue),
 shaderDir);
 if (!d3d->isAvailable()) {
 LastErrorSlot() = d3d->lastError();
 return static_cast<uint32_t>(warppulse::wp::WPResult::kResultFail05);
 }
 g_overrideBackend = d3d.get();
 OwnedGpuBackendSlot() = std::move(d3d);
 g_ownedApiType = 0u;
 return EnsureAdapter().Init(0u);
}
uint32_t WarpPulse_InitExternalD3D11(
 void* d3d12Device, void* d3d12Queue,
 void* d3d11Device, void* d3d11Context,
 const char* shaderDir) {
 AdapterSlot().reset();
 OwnedGpuBackendSlot().reset();
 LastErrorSlot().clear();
 g_overrideBackend = nullptr;
 g_ownedApiType = 0xFFFFFFFFu;
 if (d3d12Device == nullptr || d3d12Queue == nullptr ||
 d3d11Device == nullptr || d3d11Context == nullptr ||
 shaderDir == nullptr || shaderDir[0] == '\0') {
 LastErrorSlot() = "InitExternalD3D11: null D3D12/D3D11 handle or shaderDir";
 return static_cast<uint32_t>(warppulse::wp::WPResult::kResultFail05);
 }
 auto d3d11 = std::make_unique<warppulse::wrapper::D3D11On12WarpPulseBackend>(
 static_cast<ID3D12Device*>(d3d12Device),
 static_cast<ID3D12CommandQueue*>(d3d12Queue),
 static_cast<ID3D11Device*>(d3d11Device),
 static_cast<ID3D11DeviceContext*>(d3d11Context),
 shaderDir);
 if (!d3d11->isAvailable()) {
 LastErrorSlot() = d3d11->lastError();
 return static_cast<uint32_t>(warppulse::wp::WPResult::kResultFail05);
 }
 g_overrideBackend = d3d11.get();
 OwnedGpuBackendSlot() = std::move(d3d11);
 g_ownedApiType = 1u;
 return EnsureAdapter().Init(1u);
}
uint32_t WarpPulse_InitExternalVulkan(
 void* vkPhysDev, void* vkDevice, void* vkQueue, uint32_t queueFamily, const char* shaderDir) {
 AdapterSlot().reset();
 OwnedGpuBackendSlot().reset();
 LastErrorSlot().clear();
 g_overrideBackend = nullptr;
 g_ownedApiType = 0xFFFFFFFFu;
 if (vkPhysDev == nullptr || vkDevice == nullptr || vkQueue == nullptr ||
 shaderDir == nullptr || shaderDir[0] == '\0') {
 LastErrorSlot() = "InitExternalVulkan: null Vulkan handle or shaderDir";
 return static_cast<uint32_t>(warppulse::wp::WPResult::kResultFail05);
 }
 auto vk = std::make_unique<warppulse::wrapper::VulkanWarpPulseBackend>(
 static_cast<VkPhysicalDevice>(vkPhysDev),
 static_cast<VkDevice>(vkDevice),
 static_cast<VkQueue>(vkQueue),
 queueFamily,
 shaderDir);
 if (!vk->isAvailable()) {
 LastErrorSlot() = vk->lastError();
 return static_cast<uint32_t>(warppulse::wp::WPResult::kResultFail05);
 }
 g_overrideBackend = vk.get();
 OwnedGpuBackendSlot() = std::move(vk);
 g_ownedApiType = 2u;
 return EnsureAdapter().Init(2u);
}
const char* WarpPulse_GetLastError(void) {
 return LastErrorSlot().c_str();
}
uint32_t WarpPulse_CreateFeature(uint32_t featureId,
 void* wpParams,
 void** outHandle) {
 if (outHandle == nullptr) {
 return static_cast<uint32_t>(warppulse::wp::WPResult::kResultFail05);
 }
 warppulse::wp::FeatureHandle handle = nullptr;
 const uint32_t rc = EnsureAdapter().CreateFeature(
 featureId, static_cast<warppulse::wp::WPParameter*>(wpParams), &handle);
 *outHandle = handle;
 return rc;
}
uint32_t WarpPulse_EvaluateFeature(void* cmdList,
 const void* handle,
 void* wpParams,
 const void* resourceBindings) {
 static const warppulse::wrapper::WarpPulseResourceBindings kEmptyRes{};
 const auto* res = (resourceBindings != nullptr)
 ? static_cast<const warppulse::wrapper::WarpPulseResourceBindings*>(resourceBindings)
 : &kEmptyRes;
 return EnsureAdapter().EvaluateFeature(
 cmdList,
 static_cast<const warppulse::wp::FeatureRegistryKey*>(handle),
 static_cast<warppulse::wp::WPParameter*>(wpParams),
 *res);
}
uint32_t WarpPulse_EvaluateFeatureNative(void* cmdList,
 const void* handle,
 void* wpParams,
 const void* nativeBindings) {
 if (cmdList == nullptr || nativeBindings == nullptr) {
 LastErrorSlot() = "EvaluateFeatureNative: null cmdList or nativeBindings";
 return static_cast<uint32_t>(warppulse::wp::WPResult::kResultFail05);
 }
 const auto* key = static_cast<const warppulse::wp::FeatureRegistryKey*>(handle);
 auto* params = static_cast<warppulse::wp::WPParameter*>(wpParams);
 if (g_ownedApiType == 0u && OwnedGpuBackendSlot()) {
 return EnsureAdapter().EvaluateFeature(
 static_cast<ID3D12GraphicsCommandList*>(cmdList),
 key,
 params,
 *static_cast<const warppulse::wrapper::D3D12NativeResourceBindings*>(nativeBindings));
 }
 if (g_ownedApiType == 1u && OwnedGpuBackendSlot()) {
 return EnsureAdapter().EvaluateFeature(
 static_cast<ID3D12GraphicsCommandList*>(cmdList),
 key,
 params,
 *static_cast<const warppulse::wrapper::D3D12NativeResourceBindings*>(nativeBindings));
 }
 if (g_ownedApiType == 2u && OwnedGpuBackendSlot()) {
 return EnsureAdapter().EvaluateFeature(
 static_cast<VkCommandBuffer>(cmdList),
 key,
 params,
 *static_cast<const warppulse::wrapper::VulkanNativeResourceBindings*>(nativeBindings));
 }
 LastErrorSlot() = "EvaluateFeatureNative: no active GPU backend";
 return static_cast<uint32_t>(warppulse::wp::WPResult::kResultFail02);
}
uint32_t WarpPulse_ReleaseFeature(const void* handle) {
 return EnsureAdapter().ReleaseFeature(
 static_cast<const warppulse::wp::FeatureRegistryKey*>(handle));
}
uint32_t WarpPulse_GetFeatureRequirements(uint32_t featureId,
 uint32_t* outMinArch,
 uint32_t* outMinOsBuild) {
 if (featureId != 15u) {
 return static_cast<uint32_t>(warppulse::wp::WPResult::kResultFail05);
 }
 if (outMinArch != nullptr) {
 *outMinArch = 0x160u;
 }
 if (outMinOsBuild != nullptr) {
 *outMinOsBuild = 0x4A61u;
 }
 return 1u;
}
uint32_t WarpPulse_GetNativeHandles(
 uint32_t* outApiType,
 void** outDevice,
 void** outQueue,
 void** outPhysicalDevice,
 uint32_t* outQueueFamily) {
 if (g_ownedApiType == 0u && OwnedGpuBackendSlot()) {
 auto* d3d = static_cast<warppulse::wrapper::D3D12WarpPulseBackend*>(OwnedGpuBackendSlot().get());
 if (outApiType) *outApiType = 0u;
 if (outDevice) *outDevice = d3d->device();
 if (outQueue) *outQueue = d3d->commandQueue();
 if (outPhysicalDevice) *outPhysicalDevice = nullptr;
 if (outQueueFamily) *outQueueFamily = 0u;
 return 1u;
 }
 if (g_ownedApiType == 1u && OwnedGpuBackendSlot()) {
 auto* d3d11 = static_cast<warppulse::wrapper::D3D11On12WarpPulseBackend*>(OwnedGpuBackendSlot().get());
 if (outApiType) *outApiType = 1u;
 if (outDevice) *outDevice = d3d11->d3d11Device();
 if (outQueue) *outQueue = d3d11->d3d11Context();
 if (outPhysicalDevice) *outPhysicalDevice = nullptr;
 if (outQueueFamily) *outQueueFamily = 0u;
 return 1u;
 }
 if (g_ownedApiType == 2u && OwnedGpuBackendSlot()) {
 auto* vk = static_cast<warppulse::wrapper::VulkanWarpPulseBackend*>(OwnedGpuBackendSlot().get());
 if (outApiType) *outApiType = 2u;
 if (outDevice) *outDevice = vk->device();
 if (outQueue) *outQueue = vk->computeQueue();
 if (outPhysicalDevice) *outPhysicalDevice = vk->physicalDevice();
 if (outQueueFamily) *outQueueFamily = vk->computeQueueFamily();
 return 1u;
 }
 return 0u;
}
uint32_t WarpPulse_EnsureScatterBuffer(uint32_t width, uint32_t height) {
 if (g_ownedApiType == 0u && OwnedGpuBackendSlot()) {
 auto* d3d = static_cast<warppulse::wrapper::D3D12WarpPulseBackend*>(OwnedGpuBackendSlot().get());
 return d3d->EnsureScatterBuffer(width, height) ? 1u : 0u;
 }
 if (g_ownedApiType == 1u && OwnedGpuBackendSlot()) {
 auto* d3d11 = static_cast<warppulse::wrapper::D3D11On12WarpPulseBackend*>(OwnedGpuBackendSlot().get());
 return (d3d11->d3d12Backend() && d3d11->d3d12Backend()->EnsureScatterBuffer(width, height)) ? 1u : 0u;
 }
 if (g_ownedApiType == 2u && OwnedGpuBackendSlot()) {
 auto* vk = static_cast<warppulse::wrapper::VulkanWarpPulseBackend*>(OwnedGpuBackendSlot().get());
 return vk->EnsureScatterBuffer(width, height) ? 1u : 0u;
 }
 return 0u;
}
uint32_t WarpPulse_RecordDispatchNative(
 void* cmdList, uint32_t pass, uint32_t gridX, uint32_t gridY,
 const void* gpuConstants, const void* nativeBindings) {
 if (!cmdList || !gpuConstants || !nativeBindings || pass > 3u) {
 return 0u;
 }
 const auto wp = static_cast<warppulse::wrapper::WarpPass>(pass);
 const warppulse::warp_ref::Grid2D grid{gridX, gridY};
 const auto& c = *static_cast<const warppulse::wrapper::WarpPulseGpuConstants*>(gpuConstants);
 if (g_ownedApiType == 0u && OwnedGpuBackendSlot()) {
 auto* d3d = static_cast<warppulse::wrapper::D3D12WarpPulseBackend*>(OwnedGpuBackendSlot().get());
 const auto& nb = *static_cast<const warppulse::wrapper::D3D12NativeResourceBindings*>(nativeBindings);
 return d3d->RecordDispatch(static_cast<ID3D12GraphicsCommandList*>(cmdList), wp, grid, c, nb) ? 1u : 0u;
 }
 if (g_ownedApiType == 1u && OwnedGpuBackendSlot()) {
 auto* d3d11 = static_cast<warppulse::wrapper::D3D11On12WarpPulseBackend*>(OwnedGpuBackendSlot().get());
 const auto& nb = *static_cast<const warppulse::wrapper::D3D12NativeResourceBindings*>(nativeBindings);
 return (d3d11->d3d12Backend() &&
 d3d11->d3d12Backend()->RecordDispatch(static_cast<ID3D12GraphicsCommandList*>(cmdList), wp, grid, c, nb))
 ? 1u
 : 0u;
 }
 if (g_ownedApiType == 2u && OwnedGpuBackendSlot()) {
 auto* vk = static_cast<warppulse::wrapper::VulkanWarpPulseBackend*>(OwnedGpuBackendSlot().get());
 const auto& nb = *static_cast<const warppulse::wrapper::VulkanNativeResourceBindings*>(nativeBindings);
 return vk->RecordDispatch(static_cast<VkCommandBuffer>(cmdList), wp, grid, c, nb) ? 1u : 0u;
 }
 return 0u;
}
void WarpPulse_RecordScatterBarrierNative(void* cmdList) {
 if (!cmdList) {
 return;
 }
 if (g_ownedApiType == 0u && OwnedGpuBackendSlot()) {
 auto* d3d = static_cast<warppulse::wrapper::D3D12WarpPulseBackend*>(OwnedGpuBackendSlot().get());
 d3d->RecordScatterBarrier(static_cast<ID3D12GraphicsCommandList*>(cmdList));
 } else if (g_ownedApiType == 1u && OwnedGpuBackendSlot()) {
 auto* d3d11 = static_cast<warppulse::wrapper::D3D11On12WarpPulseBackend*>(OwnedGpuBackendSlot().get());
 if (d3d11->d3d12Backend()) {
 d3d11->d3d12Backend()->RecordScatterBarrier(static_cast<ID3D12GraphicsCommandList*>(cmdList));
 }
 } else if (g_ownedApiType == 2u && OwnedGpuBackendSlot()) {
 auto* vk = static_cast<warppulse::wrapper::VulkanWarpPulseBackend*>(OwnedGpuBackendSlot().get());
 vk->RecordScatterBarrier(static_cast<VkCommandBuffer>(cmdList));
 }
}
uint32_t WarpPulse_WaitForGpu(void* cmdBufOrNull) {
 if (g_ownedApiType == 0u && OwnedGpuBackendSlot()) {
 auto* d3d = static_cast<warppulse::wrapper::D3D12WarpPulseBackend*>(OwnedGpuBackendSlot().get());
 return d3d->WaitForGpu() ? 1u : 0u;
 }
 if (g_ownedApiType == 1u && OwnedGpuBackendSlot()) {
 auto* d3d11 = static_cast<warppulse::wrapper::D3D11On12WarpPulseBackend*>(OwnedGpuBackendSlot().get());
 return (d3d11->d3d12Backend() && d3d11->d3d12Backend()->WaitForGpu()) ? 1u : 0u;
 }
 if (g_ownedApiType == 2u && OwnedGpuBackendSlot()) {
 auto* vk = static_cast<warppulse::wrapper::VulkanWarpPulseBackend*>(OwnedGpuBackendSlot().get());
 return vk->SubmitAndWait(static_cast<VkCommandBuffer>(cmdBufOrNull)) ? 1u : 0u;
 }
 return 0u;
}
void WarpPulse_Shutdown(void) {
 auto& slot = AdapterSlot();
 if (slot) {
 slot->Shutdown();
 slot.reset();
 }
 g_overrideBackend = nullptr;
 g_ownedApiType = 0xFFFFFFFFu;
 OwnedGpuBackendSlot().reset();
}
}
