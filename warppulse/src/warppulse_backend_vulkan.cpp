#include "warppulse_backend_vulkan.h"
#include "warppulse_thread_pool.h"
#define NOMINMAX
#include <vulkan/vulkan.h>
#ifdef _WIN32
#include <windows.h>
#endif
#include <algorithm>
#include <chrono>
#include <immintrin.h>
#include <thread>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <vector>
namespace warppulse::wrapper {
namespace {
bool LoadBinaryFile(const std::string& path, std::vector<uint8_t>& outBytes) {
 std::ifstream ifs(path, std::ios::binary | std::ios::ate);
 if (!ifs) {
 return false;
 }
 const std::streamsize size = ifs.tellg();
 if (size <= 0) {
 return false;
 }
 outBytes.resize(static_cast<size_t>(size));
 ifs.seekg(0, std::ios::beg);
 return ifs.read(reinterpret_cast<char*>(outBytes.data()), size).good();
}
}
struct VulkanWarpPulseBackend::Impl {
 bool available = false;
 bool rdna4 = false;
 WarpPulseGpuArch gpuArch = WarpPulseGpuArch::Unknown;
 WarpPulseArchFeatures archFeatures;
 bool deviceLostFlag = false;
 bool ownsDevice = true;
 std::string adapterName;
 std::string lastError;
 VkInstance instance = VK_NULL_HANDLE;
 VkPhysicalDevice physDev = VK_NULL_HANDLE;
 VkDevice device = VK_NULL_HANDLE;
 uint32_t computeQueueFamily = 0;
 VkQueue queue = VK_NULL_HANDLE;
 VkCommandPool cmdPool = VK_NULL_HANDLE;
 VkCommandBuffer cmdBuf = VK_NULL_HANDLE;
 VkFence fence = VK_NULL_HANDLE;
 static constexpr uint32_t kRingSlots = 64u;
 VkDescriptorSetLayout descLayout = VK_NULL_HANDLE;
 VkPipelineLayout pipeLayout = VK_NULL_HANDLE;
 VkDescriptorPool descPool = VK_NULL_HANDLE;
 VkDescriptorSet descSets[kRingSlots]{};
 uint32_t ringCursor = 0u;
 VkPipeline pipelines[4]{};
 VkBuffer cbBuffer = VK_NULL_HANDLE;
 VkDeviceMemory cbMem = VK_NULL_HANDLE;
 uint8_t* cbMapped = nullptr;
 VkDeviceSize cbStride = 512u;
 float timestampPeriodNs = 1.0f;
 VkBuffer scatterBuf = VK_NULL_HANDLE;
 VkDeviceMemory scatterMem = VK_NULL_HANDLE;
 VkDeviceSize scatterBytes = 0;
 uint32_t scatterW = 0;
 uint32_t scatterH = 0;
 uint32_t scatterGen = 0;
 bool scatterNeedsClear = true;
 VkCommandBuffer lastP0Cmd = VK_NULL_HANDLE;
 uint32_t lastP0Slot = 0u;
 VulkanNativeResourceBindings lastP0Res{};
 WarpPulseGpuConstants lastP0Const{};
 uint32_t lastP0DispX = 0u;
 uint32_t lastP0DispY = 0u;
 bool pass0Pending = false;
 const void* pendingMaskPtr = nullptr;
 struct DummyImg {
 VkImage img = VK_NULL_HANDLE;
 VkDeviceMemory mem = VK_NULL_HANDLE;
 VkImageView view = VK_NULL_HANDLE;
 };
 DummyImg dummyRgba32f{};
 DummyImg dummyRg32f{};
 DummyImg dummyR32f{};
 DummyImg dummyR8ui{};
 DummyImg dummyOutputRgba32f{};
 struct PooledSrv {
 VkImage img = VK_NULL_HANDLE;
 VkDeviceMemory mem = VK_NULL_HANDLE;
 VkImageView view = VK_NULL_HANDLE;
 VkBuffer stgBuf = VK_NULL_HANDLE;
 VkDeviceMemory stgMem = VK_NULL_HANDLE;
 void* stgMapped = nullptr;
 uint32_t w = 0;
 uint32_t h = 0;
 VkImageLayout layout = VK_IMAGE_LAYOUT_UNDEFINED;
 };
 PooledSrv dispSrvs[6]{};
 PooledSrv dispOut{};
 VkBuffer dispRbBuf = VK_NULL_HANDLE;
 VkDeviceMemory dispRbMem = VK_NULL_HANDLE;
 void* dispRbMapped = nullptr;
 VkDeviceSize dispRbBytes = 0;
 VkBuffer dispMatBuf = VK_NULL_HANDLE;
 VkDeviceMemory dispMatMem = VK_NULL_HANDLE;
 void* dispMatMapped = nullptr;
 void DestroyPooledSrv(PooledSrv& ps) {
 if (ps.stgMapped != nullptr) { vkUnmapMemory(device, ps.stgMem); ps.stgMapped = nullptr; }
 if (ps.stgBuf != VK_NULL_HANDLE) { vkDestroyBuffer(device, ps.stgBuf, nullptr); ps.stgBuf = VK_NULL_HANDLE; }
 if (ps.stgMem != VK_NULL_HANDLE) { vkFreeMemory(device, ps.stgMem, nullptr); ps.stgMem = VK_NULL_HANDLE; }
 if (ps.view != VK_NULL_HANDLE) { vkDestroyImageView(device, ps.view, nullptr); ps.view = VK_NULL_HANDLE; }
 if (ps.img != VK_NULL_HANDLE) { vkDestroyImage(device, ps.img, nullptr); ps.img = VK_NULL_HANDLE; }
 if (ps.mem != VK_NULL_HANDLE) { vkFreeMemory(device, ps.mem, nullptr); ps.mem = VK_NULL_HANDLE; }
 ps.w = 0; ps.h = 0; ps.layout = VK_IMAGE_LAYOUT_UNDEFINED;
 }
 void DestroyDispatchPool() {
 for (int i = 0; i < 6; ++i) DestroyPooledSrv(dispSrvs[i]);
 DestroyPooledSrv(dispOut);
 if (dispRbMapped != nullptr) { vkUnmapMemory(device, dispRbMem); dispRbMapped = nullptr; }
 if (dispRbBuf != VK_NULL_HANDLE) { vkDestroyBuffer(device, dispRbBuf, nullptr); dispRbBuf = VK_NULL_HANDLE; }
 if (dispRbMem != VK_NULL_HANDLE) { vkFreeMemory(device, dispRbMem, nullptr); dispRbMem = VK_NULL_HANDLE; }
 dispRbBytes = 0;
 if (dispMatMapped != nullptr) { vkUnmapMemory(device, dispMatMem); dispMatMapped = nullptr; }
 if (dispMatBuf != VK_NULL_HANDLE) { vkDestroyBuffer(device, dispMatBuf, nullptr); dispMatBuf = VK_NULL_HANDLE; }
 if (dispMatMem != VK_NULL_HANDLE) { vkFreeMemory(device, dispMatMem, nullptr); dispMatMem = VK_NULL_HANDLE; }
 }
 bool SpinWaitFence() {
 const auto deadline = std::chrono::steady_clock::now() + std::chrono::microseconds(400);
 int spin = 0;
 while (vkGetFenceStatus(device, fence) == VK_NOT_READY) {
  if ((++spin & 15) == 0 && std::chrono::steady_clock::now() >= deadline) break;
  _mm_pause();
 }
 return vkWaitForFences(device, 1, &fence, VK_TRUE, 5000000000ULL) == VK_SUCCESS;
 }

 VkBuffer dummyMatrixBuf = VK_NULL_HANDLE;
 VkDeviceMemory dummyMatrixMem = VK_NULL_HANDLE;
 void DestroyDummy(DummyImg& d) {
 if (d.view != VK_NULL_HANDLE) { vkDestroyImageView(device, d.view, nullptr); d.view = VK_NULL_HANDLE; }
 if (d.img != VK_NULL_HANDLE) { vkDestroyImage(device, d.img, nullptr); d.img = VK_NULL_HANDLE; }
 if (d.mem != VK_NULL_HANDLE) { vkFreeMemory(device, d.mem, nullptr); d.mem = VK_NULL_HANDLE; }
 }
 void FlushPendingPass0() {
  if (!pass0Pending) return;
  pass0Pending = false;
  pendingMaskPtr = nullptr;
  vkEndCommandBuffer(cmdBuf);
  VkSubmitInfo si{};
  si.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
  si.commandBufferCount = 1;
  si.pCommandBuffers = &cmdBuf;
  const VkResult subRes = vkQueueSubmit(queue, 1, &si, fence);
  if (subRes != VK_SUCCESS) {
   deviceLostFlag = true;
   available = false;
  } else if (!SpinWaitFence()) {
   deviceLostFlag = true;
   available = false;
  }
 }
 ~Impl() {
 if (device != VK_NULL_HANDLE) {
 FlushPendingPass0();
 if (ownsDevice) {
 vkDeviceWaitIdle(device);
 } else if (queue != VK_NULL_HANDLE) {
 vkQueueWaitIdle(queue);
 }
 DestroyDispatchPool();
 DestroyScatter();
 DestroyDummy(dummyRgba32f);
 DestroyDummy(dummyRg32f);
 DestroyDummy(dummyR32f);
 DestroyDummy(dummyR8ui);
 DestroyDummy(dummyOutputRgba32f);
 if (dummyMatrixBuf != VK_NULL_HANDLE) { vkDestroyBuffer(device, dummyMatrixBuf, nullptr); }
 if (dummyMatrixMem != VK_NULL_HANDLE) { vkFreeMemory(device, dummyMatrixMem, nullptr); }
 if (cbMapped != nullptr) {
 vkUnmapMemory(device, cbMem);
 cbMapped = nullptr;
 }
 if (cbBuffer != VK_NULL_HANDLE) {
 vkDestroyBuffer(device, cbBuffer, nullptr);
 }
 if (cbMem != VK_NULL_HANDLE) {
 vkFreeMemory(device, cbMem, nullptr);
 }
 for (int i = 0; i < 4; ++i) {
 if (pipelines[i] != VK_NULL_HANDLE) {
 vkDestroyPipeline(device, pipelines[i], nullptr);
 }
 }
 if (descPool != VK_NULL_HANDLE) {
 vkDestroyDescriptorPool(device, descPool, nullptr);
 }
 if (pipeLayout != VK_NULL_HANDLE) {
 vkDestroyPipelineLayout(device, pipeLayout, nullptr);
 }
 if (descLayout != VK_NULL_HANDLE) {
 vkDestroyDescriptorSetLayout(device, descLayout, nullptr);
 }
 if (fence != VK_NULL_HANDLE) {
 vkDestroyFence(device, fence, nullptr);
 }
 if (cmdPool != VK_NULL_HANDLE) {
 vkDestroyCommandPool(device, cmdPool, nullptr);
 }
 if (ownsDevice) {
 vkDestroyDevice(device, nullptr);
 }
 }
 if (ownsDevice && instance != VK_NULL_HANDLE) {
 vkDestroyInstance(instance, nullptr);
 }
 }
 bool EnsureScatter(uint32_t targetScatterW, uint32_t targetScatterH) {
 if (targetScatterW < 1u) targetScatterW = 1u;
 if (targetScatterH < 1u) targetScatterH = 1u;
 const uint32_t tilesX = (targetScatterW + 7u) >> 3;
 const uint32_t tilesY = (targetScatterH + 7u) >> 3;
 const VkDeviceSize neededBytes =
 static_cast<VkDeviceSize>(tilesX) * static_cast<VkDeviceSize>(tilesY) * 64u * sizeof(uint64_t);
 if (scatterBuf == VK_NULL_HANDLE ||
 scatterW != targetScatterW || scatterH != targetScatterH) {
 lastP0Cmd = VK_NULL_HANDLE;
 DestroyScatter();
 if (!CreateBuffer(neededBytes,
 VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT,
 VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT,
 scatterBuf, scatterMem)) {
 lastError = "Failed to allocate linear uint64 scatter VkBuffer";
 available = false;
 return false;
 }
 scatterBytes = neededBytes;
 scatterW = targetScatterW;
 scatterH = targetScatterH;
 scatterNeedsClear = true;
 }
 return true;
 }
 void DestroyScatter() {
 if (scatterBuf != VK_NULL_HANDLE) {
 vkDestroyBuffer(device, scatterBuf, nullptr);
 scatterBuf = VK_NULL_HANDLE;
 }
 if (scatterMem != VK_NULL_HANDLE) {
 vkFreeMemory(device, scatterMem, nullptr);
 scatterMem = VK_NULL_HANDLE;
 }
 scatterBytes = 0;
 scatterW = 0;
 scatterH = 0;
 }
 uint32_t FindMemoryType(uint32_t typeFilter, VkMemoryPropertyFlags props) const {
 VkPhysicalDeviceMemoryProperties memProps{};
 vkGetPhysicalDeviceMemoryProperties(physDev, &memProps);
 for (uint32_t i = 0; i < memProps.memoryTypeCount; ++i) {
 if ((typeFilter & (1u << i)) != 0u &&
 (memProps.memoryTypes[i].propertyFlags & props) == props) {
 return i;
 }
 }
 return UINT32_MAX;
 }
 bool CreateBuffer(VkDeviceSize size, VkBufferUsageFlags usage, VkMemoryPropertyFlags memProps,
 VkBuffer& outBuf, VkDeviceMemory& outMem) {
 VkBufferCreateInfo bi{};
 bi.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
 bi.size = size;
 bi.usage = usage;
 bi.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
 if (vkCreateBuffer(device, &bi, nullptr, &outBuf) != VK_SUCCESS) {
 return false;
 }
 VkMemoryRequirements mr{};
 vkGetBufferMemoryRequirements(device, outBuf, &mr);
 const uint32_t typeIdx = FindMemoryType(mr.memoryTypeBits, memProps);
 if (typeIdx == UINT32_MAX) {
 vkDestroyBuffer(device, outBuf, nullptr);
 outBuf = VK_NULL_HANDLE;
 return false;
 }
 VkMemoryAllocateInfo ai{};
 ai.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
 ai.allocationSize = mr.size;
 ai.memoryTypeIndex = typeIdx;
 if (vkAllocateMemory(device, &ai, nullptr, &outMem) != VK_SUCCESS) {
 vkDestroyBuffer(device, outBuf, nullptr);
 outBuf = VK_NULL_HANDLE;
 return false;
 }
 vkBindBufferMemory(device, outBuf, outMem, 0);
 return true;
 }
 bool CreateImage2D(uint32_t w, uint32_t h, VkFormat fmt, VkImageUsageFlags usage,
 VkImage& outImg, VkDeviceMemory& outMem, VkImageView& outView) {
 VkImageCreateInfo ii{};
 ii.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
 ii.imageType = VK_IMAGE_TYPE_2D;
 ii.format = fmt;
 ii.extent = {std::max(1u, w), std::max(1u, h), 1u};
 ii.mipLevels = 1;
 ii.arrayLayers = 1;
 ii.samples = VK_SAMPLE_COUNT_1_BIT;
 ii.tiling = VK_IMAGE_TILING_OPTIMAL;
 ii.usage = usage;
 ii.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
 ii.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
 if (vkCreateImage(device, &ii, nullptr, &outImg) != VK_SUCCESS) {
 return false;
 }
 VkMemoryRequirements mr{};
 vkGetImageMemoryRequirements(device, outImg, &mr);
 const uint32_t typeIdx = FindMemoryType(mr.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
 if (typeIdx == UINT32_MAX) {
 vkDestroyImage(device, outImg, nullptr);
 outImg = VK_NULL_HANDLE;
 return false;
 }
 VkMemoryAllocateInfo ai{};
 ai.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
 ai.allocationSize = mr.size;
 ai.memoryTypeIndex = typeIdx;
 if (vkAllocateMemory(device, &ai, nullptr, &outMem) != VK_SUCCESS) {
 vkDestroyImage(device, outImg, nullptr);
 outImg = VK_NULL_HANDLE;
 return false;
 }
 vkBindImageMemory(device, outImg, outMem, 0);
 VkImageViewCreateInfo vi{};
 vi.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
 vi.image = outImg;
 vi.viewType = VK_IMAGE_VIEW_TYPE_2D;
 vi.format = fmt;
 vi.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
 vi.subresourceRange.levelCount = 1;
 vi.subresourceRange.layerCount = 1;
 if (vkCreateImageView(device, &vi, nullptr, &outView) != VK_SUCCESS) {
 vkDestroyImage(device, outImg, nullptr);
 vkFreeMemory(device, outMem, nullptr);
 outImg = VK_NULL_HANDLE;
 outMem = VK_NULL_HANDLE;
 return false;
 }
 return true;
 }
 void TransitionImage(VkImage img, VkImageLayout oldLayout, VkImageLayout newLayout,
 VkAccessFlags srcAccess, VkAccessFlags dstAccess,
 VkPipelineStageFlags srcStage, VkPipelineStageFlags dstStage) {
 VkImageMemoryBarrier b{};
 b.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
 b.oldLayout = oldLayout;
 b.newLayout = newLayout;
 b.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
 b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
 b.image = img;
 b.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
 b.subresourceRange.levelCount = 1;
 b.subresourceRange.layerCount = 1;
 b.srcAccessMask = srcAccess;
 b.dstAccessMask = dstAccess;
 vkCmdPipelineBarrier(cmdBuf, srcStage, dstStage, 0, 0, nullptr, 0, nullptr, 1, &b);
 }
 bool InitOwned(const std::string& shaderDir) {
 std::fprintf(stderr, "VK InitOwned start\n");
 ownsDevice = true;
 VkApplicationInfo appInfo{};
 appInfo.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
 appInfo.pApplicationName = "warppulse";
 appInfo.applicationVersion = VK_MAKE_API_VERSION(0, 1, 0, 0);
 appInfo.apiVersion = VK_API_VERSION_1_3;
 VkInstanceCreateInfo ici{};
 ici.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
 ici.pApplicationInfo = &appInfo;
 {
  const char* layerEnv = std::getenv("VK_INSTANCE_LAYERS");
  std::vector<std::string> layerNames;
  if (layerEnv) {
   std::string cur;
   for (const char* p = layerEnv; *p; ++p) {
    if (*p == ';') { if (!cur.empty()) layerNames.push_back(cur); cur.clear(); }
    else cur.push_back(*p);
   }
   if (!cur.empty()) layerNames.push_back(cur);
  }
  std::vector<const char*> layerPtrs;
  for (auto& n : layerNames) layerPtrs.push_back(n.c_str());
  if (!layerPtrs.empty()) {
   ici.enabledLayerCount = static_cast<uint32_t>(layerPtrs.size());
   ici.ppEnabledLayerNames = layerPtrs.data();
  }
 auto createInstance = reinterpret_cast<PFN_vkCreateInstance>(vkGetInstanceProcAddr(nullptr, "vkCreateInstance"));
 VkResult cr = createInstance(&ici, nullptr, &instance);
 std::fprintf(stderr, "VK vkCreateInstance r=%d\n", (int)cr);
 if (cr != VK_SUCCESS) {
 lastError = "vkCreateInstance failed";
 return false;
 }
 }
 std::fprintf(stderr, "VK instance created\n");
 PFN_vkEnumeratePhysicalDevices enumDevs = vkEnumeratePhysicalDevices;
 HMODULE layerMod = nullptr;
 {
  HMODULE layerDll = LoadLibraryA("warppulse_emulate_layer.dll"); layerMod = layerDll;
  if (layerDll) {
   auto layerGet = reinterpret_cast<PFN_vkGetInstanceProcAddr>(GetProcAddress(layerDll, "vkGetInstanceProcAddr"));
   if (layerGet) enumDevs = reinterpret_cast<PFN_vkEnumeratePhysicalDevices>(layerGet(instance, "vkEnumeratePhysicalDevices"));
  }
 }
 uint32_t devCount = 0;
 enumDevs(instance, &devCount, nullptr);
 std::fprintf(stderr, "VK devCount=%u\n", devCount);
 if (devCount == 0) {
 lastError = "No Vulkan physical devices found";
 return false;
 }
 std::vector<VkPhysicalDevice> devs(devCount);
 enumDevs(instance, &devCount, devs.data()); if (layerMod) FreeLibrary(layerMod); layerMod = nullptr;
 int bestScore = -1;
 for (VkPhysicalDevice pd : devs) {
 VkPhysicalDeviceVulkan12Features vk12Feat{};
 vk12Feat.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES;
 VkPhysicalDeviceFeatures2 feat2{};
 feat2.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2;
 feat2.pNext = &vk12Feat;
 std::fprintf(stderr, "VK features2 call\n");
 vkGetPhysicalDeviceFeatures2(pd, &feat2);
 std::fprintf(stderr, "VK features2 done int64=%d atomics=%d\n", (int)feat2.features.shaderInt64, (int)vk12Feat.shaderBufferInt64Atomics);
 if (!feat2.features.shaderInt64 || !vk12Feat.shaderBufferInt64Atomics) {
 continue;
 }
 uint32_t qCount = 0;
 vkGetPhysicalDeviceQueueFamilyProperties(pd, &qCount, nullptr);
 std::vector<VkQueueFamilyProperties> qProps(qCount);
 vkGetPhysicalDeviceQueueFamilyProperties(pd, &qCount, qProps.data());
 uint32_t foundQ = UINT32_MAX;
 for (uint32_t q = 0; q < qCount; ++q) {
 if ((qProps[q].queueFlags & VK_QUEUE_COMPUTE_BIT) != 0u) {
 foundQ = q;
 break;
 }
 }
 if (foundQ == UINT32_MAX) {
 continue;
 }
 VkPhysicalDeviceProperties props{};
 auto getProps = reinterpret_cast<PFN_vkGetPhysicalDeviceProperties>(
     vkGetInstanceProcAddr(instance, "vkGetPhysicalDeviceProperties"));
 {
  HMODULE layerDll = LoadLibraryA("warppulse_emulate_layer.dll"); layerMod = layerDll;
  if (layerDll) {
   auto layerGet = reinterpret_cast<PFN_vkGetInstanceProcAddr>(GetProcAddress(layerDll, "vkGetInstanceProcAddr"));
   if (layerGet) getProps = reinterpret_cast<PFN_vkGetPhysicalDeviceProperties>(layerGet(instance, "vkGetPhysicalDeviceProperties"));
  }
 }
 getProps(pd, &props); if (layerMod) FreeLibrary(layerMod); layerMod = nullptr;
 const int score = (props.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU) ? 2 : 1;
 if (score > bestScore) {
 bestScore = score;
 physDev = pd;
 computeQueueFamily = foundQ;
 adapterName = props.deviceName;
 rdna4 = (props.vendorID == 0x1002u && props.deviceID >= 0x7550u && props.deviceID <= 0x759Fu);
 gpuArch = classifyArch(static_cast<uint16_t>(props.vendorID), static_cast<uint16_t>(props.deviceID));
 archFeatures.shaderInt64 = true; archFeatures.shaderBufferInt64Atomics = true;
 VkPhysicalDeviceSubgroupProperties subProps{};
 subProps.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SUBGROUP_PROPERTIES;
 VkPhysicalDeviceProperties2 props2{};
 props2.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2;
 props2.pNext = &subProps;
 vkGetPhysicalDeviceProperties2(pd, &props2);
 archFeatures.subgroupSize = subProps.subgroupSize;
 if (const char* emu = std::getenv("WARPPULSE_EMULATE_GFX")) {
  if (std::strcmp(emu, "gfx9") == 0) { gpuArch = WarpPulseGpuArch::Rdna1_Gfx9; archFeatures.subgroupSize = 32; }
  else if (std::strcmp(emu, "gfx10") == 0) { gpuArch = WarpPulseGpuArch::Rdna2_Gfx10; archFeatures.subgroupSize = 32; }
  else if (std::strcmp(emu, "gfx11") == 0) { gpuArch = WarpPulseGpuArch::Rdna3_Gfx11; archFeatures.subgroupSize = 32; }
  else if (std::strcmp(emu, "gfx12") == 0) { gpuArch = WarpPulseGpuArch::Rdna4_Gfx12; archFeatures.subgroupSize = 64; }
  else if (std::strcmp(emu, "generic") == 0) { gpuArch = WarpPulseGpuArch::NonAmd; archFeatures.subgroupSize = 32; }
 }
 archFeatures.maxComputeWorkGroupSize = props.limits.maxComputeWorkGroupSize[0];
 archFeatures.maxComputeWorkGroupInvocations = props.limits.maxComputeWorkGroupInvocations;
 timestampPeriodNs = props.limits.timestampPeriod;
 const VkDeviceSize uboAlign = std::max<VkDeviceSize>(1u, props.limits.minUniformBufferOffsetAlignment);
 cbStride = ((512u + uboAlign - 1u) / uboAlign) * uboAlign;
 }
 }
 if (physDev == VK_NULL_HANDLE) {
 lastError = "No Vulkan 1.3 device with core shaderBufferInt64Atomics found";
 return false;
 }
 float qPrio = 1.0f;
 VkDeviceQueueCreateInfo qci{};
 qci.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;
 qci.queueFamilyIndex = computeQueueFamily;
 qci.queueCount = 1;
 qci.pQueuePriorities = &qPrio;
 VkPhysicalDeviceVulkan12Features enableVk12{};
 enableVk12.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES;
 enableVk12.shaderBufferInt64Atomics = VK_TRUE;
 VkPhysicalDeviceFeatures2 enableFeat2{};
 enableFeat2.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2;
 enableFeat2.pNext = &enableVk12;
 enableFeat2.features.shaderInt64 = VK_TRUE;
 enableFeat2.features.shaderStorageImageWriteWithoutFormat = VK_TRUE;
 VkDeviceCreateInfo dci{};
 dci.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO;
 dci.pNext = &enableFeat2;
 dci.queueCreateInfoCount = 1;
 dci.pQueueCreateInfos = &qci;
 if (vkCreateDevice(physDev, &dci, nullptr, &device) != VK_SUCCESS) {
 lastError = "vkCreateDevice failed";
 return false;
 }
 vkGetDeviceQueue(device, computeQueueFamily, 0, &queue);
 return InitPipelineAndResources(shaderDir);
 }
 bool InitExternal(VkPhysicalDevice extPd, VkDevice extDev, VkQueue extQ,
 uint32_t extQFamily, const std::string& shaderDir) {
 ownsDevice = false;
 if (extPd == VK_NULL_HANDLE || extDev == VK_NULL_HANDLE || extQ == VK_NULL_HANDLE) {
 lastError = "External Vulkan physical device, device, or queue is null";
 return false;
 }
 VkPhysicalDeviceVulkan12Features vk12Feat{};
 vk12Feat.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES;
 VkPhysicalDeviceFeatures2 feat2{};
 feat2.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2;
 feat2.pNext = &vk12Feat;
 vkGetPhysicalDeviceFeatures2(extPd, &feat2);
 if (!feat2.features.shaderInt64 || !vk12Feat.shaderBufferInt64Atomics) {
 lastError = "External Vulkan device missing shaderInt64 / shaderBufferInt64Atomics";
 return false;
 }
 VkPhysicalDeviceProperties props{};
 vkGetPhysicalDeviceProperties(extPd, &props);
 VkPhysicalDeviceSubgroupProperties subProps{};
 subProps.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SUBGROUP_PROPERTIES;
 VkPhysicalDeviceProperties2 props2{};
 props2.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2;
 props2.pNext = &subProps;
 vkGetPhysicalDeviceProperties2(extPd, &props2);
 archFeatures.subgroupSize = subProps.subgroupSize;
 instance = VK_NULL_HANDLE;
 physDev = extPd;
 device = extDev;
 queue = extQ;
 computeQueueFamily = extQFamily;
 adapterName = props.deviceName;
 rdna4 = (props.vendorID == 0x1002u && props.deviceID >= 0x7550u && props.deviceID <= 0x759Fu);
 gpuArch = classifyArch(static_cast<uint16_t>(props.vendorID), static_cast<uint16_t>(props.deviceID));
 archFeatures.shaderInt64 = feat2.features.shaderInt64; archFeatures.shaderBufferInt64Atomics = vk12Feat.shaderBufferInt64Atomics;
 archFeatures.maxComputeWorkGroupSize = props.limits.maxComputeWorkGroupSize[0];
 archFeatures.maxComputeWorkGroupInvocations = props.limits.maxComputeWorkGroupInvocations;
 timestampPeriodNs = props.limits.timestampPeriod;
 const VkDeviceSize uboAlign = std::max<VkDeviceSize>(1u, props.limits.minUniformBufferOffsetAlignment);
 cbStride = ((512u + uboAlign - 1u) / uboAlign) * uboAlign;
 return InitPipelineAndResources(shaderDir);
 }
 bool InitPipelineAndResources(const std::string& shaderDir) {
 VkCommandPoolCreateInfo cpci{};
 cpci.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
 cpci.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
 cpci.queueFamilyIndex = computeQueueFamily;
 if (vkCreateCommandPool(device, &cpci, nullptr, &cmdPool) != VK_SUCCESS) {
 lastError = "vkCreateCommandPool failed";
 return false;
 }
 VkCommandBufferAllocateInfo cbai{};
 cbai.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
 cbai.commandPool = cmdPool;
 cbai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
 cbai.commandBufferCount = 1;
 if (vkAllocateCommandBuffers(device, &cbai, &cmdBuf) != VK_SUCCESS) {
 lastError = "vkAllocateCommandBuffers failed";
 return false;
 }
 VkFenceCreateInfo fci{};
 fci.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
 if (vkCreateFence(device, &fci, nullptr, &fence) != VK_SUCCESS) {
 lastError = "vkCreateFence failed";
 return false;
 }
 VkDescriptorSetLayoutBinding bindings[10]{};
 bindings[0] = {0u, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1u, VK_SHADER_STAGE_COMPUTE_BIT, nullptr};
 for (uint32_t i = 0; i < 6u; ++i) {
 bindings[1u + i] = {1u + i, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 1u, VK_SHADER_STAGE_COMPUTE_BIT, nullptr};
 }
 bindings[7] = {7u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1u, VK_SHADER_STAGE_COMPUTE_BIT, nullptr};
 bindings[8] = {8u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1u, VK_SHADER_STAGE_COMPUTE_BIT, nullptr};
 bindings[9] = {9u, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1u, VK_SHADER_STAGE_COMPUTE_BIT, nullptr};
 VkDescriptorSetLayoutCreateInfo dslci{};
 dslci.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
 dslci.bindingCount = 10;
 dslci.pBindings = bindings;
 if (vkCreateDescriptorSetLayout(device, &dslci, nullptr, &descLayout) != VK_SUCCESS) {
 lastError = "vkCreateDescriptorSetLayout failed";
 return false;
 }
 VkPipelineLayoutCreateInfo plci{};
 plci.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
 plci.setLayoutCount = 1;
 plci.pSetLayouts = &descLayout;
 if (vkCreatePipelineLayout(device, &plci, nullptr, &pipeLayout) != VK_SUCCESS) {
 lastError = "vkCreatePipelineLayout failed";
 return false;
 }
 VkDescriptorPoolSize poolSizes[4]{};
 poolSizes[0] = {VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, kRingSlots};
 poolSizes[1] = {VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 6u * kRingSlots};
 poolSizes[2] = {VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 2u * kRingSlots};
 poolSizes[3] = {VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, kRingSlots};
 VkDescriptorPoolCreateInfo dpci{};
 dpci.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
 dpci.maxSets = kRingSlots;
 dpci.poolSizeCount = 4;
 dpci.pPoolSizes = poolSizes;
 if (vkCreateDescriptorPool(device, &dpci, nullptr, &descPool) != VK_SUCCESS) {
 lastError = "vkCreateDescriptorPool failed";
 return false;
 }
 VkDescriptorSetLayout layouts[kRingSlots]{};
 for (uint32_t i = 0; i < kRingSlots; ++i) {
 layouts[i] = descLayout;
 }
 VkDescriptorSetAllocateInfo dsai{};
 dsai.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
 dsai.descriptorPool = descPool;
 dsai.descriptorSetCount = kRingSlots;
 dsai.pSetLayouts = layouts;
 if (vkAllocateDescriptorSets(device, &dsai, descSets) != VK_SUCCESS) {
 lastError = "vkAllocateDescriptorSets failed";
 return false;
 }
 static const char* kSpvNames[4] = {
 "pass0_depth_scatter.spv",
 "pass1_gather_inpaint_composite.spv",
 "pass2_passthrough_composite.spv",
 "pass3_fast_single_gather.spv",
 };
 for (int i = 0; i < 4; ++i) {
 std::vector<uint8_t> spvBytes;
 const std::string variantDir = shaderDir + "/" + shaderVariantFor(gpuArch);
 const std::string fullPath = (std::ifstream(variantDir + "/" + kSpvNames[0]).good() ? variantDir : shaderDir) + "/" + kSpvNames[i];
 if (!LoadBinaryFile(fullPath, spvBytes) || (spvBytes.size() % 4u) != 0u) {
 lastError = "Failed to load SPIR-V shader: " + fullPath;
 return false;
 }
 VkShaderModuleCreateInfo smci{};
 smci.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
 smci.codeSize = spvBytes.size();
 smci.pCode = reinterpret_cast<const uint32_t*>(spvBytes.data());
 VkShaderModule mod = VK_NULL_HANDLE;
 if (vkCreateShaderModule(device, &smci, nullptr, &mod) != VK_SUCCESS) {
 lastError = "vkCreateShaderModule failed for " + fullPath;
 return false;
 }
 VkComputePipelineCreateInfo cpInfo{};
 cpInfo.sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO;
 cpInfo.stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
 cpInfo.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
 cpInfo.stage.module = mod;
 cpInfo.stage.pName = "main";
 cpInfo.layout = pipeLayout;
 const VkResult pr = vkCreateComputePipelines(device, VK_NULL_HANDLE, 1, &cpInfo, nullptr, &pipelines[i]);
 vkDestroyShaderModule(device, mod, nullptr);
 if (pr != VK_SUCCESS) {
 lastError = "vkCreateComputePipelines failed for " + fullPath;
 return false;
 }
 }
 const VkDeviceSize cbTotal = static_cast<VkDeviceSize>(kRingSlots) * cbStride;
 if (!CreateBuffer(cbTotal, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,
 VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
 cbBuffer, cbMem)) {
 lastError = "Failed to create uniform buffer";
 return false;
 }
 void* mappedPtr = nullptr;
 if (vkMapMemory(device, cbMem, 0, cbTotal, 0, &mappedPtr) != VK_SUCCESS) {
 lastError = "Failed to map uniform buffer";
 return false;
 }
 cbMapped = static_cast<uint8_t*>(mappedPtr);
 if (!CreateBuffer(128u, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT,
 VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, dummyMatrixBuf, dummyMatrixMem)) {
 lastError = "Failed to create dummy matrix buffer";
 return false;
 }
 CreateImage2D(1u, 1u, VK_FORMAT_R32G32B32A32_SFLOAT, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT,
 dummyRgba32f.img, dummyRgba32f.mem, dummyRgba32f.view);
 CreateImage2D(1u, 1u, VK_FORMAT_R32G32_SFLOAT, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT,
 dummyRg32f.img, dummyRg32f.mem, dummyRg32f.view);
 CreateImage2D(1u, 1u, VK_FORMAT_R32_SFLOAT, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT,
 dummyR32f.img, dummyR32f.mem, dummyR32f.view);
 CreateImage2D(1u, 1u, VK_FORMAT_R8_UINT, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT,
 dummyR8ui.img, dummyR8ui.mem, dummyR8ui.view);
 CreateImage2D(1u, 1u, VK_FORMAT_R32G32B32A32_SFLOAT, VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT,
 dummyOutputRgba32f.img, dummyOutputRgba32f.mem, dummyOutputRgba32f.view);
 vkResetFences(device, 1, &fence);
 vkResetCommandBuffer(cmdBuf, 0);
 VkCommandBufferBeginInfo bi{};
 bi.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
 bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
 vkBeginCommandBuffer(cmdBuf, &bi);
 vkCmdFillBuffer(cmdBuf, dummyMatrixBuf, 0, 128u, 0u);
 auto prepDummy = [&](VkImage img) {
 TransitionImage(img, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
 0, VK_ACCESS_TRANSFER_WRITE_BIT,
 VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);
 VkClearColorValue zero{};
 VkImageSubresourceRange rng{VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
 vkCmdClearColorImage(cmdBuf, img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &zero, 1, &rng);
 TransitionImage(img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
 VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT,
 VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
 };
 prepDummy(dummyRgba32f.img);
 prepDummy(dummyRg32f.img);
 prepDummy(dummyR32f.img);
 prepDummy(dummyR8ui.img);
 TransitionImage(dummyOutputRgba32f.img, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
 0, VK_ACCESS_TRANSFER_WRITE_BIT,
 VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);
 {
 VkClearColorValue zero{};
 VkImageSubresourceRange rng{VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
 vkCmdClearColorImage(cmdBuf, dummyOutputRgba32f.img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &zero, 1, &rng);
 }
 TransitionImage(dummyOutputRgba32f.img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_GENERAL,
 VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_SHADER_WRITE_BIT,
 VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
 vkEndCommandBuffer(cmdBuf);
 VkSubmitInfo initSi{};
 initSi.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
 initSi.commandBufferCount = 1;
 initSi.pCommandBuffers = &cmdBuf;
 if (vkQueueSubmit(queue, 1, &initSi, fence) != VK_SUCCESS ||
 vkWaitForFences(device, 1, &fence, VK_TRUE, 5000000000ULL) != VK_SUCCESS) {
 lastError = "Failed to initialize Vulkan dummy resources";
 return false;
 }
 available = true;
 return true;
 }
};
VulkanWarpPulseBackend::VulkanWarpPulseBackend(const std::string& shaderDir)
 : impl_(std::make_unique<Impl>()) {
 AcquireThreadPool();
 impl_->InitOwned(shaderDir);
}
VulkanWarpPulseBackend::VulkanWarpPulseBackend(VkPhysicalDevice externalPhysDev,
 VkDevice externalDevice,
 VkQueue externalQueue,
 uint32_t externalQueueFamily,
 const std::string& shaderDir)
 : impl_(std::make_unique<Impl>()) {
 AcquireThreadPool();
 impl_->InitExternal(externalPhysDev, externalDevice, externalQueue, externalQueueFamily, shaderDir);
}
VulkanWarpPulseBackend::~VulkanWarpPulseBackend() {
 impl_.reset();
 ReleaseThreadPool();
}
bool VulkanWarpPulseBackend::isAvailable() const noexcept {
 return impl_->available;
}
bool VulkanWarpPulseBackend::isRdna4() const noexcept { return impl_ && impl_->rdna4; }
WarpPulseGpuArch VulkanWarpPulseBackend::arch() const noexcept { return impl_ ? impl_->gpuArch : WarpPulseGpuArch::Unknown; }
const char* VulkanWarpPulseBackend::archName() const noexcept { return ::warppulse::wrapper::archName(arch()); }
const WarpPulseArchFeatures& VulkanWarpPulseBackend::archFeatures() const noexcept { static const WarpPulseArchFeatures kEmpty{}; return impl_ ? impl_->archFeatures : kEmpty; }
bool VulkanWarpPulseBackend::deviceLost() const noexcept {
 return impl_->deviceLostFlag;
}
const std::string& VulkanWarpPulseBackend::adapterName() const noexcept {
 return impl_->adapterName;
}
const std::string& VulkanWarpPulseBackend::lastError() const noexcept {
 return impl_->lastError;
}
VkPhysicalDevice VulkanWarpPulseBackend::physicalDevice() const noexcept {
 return impl_->physDev;
}
VkDevice VulkanWarpPulseBackend::device() const noexcept {
 return impl_->device;
}
VkQueue VulkanWarpPulseBackend::computeQueue() const noexcept {
 return impl_->queue;
}
uint32_t VulkanWarpPulseBackend::computeQueueFamily() const noexcept {
 return impl_->computeQueueFamily;
}
VkBuffer VulkanWarpPulseBackend::scatterBuffer() const noexcept {
 return impl_->scatterBuf;
}
float VulkanWarpPulseBackend::timestampPeriodNs() const noexcept {
 return impl_->timestampPeriodNs;
}
bool VulkanWarpPulseBackend::EnsureScatterBuffer(uint32_t width, uint32_t height) {
 return impl_->available && impl_->EnsureScatter(width, height);
}
void VulkanWarpPulseBackend::RecordScatterBarrier(VkCommandBuffer cmdBuf) {
 if (!impl_->available || cmdBuf == VK_NULL_HANDLE || impl_->scatterBuf == VK_NULL_HANDLE) {
 return;
 }
 VkBufferMemoryBarrier bb{};
 bb.sType = VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER;
 bb.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
 bb.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
 bb.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
 bb.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
 bb.buffer = impl_->scatterBuf;
 bb.offset = 0;
 bb.size = impl_->scatterBytes;
 vkCmdPipelineBarrier(cmdBuf,
 VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
 VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
 0, 0, nullptr, 1, &bb, 0, nullptr);
}
bool VulkanWarpPulseBackend::SubmitAndWait(VkCommandBuffer cmdBuf) {
 if (!impl_->available || cmdBuf == VK_NULL_HANDLE) {
 return false;
 }
 impl_->FlushPendingPass0();
 impl_->lastP0Cmd = VK_NULL_HANDLE;
 vkResetFences(impl_->device, 1, &impl_->fence);
 VkSubmitInfo si{};
 si.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
 si.commandBufferCount = 1;
 si.pCommandBuffers = &cmdBuf;
 const VkResult subRes = vkQueueSubmit(impl_->queue, 1, &si, impl_->fence);
 if (subRes != VK_SUCCESS) {
 impl_->deviceLostFlag = true;
 impl_->available = false;
 char buf[96]{};
 std::snprintf(buf, sizeof(buf), "vkQueueSubmit failed (VkResult=%d)", static_cast<int>(subRes));
 impl_->lastError = buf;
 return false;
 }
 const VkResult waitRes = impl_->SpinWaitFence() ? VK_SUCCESS : VK_TIMEOUT;
 if (waitRes != VK_SUCCESS) {
 impl_->deviceLostFlag = true;
 impl_->available = false;
 char buf[96]{};
 std::snprintf(buf, sizeof(buf), "vkWaitForFences timeout/error (VkResult=%d)", static_cast<int>(waitRes));
 impl_->lastError = buf;
 return false;
 }
 return true;
}
bool VulkanWarpPulseBackend::RecordDispatch(VkCommandBuffer cmdBuf,
 WarpPass pass,
 warp_ref::Grid2D grid,
 const WarpPulseGpuConstants& constants,
 const VulkanNativeResourceBindings& res,
 bool emitOutputBarrier) {
 if (!impl_->available || cmdBuf == VK_NULL_HANDLE) {
 return false;
 }
 impl_->FlushPendingPass0();
 const bool usesScatter = (pass == WarpPass::Pass0_DepthScatter || pass == WarpPass::Pass1_GatherInpaintComposite);
 if (usesScatter) {
  const uint32_t rawSW = (res.scatterW > 0u) ? res.scatterW : constants.outAndDepthDim[2];
  const uint32_t rawSH = (res.scatterH > 0u) ? res.scatterH : constants.outAndDepthDim[3];
  const uint32_t targetSW = (rawSW >= 1u && rawSW <= 16384u) ? rawSW : 1u;
  const uint32_t targetSH = (rawSH >= 1u && rawSH <= 16384u) ? rawSH : 1u;
  if (!impl_->EnsureScatter(targetSW, targetSH)) {
   return false;
  }
 }
 uint32_t dispX = std::max(1u, grid.x);
 uint32_t dispY = std::max(1u, grid.y);
 if (pass == WarpPass::Pass0_DepthScatter) {
  const uint32_t wg = warp_ref::workgroupSize();
  dispX = std::min(dispX, std::max(1u, (constants.outAndDepthDim[2] + wg - 1u) / wg));
  dispY = std::min(dispY, std::max(1u, (constants.outAndDepthDim[3] + wg - 1u) / wg));
 }
 const bool reuseP0Slot =
  (pass == WarpPass::Pass1_GatherInpaintComposite &&
   cmdBuf == impl_->lastP0Cmd &&
   dispX == impl_->lastP0DispX &&
   dispY == impl_->lastP0DispY &&
   res.backbufferView == impl_->lastP0Res.backbufferView &&
   res.hudlessView == impl_->lastP0Res.hudlessView &&
   res.uiView == impl_->lastP0Res.uiView &&
   res.motionVecsView == impl_->lastP0Res.motionVecsView &&
   res.depthView == impl_->lastP0Res.depthView &&
   res.noWarpMaskView == impl_->lastP0Res.noWarpMaskView &&
   res.matrixBuffer == impl_->lastP0Res.matrixBuffer &&
   res.matrixBufBytes == impl_->lastP0Res.matrixBufBytes &&
   res.outputView == impl_->lastP0Res.outputView &&
   std::memcmp(&constants, &impl_->lastP0Const, sizeof(constants)) == 0);
 if (reuseP0Slot) {
  impl_->lastP0Cmd = VK_NULL_HANDLE;
  vkCmdBindPipeline(cmdBuf, VK_PIPELINE_BIND_POINT_COMPUTE, impl_->pipelines[static_cast<uint32_t>(pass)]);
 } else {
  const uint32_t slot = impl_->ringCursor;
  impl_->ringCursor = (impl_->ringCursor + 1u) % Impl::kRingSlots;
  const VkDeviceSize cbOffset = static_cast<VkDeviceSize>(slot) * impl_->cbStride;
  if (pass == WarpPass::Pass0_DepthScatter) {
   impl_->scatterGen++;
   if (impl_->scatterGen >= 32768u || impl_->scatterGen == 0u) {
    impl_->scatterGen = 1u;
    impl_->scatterNeedsClear = true;
   }
   impl_->lastP0Cmd = cmdBuf;
   impl_->lastP0Slot = slot;
   impl_->lastP0Res = res;
   impl_->lastP0Const = constants;
   impl_->lastP0DispX = dispX;
   impl_->lastP0DispY = dispY;
  } else {
   impl_->lastP0Cmd = VK_NULL_HANDLE;
  }
  WarpPulseGpuConstants patched = constants;
  patched.extentPad[0] = dispX;
  patched.extentPad[1] = dispY;
  patched.extentPad[2] = (patched.extentPad[2] & 9u) | (res.uiView != VK_NULL_HANDLE ? 2u : 0u) | (impl_->scatterGen << 16);
  std::memcpy(impl_->cbMapped + cbOffset, &patched, sizeof(patched));
  if (pass == WarpPass::Pass0_DepthScatter && impl_->scatterNeedsClear) {
   impl_->scatterNeedsClear = false;
   vkCmdFillBuffer(cmdBuf, impl_->scatterBuf, 0, impl_->scatterBytes, 0u);
   VkBufferMemoryBarrier bb{};
   bb.sType = VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER;
   bb.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
   bb.dstAccessMask = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT;
   bb.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
   bb.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
   bb.buffer = impl_->scatterBuf;
   bb.offset = 0;
   bb.size = impl_->scatterBytes;
   vkCmdPipelineBarrier(cmdBuf,
   VK_PIPELINE_STAGE_TRANSFER_BIT,
   VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
   0, 0, nullptr, 1, &bb, 0, nullptr);
  }
  VkDescriptorBufferInfo bufInfo{impl_->cbBuffer, cbOffset, 512};
  VkDescriptorBufferInfo matBufInfo{
  (res.matrixBuffer != VK_NULL_HANDLE) ? res.matrixBuffer : impl_->dummyMatrixBuf,
  0,
  (res.matrixBuffer != VK_NULL_HANDLE && res.matrixBufBytes > 0u) ? res.matrixBufBytes : 128u};
  VkDescriptorBufferInfo scatterBufInfo{
  (impl_->scatterBuf != VK_NULL_HANDLE) ? impl_->scatterBuf : impl_->dummyMatrixBuf,
  0,
  (impl_->scatterBuf != VK_NULL_HANDLE) ? impl_->scatterBytes : 128u};
  VkDescriptorImageInfo imgInfos[7]{};
  imgInfos[0] = {VK_NULL_HANDLE, res.backbufferView ? res.backbufferView : impl_->dummyRgba32f.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
  imgInfos[1] = {VK_NULL_HANDLE, res.hudlessView ? res.hudlessView : impl_->dummyRgba32f.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
  imgInfos[2] = {VK_NULL_HANDLE, res.uiView ? res.uiView : impl_->dummyRgba32f.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
  imgInfos[3] = {VK_NULL_HANDLE, res.motionVecsView ? res.motionVecsView : impl_->dummyRg32f.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
  imgInfos[4] = {VK_NULL_HANDLE, res.depthView ? res.depthView : impl_->dummyR32f.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
  imgInfos[5] = {VK_NULL_HANDLE, res.noWarpMaskView ? res.noWarpMaskView : impl_->dummyR8ui.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
  imgInfos[6] = {VK_NULL_HANDLE, res.outputView ? res.outputView : impl_->dummyOutputRgba32f.view, VK_IMAGE_LAYOUT_GENERAL};
  VkDescriptorSet set = impl_->descSets[slot];
  VkWriteDescriptorSet writes[10]{};
  writes[0].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
  writes[0].dstSet = set;
  writes[0].dstBinding = 0u;
  writes[0].descriptorCount = 1u;
  writes[0].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
  writes[0].pBufferInfo = &bufInfo;
  for (uint32_t i = 0; i < 6u; ++i) {
   writes[1u + i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
   writes[1u + i].dstSet = set;
   writes[1u + i].dstBinding = 1u + i;
   writes[1u + i].descriptorCount = 1u;
   writes[1u + i].descriptorType = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
   writes[1u + i].pImageInfo = &imgInfos[i];
  }
  writes[7].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
  writes[7].dstSet = set;
  writes[7].dstBinding = 7u;
  writes[7].descriptorCount = 1u;
  writes[7].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
  writes[7].pBufferInfo = &matBufInfo;
  writes[8].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
  writes[8].dstSet = set;
  writes[8].dstBinding = 8u;
  writes[8].descriptorCount = 1u;
  writes[8].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
  writes[8].pBufferInfo = &scatterBufInfo;
  writes[9].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
  writes[9].dstSet = set;
  writes[9].dstBinding = 9u;
  writes[9].descriptorCount = 1u;
  writes[9].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
  writes[9].pImageInfo = &imgInfos[6];
  vkUpdateDescriptorSets(impl_->device, 10, writes, 0, nullptr);
  vkCmdBindPipeline(cmdBuf, VK_PIPELINE_BIND_POINT_COMPUTE, impl_->pipelines[static_cast<uint32_t>(pass)]);
  vkCmdBindDescriptorSets(cmdBuf, VK_PIPELINE_BIND_POINT_COMPUTE, impl_->pipeLayout,
  0, 1, &set, 0, nullptr);
 }
 vkCmdDispatch(cmdBuf, dispX, dispY, 1u);
 if (emitOutputBarrier && pass != WarpPass::Pass0_DepthScatter && res.outputView != VK_NULL_HANDLE) {
 VkMemoryBarrier mb{};
 mb.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
 mb.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
 mb.dstAccessMask = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT;
 vkCmdPipelineBarrier(cmdBuf,
 VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
 VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
 0, 1, &mb, 0, nullptr, 0, nullptr);
 }
 return true;
}
void VulkanWarpPulseBackend::ScatterBarrier() {
}
void VulkanWarpPulseBackend::Dispatch(WarpPass pass,
 warp_ref::Grid2D grid,
 const WarpPulseGpuConstants& constants,
 const WarpPulseResourceBindings& res) {
 if (!impl_->available) {
 return;
 }
 const uint32_t slot = impl_->ringCursor;
 impl_->ringCursor = (impl_->ringCursor + 1u) % Impl::kRingSlots;
 const VkDeviceSize cbOffset = static_cast<VkDeviceSize>(slot) * impl_->cbStride;
 if (pass == WarpPass::Pass0_DepthScatter) {
  impl_->scatterGen++;
  if (impl_->scatterGen >= 32768u || impl_->scatterGen == 0u) {
   impl_->scatterGen = 1u;
   impl_->scatterNeedsClear = true;
  }
 }
 uint32_t dispX = std::max(1u, grid.x);
 uint32_t dispY = std::max(1u, grid.y);
 if (pass == WarpPass::Pass0_DepthScatter) {
  const uint32_t wg = warp_ref::workgroupSize();
  dispX = std::min(dispX, std::max(1u, (constants.outAndDepthDim[2] + wg - 1u) / wg));
  dispY = std::min(dispY, std::max(1u, (constants.outAndDepthDim[3] + wg - 1u) / wg));
 }
 WarpPulseGpuConstants patchedDisp = constants;
 patchedDisp.extentPad[0] = dispX;
 patchedDisp.extentPad[1] = dispY;
 patchedDisp.extentPad[2] = (patchedDisp.extentPad[2] & 9u) | (res.ui != nullptr ? 2u : 0u) | (impl_->scatterGen << 16);
 std::memcpy(impl_->cbMapped + cbOffset, &patchedDisp, sizeof(patchedDisp));
 vkResetFences(impl_->device, 1, &impl_->fence);
 vkResetCommandBuffer(impl_->cmdBuf, 0);
 VkCommandBufferBeginInfo bi{};
 bi.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
 bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
 vkBeginCommandBuffer(impl_->cmdBuf, &bi);
 VkImageView srvViews[6]{};
 auto bindImg = [&](int idx, const auto* img, VkFormat fmt, uint32_t bpp, VkImageView dummyView) {
 if (img == nullptr || img->width() == 0u || img->height() == 0u || img->raw().empty()) {
  srvViews[idx] = dummyView;
  return;
 }
 const uint32_t w = img->width();
 const uint32_t h = img->height();
 const VkDeviceSize byteSize = static_cast<VkDeviceSize>(w) * h * bpp;
 Impl::PooledSrv& ps = impl_->dispSrvs[idx];
 if (ps.img == VK_NULL_HANDLE || ps.w != w || ps.h != h) {
  impl_->DestroyPooledSrv(ps);
  impl_->CreateBuffer(byteSize, VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
   VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
   ps.stgBuf, ps.stgMem);
  vkMapMemory(impl_->device, ps.stgMem, 0, byteSize, 0, &ps.stgMapped);
  impl_->CreateImage2D(w, h, fmt,
   VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT,
   ps.img, ps.mem, ps.view);
  ps.w = w; ps.h = h; ps.layout = VK_IMAGE_LAYOUT_UNDEFINED;
 }
 if (ps.stgMapped) {
  const auto* srcBytes = reinterpret_cast<const uint8_t*>(img->raw().data());
  const size_t rowBytes = static_cast<size_t>(w) * bpp;
  ParallelForRows(h, static_cast<size_t>(w) * h, [&](uint32_t y0, uint32_t y1) {
   std::memcpy(static_cast<uint8_t*>(ps.stgMapped) + static_cast<size_t>(y0) * rowBytes,
               srcBytes + static_cast<size_t>(y0) * rowBytes,
               static_cast<size_t>(y1 - y0) * rowBytes);
  });
 }
 impl_->TransitionImage(ps.img, ps.layout, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
  (ps.layout == VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL) ? VK_ACCESS_SHADER_READ_BIT : 0,
  VK_ACCESS_TRANSFER_WRITE_BIT,
  (ps.layout == VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL) ? VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT : VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
  VK_PIPELINE_STAGE_TRANSFER_BIT);
 VkBufferImageCopy region{};
 region.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
 region.imageSubresource.layerCount = 1;
 region.imageExtent = {w, h, 1u};
 vkCmdCopyBufferToImage(impl_->cmdBuf, ps.stgBuf, ps.img,
  VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);
 impl_->TransitionImage(ps.img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
  VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT,
  VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
 ps.layout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
 srvViews[idx] = ps.view;
 };
 bindImg(0, res.backbuffer, VK_FORMAT_R32G32B32A32_SFLOAT, 16u, impl_->dummyRgba32f.view);
 bindImg(1, res.hudless, VK_FORMAT_R32G32B32A32_SFLOAT, 16u, impl_->dummyRgba32f.view);
 bindImg(2, res.ui, VK_FORMAT_R32G32B32A32_SFLOAT, 16u, impl_->dummyRgba32f.view);
 bindImg(3, res.motionVectors, VK_FORMAT_R32G32_SFLOAT, 8u, impl_->dummyRg32f.view);
 bindImg(4, res.depth, VK_FORMAT_R32_SFLOAT, 4u, impl_->dummyR32f.view);
 bindImg(5, res.noWarpMask, VK_FORMAT_R8_UINT, 1u, impl_->dummyR8ui.view);
 VkBuffer matBuf = impl_->dummyMatrixBuf;
 if (res.matrixBuffer != nullptr) {
  if (impl_->dispMatBuf == VK_NULL_HANDLE) {
   impl_->CreateBuffer(sizeof(WarpPulseMatrixBufferGpu), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
    VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
    impl_->dispMatBuf, impl_->dispMatMem);
   vkMapMemory(impl_->device, impl_->dispMatMem, 0, sizeof(WarpPulseMatrixBufferGpu), 0, &impl_->dispMatMapped);
  }
  if (impl_->dispMatMapped) {
   std::memcpy(impl_->dispMatMapped, res.matrixBuffer, sizeof(WarpPulseMatrixBufferGpu));
  }
  matBuf = impl_->dispMatBuf;
 }
 const uint32_t fallbackW = (res.depth != nullptr) ? std::max(1u, res.depth->width()) : 1u;
 const uint32_t fallbackH = (res.depth != nullptr) ? std::max(1u, res.depth->height()) : 1u;
 const uint32_t rawSW = constants.outAndDepthDim[2];
 const uint32_t rawSH = constants.outAndDepthDim[3];
 const uint32_t targetScatterW = (rawSW >= 1u && rawSW <= 16384u) ? rawSW : fallbackW;
 const uint32_t targetScatterH = (rawSH >= 1u && rawSH <= 16384u) ? rawSH : fallbackH;
 if (!impl_->EnsureScatter(targetScatterW, targetScatterH)) {
  return;
 }
 if (pass == WarpPass::Pass0_DepthScatter && impl_->scatterNeedsClear) {
  impl_->scatterNeedsClear = false;
  vkCmdFillBuffer(impl_->cmdBuf, impl_->scatterBuf, 0, impl_->scatterBytes, 0u);
  VkBufferMemoryBarrier bb{};
  bb.sType = VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER;
  bb.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
  bb.dstAccessMask = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT;
  bb.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
  bb.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
  bb.buffer = impl_->scatterBuf;
  bb.offset = 0;
  bb.size = impl_->scatterBytes;
  vkCmdPipelineBarrier(impl_->cmdBuf,
   VK_PIPELINE_STAGE_TRANSFER_BIT,
   VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
   0, 0, nullptr, 1, &bb, 0, nullptr);
 }
 const uint32_t outW = (res.output != nullptr) ? std::max(1u, res.output->width()) : 1u;
 const uint32_t outH = (res.output != nullptr) ? std::max(1u, res.output->height()) : 1u;
 const VkDeviceSize readbackBytes = static_cast<VkDeviceSize>(outW) * outH * 16u;
 if (impl_->dispOut.img == VK_NULL_HANDLE || impl_->dispOut.w != outW || impl_->dispOut.h != outH) {
  impl_->DestroyPooledSrv(impl_->dispOut);
  if (impl_->dispRbMapped != nullptr) { vkUnmapMemory(impl_->device, impl_->dispRbMem); impl_->dispRbMapped = nullptr; }
  if (impl_->dispRbBuf != VK_NULL_HANDLE) { vkDestroyBuffer(impl_->device, impl_->dispRbBuf, nullptr); impl_->dispRbBuf = VK_NULL_HANDLE; }
  if (impl_->dispRbMem != VK_NULL_HANDLE) { vkFreeMemory(impl_->device, impl_->dispRbMem, nullptr); impl_->dispRbMem = VK_NULL_HANDLE; }
  impl_->CreateImage2D(outW, outH, VK_FORMAT_R32G32B32A32_SFLOAT,
   VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT,
   impl_->dispOut.img, impl_->dispOut.mem, impl_->dispOut.view);
  impl_->dispOut.w = outW; impl_->dispOut.h = outH; impl_->dispOut.layout = VK_IMAGE_LAYOUT_UNDEFINED;
  impl_->CreateBuffer(readbackBytes, VK_BUFFER_USAGE_TRANSFER_DST_BIT,
   VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
   impl_->dispRbBuf, impl_->dispRbMem);
  vkMapMemory(impl_->device, impl_->dispRbMem, 0, readbackBytes, 0, &impl_->dispRbMapped);
  impl_->dispRbBytes = readbackBytes;
 }
 impl_->TransitionImage(impl_->dispOut.img, impl_->dispOut.layout, VK_IMAGE_LAYOUT_GENERAL,
  (impl_->dispOut.layout == VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL) ? VK_ACCESS_TRANSFER_READ_BIT : 0,
  VK_ACCESS_SHADER_WRITE_BIT,
  (impl_->dispOut.layout == VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL) ? VK_PIPELINE_STAGE_TRANSFER_BIT : VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
  VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
 impl_->dispOut.layout = VK_IMAGE_LAYOUT_GENERAL;
 VkDescriptorBufferInfo bufInfo{impl_->cbBuffer, cbOffset, 512};
 VkDescriptorBufferInfo matBufInfo{matBuf, 0, sizeof(WarpPulseMatrixBufferGpu)};
 VkDescriptorBufferInfo scatterBufInfo{impl_->scatterBuf, 0, impl_->scatterBytes};
 VkDescriptorImageInfo imgInfos[7]{};
 for (int i = 0; i < 6; ++i) {
  imgInfos[i] = {VK_NULL_HANDLE, srvViews[i], VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
 }
 imgInfos[6] = {VK_NULL_HANDLE, impl_->dispOut.view, VK_IMAGE_LAYOUT_GENERAL};
 VkDescriptorSet set = impl_->descSets[slot];
 VkWriteDescriptorSet writes[10]{};
 writes[0].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
 writes[0].dstSet = set; writes[0].dstBinding = 0; writes[0].descriptorCount = 1;
 writes[0].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER; writes[0].pBufferInfo = &bufInfo;
 for (uint32_t i = 0; i < 6u; ++i) {
  writes[1u + i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
  writes[1u + i].dstSet = set; writes[1u + i].dstBinding = 1u + i; writes[1u + i].descriptorCount = 1;
  writes[1u + i].descriptorType = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE; writes[1u + i].pImageInfo = &imgInfos[i];
 }
 writes[7].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
 writes[7].dstSet = set; writes[7].dstBinding = 7u; writes[7].descriptorCount = 1;
 writes[7].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER; writes[7].pBufferInfo = &matBufInfo;
 writes[8].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
 writes[8].dstSet = set; writes[8].dstBinding = 8u; writes[8].descriptorCount = 1;
 writes[8].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER; writes[8].pBufferInfo = &scatterBufInfo;
 writes[9].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
 writes[9].dstSet = set; writes[9].dstBinding = 9u; writes[9].descriptorCount = 1;
 writes[9].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE; writes[9].pImageInfo = &imgInfos[6];
 vkUpdateDescriptorSets(impl_->device, 10, writes, 0, nullptr);
 vkCmdBindPipeline(impl_->cmdBuf, VK_PIPELINE_BIND_POINT_COMPUTE, impl_->pipelines[static_cast<uint32_t>(pass)]);
 vkCmdBindDescriptorSets(impl_->cmdBuf, VK_PIPELINE_BIND_POINT_COMPUTE, impl_->pipeLayout, 0, 1, &set, 0, nullptr);
 vkCmdDispatch(impl_->cmdBuf, dispX, dispY, 1u);
 const bool needReadback = (pass != WarpPass::Pass0_DepthScatter && res.output != nullptr);
 if (needReadback) {
  impl_->TransitionImage(impl_->dispOut.img, VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
   VK_ACCESS_SHADER_WRITE_BIT, VK_ACCESS_TRANSFER_READ_BIT,
   VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);
  impl_->dispOut.layout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
  VkBufferImageCopy region{};
  region.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
  region.imageSubresource.layerCount = 1;
  region.imageExtent = {outW, outH, 1u};
  vkCmdCopyImageToBuffer(impl_->cmdBuf, impl_->dispOut.img, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
   impl_->dispRbBuf, 1, &region);
 }
 vkEndCommandBuffer(impl_->cmdBuf);
 VkSubmitInfo si{};
 si.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
 si.commandBufferCount = 1;
 si.pCommandBuffers = &impl_->cmdBuf;
 const VkResult subRes = vkQueueSubmit(impl_->queue, 1, &si, impl_->fence);
 if (subRes != VK_SUCCESS) {
  impl_->deviceLostFlag = true;
  impl_->available = false;
  char buf[96]{};
  std::snprintf(buf, sizeof(buf), "vkQueueSubmit failed (VkResult=%d)", static_cast<int>(subRes));
  impl_->lastError = buf;
 } else if (!impl_->SpinWaitFence()) {
  impl_->deviceLostFlag = true;
  impl_->available = false;
  impl_->lastError = "vkWaitForFences timeout/error";
 }
 if (!impl_->deviceLostFlag && needReadback && impl_->dispRbMapped != nullptr) {
  const auto* pixels = static_cast<const warp_ref::Float4*>(impl_->dispRbMapped);
  auto* dst = &res.output->at(0, 0);
  ParallelForRows(outH, static_cast<size_t>(outW) * outH, [&](uint32_t y0, uint32_t y1) {
   std::memcpy(dst + static_cast<size_t>(y0) * outW,
               pixels + static_cast<size_t>(y0) * outW,
               static_cast<size_t>(y1 - y0) * outW * sizeof(warp_ref::Float4));
  });
 }
}
}
