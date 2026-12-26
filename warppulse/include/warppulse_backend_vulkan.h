#pragma once
#include <cstdint>
#include <memory>
#include <string>
#include <vulkan/vulkan.h>
#include "warppulse_backend.h"
#include "warppulse_arch.h"
namespace warppulse::wrapper {
struct VulkanNativeResourceBindings {
 VkImageView backbufferView = VK_NULL_HANDLE;
 VkImageView hudlessView = VK_NULL_HANDLE;
 VkImageView uiView = VK_NULL_HANDLE;
 VkImageView motionVecsView = VK_NULL_HANDLE;
 VkImageView depthView = VK_NULL_HANDLE;
 VkImageView noWarpMaskView = VK_NULL_HANDLE;
 VkBuffer matrixBuffer = VK_NULL_HANDLE;
 VkDeviceSize matrixBufBytes = 0u;
 VkImageView outputView = VK_NULL_HANDLE;
 uint32_t scatterW = 0u;
 uint32_t scatterH = 0u;
};
#if __has_include("warppulse_warp_ref.h")
class VulkanWarpPulseBackend final : public IWarpPulseGpuBackend {
public:
 explicit VulkanWarpPulseBackend(const std::string& shaderDir);
 VulkanWarpPulseBackend(VkPhysicalDevice externalPhysDev,
 VkDevice externalDevice,
 VkQueue externalQueue,
 uint32_t externalQueueFamily,
 const std::string& shaderDir);
 ~VulkanWarpPulseBackend() override;
 VulkanWarpPulseBackend(const VulkanWarpPulseBackend&) = delete;
 VulkanWarpPulseBackend& operator=(const VulkanWarpPulseBackend&) = delete;
 bool isAvailable() const noexcept;
 bool isRdna4() const noexcept;
 WarpPulseGpuArch arch() const noexcept;
 const char* archName() const noexcept;
 const WarpPulseArchFeatures& archFeatures() const noexcept;
 bool deviceLost() const noexcept;
 const std::string& adapterName() const noexcept;
 const std::string& lastError() const noexcept;
 VkPhysicalDevice physicalDevice() const noexcept;
 VkDevice device() const noexcept;
 VkQueue computeQueue() const noexcept;
 uint32_t computeQueueFamily() const noexcept;
 VkBuffer scatterBuffer() const noexcept;
 float timestampPeriodNs() const noexcept;
 bool EnsureScatterBuffer(uint32_t width, uint32_t height);
 bool RecordDispatch(VkCommandBuffer cmdBuf,
 WarpPass pass,
 warp_ref::Grid2D grid,
 const WarpPulseGpuConstants& constants,
 const VulkanNativeResourceBindings& resources,
 bool emitOutputBarrier = true);
 void RecordScatterBarrier(VkCommandBuffer cmdBuf);
 bool SubmitAndWait(VkCommandBuffer cmdBuf);
 void Dispatch(WarpPass pass,
 warp_ref::Grid2D grid,
 const WarpPulseGpuConstants& constants,
 const WarpPulseResourceBindings& resources) override;
 void ScatterBarrier() override;
private:
 struct Impl;
 std::unique_ptr<Impl> impl_;
};
#endif
}
