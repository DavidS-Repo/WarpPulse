#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <d3d11.h>
#include <d3d12.h>
#include <wrl/client.h>
#include <vulkan/vulkan.h>
#include <algorithm>
#include <cerrno>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <string>
#include <vector>
#include "warppulse_backend_d3d11.h"
#include "warppulse_backend_d3d12.h"
#include "warppulse_backend_vulkan.h"
#include "warppulse_runtime_adapter.h"
#include <chrono>
#include <cstdlib>
using Microsoft::WRL::ComPtr;
namespace warppulse::wp { uint32_t gInstanceCounter = 0x4000u; }
namespace {
int g_checks   = 0;
int g_failures = 0;
#define CHECK(cond, msg)                                                        \
    do {                                                                        \
        ++g_checks;                                                             \
        if (!(cond)) {                                                          \
            ++g_failures;                                                       \
            std::printf("  FAIL %s:%d: %s\n", __FILE__, __LINE__, (msg));       \
        }                                                                       \
    } while (0)
void SetIdentity(float m[16]) {
    for (int i = 0; i < 16; ++i) {
        m[i] = (i % 5 == 0) ? 1.0f : 0.0f;
    }
}
void MakeYawPitch(float yawRad, float pitchRad, float tx, float ty, float m[16]) {
    SetIdentity(m);
    const float cy = std::cos(yawRad), sy = std::sin(yawRad);
    const float cp = std::cos(pitchRad), sp = std::sin(pitchRad);
    m[0]  = cy;
    m[1]  = sy * sp;
    m[2]  = sy * cp;
    m[3]  = tx;
    m[4]  = 0.0f;
    m[5]  = cp;
    m[6]  = -sp;
    m[7]  = ty;
    m[8]  = -sy;
    m[9]  = cy * sp;
    m[10] = cy * cp;
}
warppulse::wrapper::WarpPulseGpuConstants MakeConstants(uint32_t w, uint32_t h, float yawRad, float pitchRad = 0.0f,
                                                      float tx = 0.0f, float ty = 0.0f, uint32_t frameId = 0u) {
    warppulse::wrapper::WarpPulseGpuConstants c{};
    c.outAndDepthDim[0] = w;
    c.outAndDepthDim[1] = h;
    c.outAndDepthDim[2] = w;
    c.outAndDepthDim[3] = h;
    const int32_t sr[4] = {0, 0, static_cast<int32_t>(w), static_cast<int32_t>(h)};
    std::memcpy(c.outputSubrect, sr, sizeof(sr));
    std::memcpy(c.backbufferSubrect, sr, sizeof(sr));
    std::memcpy(c.hudlessSubrect, sr, sizeof(sr));
    std::memcpy(c.uiSubrect, sr, sizeof(sr));
    std::memcpy(c.depthSubrect, sr, sizeof(sr));
    std::memcpy(c.mvSubrect, sr, sizeof(sr));
    std::memcpy(c.noWarpSubrect, sr, sizeof(sr));
    const float radiusR = 3.0f;
    uint32_t rBits = 0u;
    std::memcpy(&rBits, &radiusR, sizeof(rBits));
    c.seedRadiusFrame[0] = 257u + frameId * 257u;
    c.seedRadiusFrame[1] = rBits;
    c.seedRadiusFrame[2] = frameId;
    c.boolFlags[0] = 1u;
    c.extentPad[0] = w;
    c.extentPad[1] = h;
    MakeYawPitch(yawRad * 0.25f, pitchRad * 0.25f, tx, ty, c.camRelMatrixA);
    MakeYawPitch(yawRad, pitchRad, tx, ty, c.camRelMatrixB);
    return c;
}
bool BenchD3D12Resolution(warppulse::wrapper::D3D12WarpPulseBackend& gpu,
                          uint32_t w, uint32_t h, int warmup, int iters,
                          double& outPass01Ms, double& outPass2Ms, double& outPass3Ms,
                          int soakFrames) {
    using namespace warppulse::wrapper;
    ID3D12Device* dev = gpu.device();
    ID3D12CommandQueue* q = gpu.commandQueue();
    if (!dev || !q) return false;
    auto makeTex = [&](DXGI_FORMAT fmt, D3D12_RESOURCE_FLAGS flags, D3D12_RESOURCE_STATES state,
                       ComPtr<ID3D12Resource>& out) {
        D3D12_HEAP_PROPERTIES hp{};
        hp.Type = D3D12_HEAP_TYPE_DEFAULT;
        D3D12_RESOURCE_DESC d{};
        d.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
        d.Width = w;
        d.Height = h;
        d.DepthOrArraySize = 1;
        d.MipLevels = 1;
        d.Format = fmt;
        d.SampleDesc.Count = 1;
        d.Flags = flags;
        return SUCCEEDED(dev->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &d, state, nullptr, IID_PPV_ARGS(&out)));
    };
    ComPtr<ID3D12Resource> hudless, depth, output;
    if (!makeTex(DXGI_FORMAT_R32G32B32A32_FLOAT, D3D12_RESOURCE_FLAG_NONE, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE, hudless) ||
        !makeTex(DXGI_FORMAT_R32_FLOAT, D3D12_RESOURCE_FLAG_NONE, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE, depth) ||
        !makeTex(DXGI_FORMAT_R32G32B32A32_FLOAT, D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS, D3D12_RESOURCE_STATE_UNORDERED_ACCESS, output)) {
        return false;
    }
    ComPtr<ID3D12CommandAllocator> alloc;
    ComPtr<ID3D12GraphicsCommandList> cmd;
    if (FAILED(dev->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&alloc))) ||
        FAILED(dev->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, alloc.Get(), nullptr, IID_PPV_ARGS(&cmd)))) {
        return false;
    }
    cmd->Close();
    D3D12_QUERY_HEAP_DESC qhd{};
    qhd.Type = D3D12_QUERY_HEAP_TYPE_TIMESTAMP;
    qhd.Count = 2;
    ComPtr<ID3D12QueryHeap> qHeap;
    if (FAILED(dev->CreateQueryHeap(&qhd, IID_PPV_ARGS(&qHeap)))) return false;
    D3D12_HEAP_PROPERTIES rbhp{};
    rbhp.Type = D3D12_HEAP_TYPE_READBACK;
    D3D12_RESOURCE_DESC rbd{};
    rbd.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
    rbd.Width = sizeof(uint64_t) * 2;
    rbd.Height = 1;
    rbd.DepthOrArraySize = 1;
    rbd.MipLevels = 1;
    rbd.SampleDesc.Count = 1;
    rbd.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    ComPtr<ID3D12Resource> qReadback;
    if (FAILED(dev->CreateCommittedResource(&rbhp, D3D12_HEAP_FLAG_NONE, &rbd, D3D12_RESOURCE_STATE_COPY_DEST, nullptr, IID_PPV_ARGS(&qReadback)))) {
        return false;
    }
    UINT64 freq = 0;
    if (FAILED(q->GetTimestampFrequency(&freq)) || freq == 0) return false;
    if (!gpu.EnsureScatterBuffer(w, h)) return false;
    D3D12NativeResourceBindings res{};
    res.hudless = hudless.Get();
    res.depth = depth.Get();
    res.output = output.Get();
    res.scatterW = w;
    res.scatterH = h;
    const auto scatterGrid = warppulse::warp_ref::ComputeScatterGrid(w, h);
    const auto outGrid = warppulse::warp_ref::ComputeOutputGrid(w, h);
    auto runOne = [&](int mode, uint32_t frameId, double& msOut) -> bool {
        const float yaw = (soakFrames > 0) ? (0.14f * std::sin(static_cast<float>(frameId) * 0.1f)) : 0.14f;
        const float pitch = (soakFrames > 0) ? (0.07f * std::cos(static_cast<float>(frameId) * 0.08f)) : 0.0f;
        const auto c = MakeConstants(w, h, yaw, pitch, 0.0f, 0.0f, frameId);
        alloc->Reset();
        cmd->Reset(alloc.Get(), nullptr);
        cmd->EndQuery(qHeap.Get(), D3D12_QUERY_TYPE_TIMESTAMP, 0);
        if (mode == 0) {
            if (!gpu.RecordDispatch(cmd.Get(), WarpPass::Pass0_DepthScatter, scatterGrid, c, res)) return false;
            gpu.RecordScatterBarrier(cmd.Get());
            if (!gpu.RecordDispatch(cmd.Get(), WarpPass::Pass1_GatherInpaintComposite, outGrid, c, res)) return false;
        } else if (mode == 2) {
            if (!gpu.RecordDispatch(cmd.Get(), WarpPass::Pass2_PassthroughComposite, outGrid, c, res)) return false;
        } else {
            if (!gpu.RecordDispatch(cmd.Get(), WarpPass::Pass3_FastSingleGather, outGrid, c, res)) return false;
        }
        cmd->EndQuery(qHeap.Get(), D3D12_QUERY_TYPE_TIMESTAMP, 1);
        cmd->ResolveQueryData(qHeap.Get(), D3D12_QUERY_TYPE_TIMESTAMP, 0, 2, qReadback.Get(), 0);
        if (FAILED(cmd->Close())) return false;
        ID3D12CommandList* lists[1] = {cmd.Get()};
        q->ExecuteCommandLists(1, lists);
        if (!gpu.WaitForGpu()) return false;
        uint64_t* ts = nullptr;
        D3D12_RANGE rr{0, sizeof(uint64_t) * 2};
        if (SUCCEEDED(qReadback->Map(0, &rr, reinterpret_cast<void**>(&ts)))) {
            const uint64_t delta = (ts[1] >= ts[0]) ? (ts[1] - ts[0]) : 0ull;
            msOut = (static_cast<double>(delta) * 1000.0) / static_cast<double>(freq);
            D3D12_RANGE wr{0, 0};
            qReadback->Unmap(0, &wr);
        }
        return true;
    };
    if (soakFrames > 0) {
        for (int f = 0; f < soakFrames; ++f) {
            double ms = 0.0;
            if (!runOne(0, static_cast<uint32_t>(f), ms)) return false;
        }
        return !gpu.deviceRemoved();
    }
    auto benchMode = [&](int mode, double& avgMs) -> bool {
        double dummy = 0.0;
        for (int i = 0; i < warmup; ++i) {
            if (!runOne(mode, static_cast<uint32_t>(i), dummy)) return false;
        }
        std::vector<double> samples;
        samples.reserve(static_cast<size_t>(std::max(0, iters)));
        for (int i = 0; i < iters; ++i) {
            double ms = 0.0;
            if (!runOne(mode, static_cast<uint32_t>(warmup + i), ms)) return false;
            samples.push_back(ms);
        }
        if (samples.empty()) { avgMs = 0.0; return true; }
        std::sort(samples.begin(), samples.end());
        const size_t mid = samples.size() / 2;
        avgMs = (samples.size() % 2u == 1u) ? samples[mid]
                                           : 0.5 * (samples[mid - 1] + samples[mid]);
        return true;
    };
    return benchMode(0, outPass01Ms) && benchMode(2, outPass2Ms) && benchMode(3, outPass3Ms);
}
bool BenchD3D11On12Resolution(warppulse::wrapper::D3D11On12WarpPulseBackend& gpu,
                              uint32_t w, uint32_t h, int warmup, int iters,
                              double& outPass01Ms, double& outPass2Ms, double& outPass3Ms) {
    using namespace warppulse::wrapper;
    D3D12WarpPulseBackend* d12 = gpu.d3d12Backend();
    if (!d12 || !d12->isAvailable()) return false;
    ID3D12Device* dev = d12->device();
    ID3D12CommandQueue* q = d12->commandQueue();
    if (!dev || !q) return false;
    auto makeTex = [&](DXGI_FORMAT fmt, D3D12_RESOURCE_FLAGS flags, D3D12_RESOURCE_STATES state,
                       ComPtr<ID3D12Resource>& out) {
        D3D12_HEAP_PROPERTIES hp{}; hp.Type = D3D12_HEAP_TYPE_DEFAULT;
        D3D12_RESOURCE_DESC d{}; d.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
        d.Width = w; d.Height = h; d.DepthOrArraySize = 1; d.MipLevels = 1;
        d.Format = fmt; d.SampleDesc.Count = 1; d.Flags = flags;
        return SUCCEEDED(dev->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &d, state, nullptr, IID_PPV_ARGS(&out)));
    };
    ComPtr<ID3D12Resource> hudless, depth, output;
    if (!makeTex(DXGI_FORMAT_R32G32B32A32_FLOAT, D3D12_RESOURCE_FLAG_NONE, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE, hudless) ||
        !makeTex(DXGI_FORMAT_R32_FLOAT, D3D12_RESOURCE_FLAG_NONE, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE, depth) ||
        !makeTex(DXGI_FORMAT_R32G32B32A32_FLOAT, D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS, D3D12_RESOURCE_STATE_UNORDERED_ACCESS, output)) {
        return false;
    }
    ComPtr<ID3D11Resource> wHudless, wDepth, wOut;
    if (!gpu.WrapD3D12Resource(hudless.Get(), D3D11_BIND_SHADER_RESOURCE,
                               D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE,
                               D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE, &wHudless) ||
        !gpu.WrapD3D12Resource(depth.Get(), D3D11_BIND_SHADER_RESOURCE,
                               D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE,
                               D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE, &wDepth) ||
        !gpu.WrapD3D12Resource(output.Get(), D3D11_BIND_UNORDERED_ACCESS,
                               D3D12_RESOURCE_STATE_UNORDERED_ACCESS,
                               D3D12_RESOURCE_STATE_UNORDERED_ACCESS, &wOut)) {
        return false;
    }
    ID3D11Resource* allWrapped[3] = {wHudless.Get(), wDepth.Get(), wOut.Get()};
    gpu.ReleaseWrappedAndFlush(allWrapped, 3u);
    ComPtr<ID3D12CommandAllocator> alloc;
    ComPtr<ID3D12GraphicsCommandList> cmd;
    if (FAILED(dev->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&alloc))) ||
        FAILED(dev->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, alloc.Get(), nullptr, IID_PPV_ARGS(&cmd)))) {
        return false;
    }
    cmd->Close();
    D3D12_QUERY_HEAP_DESC qhd{}; qhd.Type = D3D12_QUERY_HEAP_TYPE_TIMESTAMP; qhd.Count = 2;
    ComPtr<ID3D12QueryHeap> qHeap;
    if (FAILED(dev->CreateQueryHeap(&qhd, IID_PPV_ARGS(&qHeap)))) return false;
    D3D12_HEAP_PROPERTIES rbhp{}; rbhp.Type = D3D12_HEAP_TYPE_READBACK;
    D3D12_RESOURCE_DESC rbd{}; rbd.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
    rbd.Width = sizeof(uint64_t) * 2; rbd.Height = 1; rbd.DepthOrArraySize = 1; rbd.MipLevels = 1;
    rbd.SampleDesc.Count = 1; rbd.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    ComPtr<ID3D12Resource> qReadback;
    if (FAILED(dev->CreateCommittedResource(&rbhp, D3D12_HEAP_FLAG_NONE, &rbd, D3D12_RESOURCE_STATE_COPY_DEST, nullptr, IID_PPV_ARGS(&qReadback)))) {
        return false;
    }
    UINT64 freq = 0;
    if (FAILED(q->GetTimestampFrequency(&freq)) || freq == 0) return false;
    if (!d12->EnsureScatterBuffer(w, h)) return false;
    D3D12NativeResourceBindings res{};
    res.hudless = hudless.Get();
    res.depth = depth.Get();
    res.output = output.Get();
    res.scatterW = w;
    res.scatterH = h;
    const auto scatterGrid = warppulse::warp_ref::ComputeScatterGrid(w, h);
    const auto outGrid = warppulse::warp_ref::ComputeOutputGrid(w, h);
    auto runOne = [&](int mode, uint32_t frameId, double& msOut) -> bool {
        const auto c = MakeConstants(w, h, 0.14f, 0.0f, 0.0f, 0.0f, frameId);
        gpu.AcquireWrapped(allWrapped, 3u);
        gpu.ReleaseWrappedAndFlush(allWrapped, 3u);
        alloc->Reset();
        cmd->Reset(alloc.Get(), nullptr);
        cmd->EndQuery(qHeap.Get(), D3D12_QUERY_TYPE_TIMESTAMP, 0);
        if (mode == 0) {
            if (!d12->RecordDispatch(cmd.Get(), WarpPass::Pass0_DepthScatter, scatterGrid, c, res)) return false;
            d12->RecordScatterBarrier(cmd.Get());
            if (!d12->RecordDispatch(cmd.Get(), WarpPass::Pass1_GatherInpaintComposite, outGrid, c, res)) return false;
        } else if (mode == 2) {
            if (!d12->RecordDispatch(cmd.Get(), WarpPass::Pass2_PassthroughComposite, outGrid, c, res)) return false;
        } else {
            if (!d12->RecordDispatch(cmd.Get(), WarpPass::Pass3_FastSingleGather, outGrid, c, res)) return false;
        }
        cmd->EndQuery(qHeap.Get(), D3D12_QUERY_TYPE_TIMESTAMP, 1);
        cmd->ResolveQueryData(qHeap.Get(), D3D12_QUERY_TYPE_TIMESTAMP, 0, 2, qReadback.Get(), 0);
        if (FAILED(cmd->Close())) return false;
        ID3D12CommandList* lists[1] = {cmd.Get()};
        q->ExecuteCommandLists(1, lists);
        if (!d12->WaitForGpu()) return false;
        uint64_t* ts = nullptr;
        D3D12_RANGE rr{0, sizeof(uint64_t) * 2};
        if (SUCCEEDED(qReadback->Map(0, &rr, reinterpret_cast<void**>(&ts)))) {
            const uint64_t delta = (ts[1] >= ts[0]) ? (ts[1] - ts[0]) : 0ull;
            msOut = (static_cast<double>(delta) * 1000.0) / static_cast<double>(freq);
            D3D12_RANGE wr{0, 0};
            qReadback->Unmap(0, &wr);
        }
        return true;
    };
    auto benchMode = [&](int mode, double& avgMs) -> bool {
        double dummy = 0.0;
        for (int i = 0; i < warmup; ++i) {
            if (!runOne(mode, static_cast<uint32_t>(i), dummy)) return false;
        }
        std::vector<double> samples;
        samples.reserve(static_cast<size_t>(std::max(0, iters)));
        for (int i = 0; i < iters; ++i) {
            double ms = 0.0;
            if (!runOne(mode, static_cast<uint32_t>(warmup + i), ms)) return false;
            samples.push_back(ms);
        }
        if (samples.empty()) { avgMs = 0.0; return true; }
        std::sort(samples.begin(), samples.end());
        const size_t mid = samples.size() / 2;
        avgMs = (samples.size() % 2u == 1u) ? samples[mid]
                                           : 0.5 * (samples[mid - 1] + samples[mid]);
        return true;
    };
    return benchMode(0, outPass01Ms) && benchMode(2, outPass2Ms) && benchMode(3, outPass3Ms);
}
uint32_t FindVkMem(VkPhysicalDevice pd, uint32_t filter, VkMemoryPropertyFlags props) {
    VkPhysicalDeviceMemoryProperties mp{};
    vkGetPhysicalDeviceMemoryProperties(pd, &mp);
    for (uint32_t i = 0; i < mp.memoryTypeCount; ++i) {
        if ((filter & (1u << i)) != 0u && (mp.memoryTypes[i].propertyFlags & props) == props) {
            return i;
        }
    }
    return UINT32_MAX;
}
bool BenchVulkanResolution(warppulse::wrapper::VulkanWarpPulseBackend& gpu,
                           uint32_t w, uint32_t h, int warmup, int iters,
                           double& outPass01Ms, double& outPass2Ms, double& outPass3Ms,
                           int soakFrames) {
    using namespace warppulse::wrapper;
    VkPhysicalDevice pd = gpu.physicalDevice();
    VkDevice dev = gpu.device();
    if (pd == VK_NULL_HANDLE || dev == VK_NULL_HANDLE) return false;
    struct ImgObj {
        VkImage img = VK_NULL_HANDLE;
        VkDeviceMemory mem = VK_NULL_HANDLE;
        VkImageView view = VK_NULL_HANDLE;
    };
    auto createImg = [&](VkFormat fmt, VkImageUsageFlags usage, ImgObj& out) -> bool {
        VkImageCreateInfo ii{};
        ii.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
        ii.imageType = VK_IMAGE_TYPE_2D;
        ii.format = fmt;
        ii.extent = {w, h, 1u};
        ii.mipLevels = 1;
        ii.arrayLayers = 1;
        ii.samples = VK_SAMPLE_COUNT_1_BIT;
        ii.tiling = VK_IMAGE_TILING_OPTIMAL;
        ii.usage = usage;
        ii.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
        ii.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        if (vkCreateImage(dev, &ii, nullptr, &out.img) != VK_SUCCESS) return false;
        VkMemoryRequirements mr{};
        vkGetImageMemoryRequirements(dev, out.img, &mr);
        const uint32_t mt = FindVkMem(pd, mr.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
        if (mt == UINT32_MAX) return false;
        VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, nullptr, mr.size, mt};
        if (vkAllocateMemory(dev, &ai, nullptr, &out.mem) != VK_SUCCESS) return false;
        vkBindImageMemory(dev, out.img, out.mem, 0);
        VkImageViewCreateInfo vi{};
        vi.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
        vi.image = out.img;
        vi.viewType = VK_IMAGE_VIEW_TYPE_2D;
        vi.format = fmt;
        vi.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        return vkCreateImageView(dev, &vi, nullptr, &out.view) == VK_SUCCESS;
    };
    auto destroyImg = [&](ImgObj& o) {
        if (o.view) vkDestroyImageView(dev, o.view, nullptr);
        if (o.img) vkDestroyImage(dev, o.img, nullptr);
        if (o.mem) vkFreeMemory(dev, o.mem, nullptr);
    };
    ImgObj hudless{}, depth{}, output{};
    if (!createImg(VK_FORMAT_R32G32B32A32_SFLOAT, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, hudless) ||
        !createImg(VK_FORMAT_R32_SFLOAT, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, depth) ||
        !createImg(VK_FORMAT_R32G32B32A32_SFLOAT, VK_IMAGE_USAGE_STORAGE_BIT, output)) {
        destroyImg(hudless); destroyImg(depth); destroyImg(output);
        return false;
    }
    VkCommandPool pool = VK_NULL_HANDLE;
    VkCommandPoolCreateInfo cpci{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO, nullptr,
                                 VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT, gpu.computeQueueFamily()};
    if (vkCreateCommandPool(dev, &cpci, nullptr, &pool) != VK_SUCCESS) {
        destroyImg(hudless); destroyImg(depth); destroyImg(output);
        return false;
    }
    VkCommandBuffer cmd = VK_NULL_HANDLE;
    VkCommandBufferAllocateInfo cbai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, nullptr, pool,
                                     VK_COMMAND_BUFFER_LEVEL_PRIMARY, 1};
    vkAllocateCommandBuffers(dev, &cbai, &cmd);
    VkQueryPool qPool = VK_NULL_HANDLE;
    VkQueryPoolCreateInfo qpci{VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO, nullptr, 0, VK_QUERY_TYPE_TIMESTAMP, 2, 0};
    vkCreateQueryPool(dev, &qpci, nullptr, &qPool);
    VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO, nullptr,
                                VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT, nullptr};
    vkBeginCommandBuffer(cmd, &bi);
    auto trans = [&](VkImage img, VkImageLayout dst, VkAccessFlags dstAcc) {
        VkImageMemoryBarrier b{};
        b.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
        b.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        b.newLayout = dst;
        b.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        b.image = img;
        b.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        b.srcAccessMask = 0;
        b.dstAccessMask = dstAcc;
        vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                             0, 0, nullptr, 0, nullptr, 1, &b);
    };
    trans(hudless.img, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_ACCESS_SHADER_READ_BIT);
    trans(depth.img,   VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_ACCESS_SHADER_READ_BIT);
    trans(output.img,  VK_IMAGE_LAYOUT_GENERAL, VK_ACCESS_SHADER_WRITE_BIT);
    vkEndCommandBuffer(cmd);
    bool ok = gpu.SubmitAndWait(cmd) && gpu.EnsureScatterBuffer(w, h);
    VulkanNativeResourceBindings res{};
    res.hudlessView = hudless.view;
    res.depthView = depth.view;
    res.outputView = output.view;
    res.scatterW = w;
    res.scatterH = h;
    const auto scatterGrid = warppulse::warp_ref::ComputeScatterGrid(w, h);
    const auto outGrid = warppulse::warp_ref::ComputeOutputGrid(w, h);
    auto runOne = [&](int mode, uint32_t frameId, double& msOut) -> bool {
        const float yaw = (soakFrames > 0) ? (0.14f * std::sin(static_cast<float>(frameId) * 0.1f)) : 0.14f;
        const float pitch = (soakFrames > 0) ? (0.07f * std::cos(static_cast<float>(frameId) * 0.08f)) : 0.0f;
        const auto c = MakeConstants(w, h, yaw, pitch, 0.0f, 0.0f, frameId);
        vkResetCommandBuffer(cmd, 0);
        vkBeginCommandBuffer(cmd, &bi);
        vkCmdResetQueryPool(cmd, qPool, 0, 2);
        vkCmdWriteTimestamp(cmd, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, qPool, 0);
        if (mode == 0) {
            if (!gpu.RecordDispatch(cmd, WarpPass::Pass0_DepthScatter, scatterGrid, c, res)) return false;
            gpu.RecordScatterBarrier(cmd);
            if (!gpu.RecordDispatch(cmd, WarpPass::Pass1_GatherInpaintComposite, outGrid, c, res)) return false;
        } else if (mode == 2) {
            if (!gpu.RecordDispatch(cmd, WarpPass::Pass2_PassthroughComposite, outGrid, c, res)) return false;
        } else {
            if (!gpu.RecordDispatch(cmd, WarpPass::Pass3_FastSingleGather, outGrid, c, res)) return false;
        }
        vkCmdWriteTimestamp(cmd, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, qPool, 1);
        vkEndCommandBuffer(cmd);
        if (!gpu.SubmitAndWait(cmd)) return false;
        uint64_t ts[2]{};
        if (vkGetQueryPoolResults(dev, qPool, 0, 2, sizeof(ts), ts, sizeof(uint64_t),
                                  VK_QUERY_RESULT_64_BIT | VK_QUERY_RESULT_WAIT_BIT) == VK_SUCCESS) {
            const uint64_t delta = (ts[1] >= ts[0]) ? (ts[1] - ts[0]) : 0ull;
            msOut = (static_cast<double>(delta) * static_cast<double>(gpu.timestampPeriodNs())) / 1.0e6;
        }
        return true;
    };
    if (ok && soakFrames > 0) {
        for (int f = 0; f < soakFrames && ok; ++f) {
            double ms = 0.0;
            ok = runOne(0, static_cast<uint32_t>(f), ms);
        }
        ok = ok && !gpu.deviceLost();
    } else if (ok) {
        auto benchMode = [&](int mode, double& avgMs) -> bool {
            double dummy = 0.0;
            for (int i = 0; i < warmup; ++i) {
                if (!runOne(mode, static_cast<uint32_t>(i), dummy)) return false;
            }
            std::vector<double> samples;
            samples.reserve(static_cast<size_t>(std::max(0, iters)));
            for (int i = 0; i < iters; ++i) {
                double ms = 0.0;
                if (!runOne(mode, static_cast<uint32_t>(warmup + i), ms)) return false;
                samples.push_back(ms);
            }
            if (samples.empty()) { avgMs = 0.0; return true; }
            std::sort(samples.begin(), samples.end());
            const size_t mid = samples.size() / 2;
            avgMs = (samples.size() % 2u == 1u) ? samples[mid]
                                                 : 0.5 * (samples[mid - 1] + samples[mid]);
            return true;
        };
        ok = benchMode(0, outPass01Ms) && benchMode(2, outPass2Ms) && benchMode(3, outPass3Ms);
    }
    vkDestroyQueryPool(dev, qPool, nullptr);
    vkDestroyCommandPool(dev, pool, nullptr);
    destroyImg(hudless);
    destroyImg(depth);
    destroyImg(output);
    return ok;
}
}
struct BenchResult {
    std::string label;
    uint32_t    w = 0u;
    uint32_t    h = 0u;
    std::string api;
    std::string adapter;
    bool        rdna4 = false;
    std::string arch = "Unknown";
    uint32_t    waveSize = 0u;
    std::string shaderVariant = "generic";
    double      pass01Ms = 0.0;
    double      pass2Ms  = 0.0;
    double      pass3Ms  = 0.0;
};
static std::string JsonEscape(const std::string& s) {
    std::string out;
    out.reserve(s.size());
    for (char c : s) {
        if (c == '\\' || c == '"') { out.push_back('\\'); out.push_back(c); }
        else if (c == '\n') { out += "\\n"; }
        else if (c == '\r') { out += "\\r"; }
        else if (c == '\t') { out += "\\t"; }
        else out.push_back(c);
    }
    return out;
}
static std::string CsvEscape(const std::string& s) {
    std::string out;
    out.reserve(s.size());
    for (char c : s) {
        if (c == '"') { out += "\"\""; }
        else out.push_back(c);
    }
    return out;
}
static bool EnsureParentDir(const std::string& path) {
    const std::filesystem::path p(path);
    if (p.has_parent_path() && !p.parent_path().empty()) {
        std::error_code ec;
        std::filesystem::create_directories(p.parent_path(), ec);
        if (ec) {
            std::printf("  ERROR creating parent directory for '%s': %s\n",
                        path.c_str(), ec.message().c_str());
            return false;
        }
    }
    return true;
}
static void PrintErrnoDiagnostic(const char* kind, const std::string& path, int err) {
    char buf[256] = {};
    strerror_s(buf, sizeof(buf), err);
    std::printf("  ERROR writing %s '%s': errno=%d (%s)\n", kind, path.c_str(), err, buf);
}
void PrintBenchUsage(const char* prog) {
    std::printf("Usage: %s [options]\n", prog);
    std::printf("  --help, -h        Show this help and exit (no GPU init)\n");
    std::printf("  --json <path>     Write benchmark results as JSON (schema 2)\n");
    std::printf("  --csv <path>      Write benchmark results as CSV\n");
    std::printf("  --warmup N        Warmup iterations per resolution (default 3)\n");
    std::printf("  --iterations N    Timed iterations per resolution (default 20)\n");
    std::printf("  --stack           Add 3 live EvaluateFeature (host stack) rows at 16x16\n");
}
// --stack: live host EvaluateFeature cost (WarpPulseRuntimeAdapter over a real
// GPU backend, CPU bindings) at 16x16. NOT LoadLibrary 3-DLL cost (that is
// dist_consumer --stack); measures Init/CreateFeature/EvaluateFeature wall time.
struct StackParamEntry { std::string key; int32_t i32 = 0; void* ptr = nullptr; int kind = 0; };
struct StackParams final : warppulse::wp::WPParameter {
    std::vector<StackParamEntry> entries;
    void setI32(const char* n, int32_t v) { entries.push_back({n, v, nullptr, 1}); }
    void setPtr(const char* n, void* v) { entries.push_back({n, 0, v, 4}); }
    int GetByName(const char* name, void* out) override {
        for (auto& e : entries) if (e.key == name) {
            if (e.kind == 1) { *static_cast<int32_t*>(out) = e.i32; return 1; }
            if (e.kind == 4) { *static_cast<void**>(out) = e.ptr; return 1; }
        }
        return 0;
    }
};
static double MedianOf(std::vector<double> v) {
    if (v.empty()) return 0.0;
    std::sort(v.begin(), v.end());
    return (v.size() % 2) ? v[v.size() / 2] : 0.5 * (v[v.size() / 2 - 1] + v[v.size() / 2]);
}
static bool StackBench(warppulse::wrapper::IWarpPulseGpuBackend& gpu, int iters,
                       double& out01, double& out2, double& out3) {
    using namespace warppulse::wrapper;
    using namespace warppulse::warp_ref;
    WarpPulseRuntimeAdapter adapter(gpu);
    constexpr uint32_t W = 16u, H = 16u;
    Image2D<Float4> bb(W, H, Float4{0.9f, 0.1f, 0.2f, 1.0f});
    Image2D<Float4> hud(W, H, Float4{0.15f, 0.25f, 0.35f, 0.8f});
    Image2D<Float4> ui(W, H, Float4{});
    Image2D<float> depth(W, H, 0.5f);
    Image2D<uint8_t> mask(W, H, 0u);
    Image2D<ScatterEntry> scatter(W, H);
    Image2D<Float4> out(W, H);
    WarpPulseResourceBindings res{&bb, &hud, &ui, &depth, &mask, &scatter, &out};
    uint64_t dHud = 1, dDepth = 2, dOut = 3, dUi = 4, dMask = 5;
    float idMat[16]{}, persp[16]{}, yaw1[16]{}, yaw10[16]{};
    SetIdentity(idMat);
    std::memset(persp, 0, sizeof(persp));
    persp[0] = 1.0f; persp[5] = 1.0f; persp[10] = 100.0f / 99.9f; persp[11] = 1.0f; persp[14] = -10.0f / 99.9f;
    MakeYawPitch(0.01745329f, 0.0f, 0.0f, 0.0f, yaw1);
    MakeYawPitch(0.1745329f, 0.0f, 0.0f, 0.0f, yaw10);
    StackParams p;
    p.setI32("WarpPulse.Output.Width", (int32_t)W); p.setI32("WarpPulse.Output.Height", (int32_t)H);
    p.setPtr("HudlessColor", &dHud); p.setPtr("Depth", &dDepth); p.setPtr("Output", &dOut);
    p.setPtr("UIColorAlpha", &dUi); p.setPtr("NoWarpMask", &dMask);
    p.setPtr("WarpPulse.WorldToViewMatrix", idMat); p.setPtr("WarpPulse.ViewToClipMatrix", persp);
    p.setPtr("WarpPulse.PrevRenderedViewToClipMatrix", persp); p.setPtr("WarpPulse.PrevRenderedWorldToViewMatrix", idMat);
    p.setI32("WarpPulse.DepthInverted", 1);
    if (adapter.Init(0u) != 1u) return false;
    warppulse::wp::FeatureHandle h = nullptr;
    if (adapter.CreateFeature(15u, &p, &h) != 1u) return false;
    const auto* key = static_cast<const warppulse::wp::FeatureRegistryKey*>(h);
    auto timeMode = [&](float* w2v, int rendered, int warmup) {
        std::vector<double> samples;
        for (int i = 0; i < warmup + iters; ++i) {
            p.entries.clear();
            p.setI32("WarpPulse.Output.Width", (int32_t)W); p.setI32("WarpPulse.Output.Height", (int32_t)H);
            p.setPtr("HudlessColor", &dHud); p.setPtr("Depth", &dDepth); p.setPtr("Output", &dOut);
            p.setPtr("UIColorAlpha", &dUi); p.setPtr("NoWarpMask", &dMask);
            p.setPtr("WarpPulse.WorldToViewMatrix", w2v); p.setPtr("WarpPulse.ViewToClipMatrix", persp);
            p.setPtr("WarpPulse.PrevRenderedViewToClipMatrix", persp); p.setPtr("WarpPulse.PrevRenderedWorldToViewMatrix", idMat);
            p.setI32("WarpPulse.DepthInverted", 1); p.setI32("WarpPulse.IsRenderedFrame", rendered);
            const auto t0 = std::chrono::steady_clock::now();
            const uint32_t rc = adapter.EvaluateFeature(nullptr, key, &p, res);
            const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
            if (rc != 1u) return -1.0;
            if (i >= warmup) samples.push_back(ms);
        }
        return MedianOf(samples);
    };
    out2 = timeMode(idMat, 1, 3);
    out3 = timeMode(yaw1, 0, 3);
    out01 = timeMode(yaw10, 0, 3);
    adapter.ReleaseFeature(key);
    adapter.Shutdown();
    return out01 >= 0.0 && out2 >= 0.0 && out3 >= 0.0;
}
int main(int argc, char** argv) {
    std::string jsonPath;
    std::string csvPath;
    int warmupIters = 3;
    int timedIters = 20;
    bool stackMode = false;
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--help") == 0 || std::strcmp(argv[i], "-h") == 0) {
            PrintBenchUsage(argv[0]);
            return 0;
        } else if (std::strcmp(argv[i], "--json") == 0 || std::strcmp(argv[i], "--csv") == 0) {
            if (i + 1 >= argc) {
                std::fprintf(stderr, "error: %s requires a value\n", argv[i]);
                PrintBenchUsage(argv[0]);
                return 2;
            }
            if (std::strcmp(argv[i], "--json") == 0) jsonPath = argv[++i];
            else csvPath = argv[++i];
        } else if (std::strcmp(argv[i], "--stack") == 0) {
            stackMode = true;
        } else if (std::strcmp(argv[i], "--warmup") == 0 || std::strcmp(argv[i], "--iterations") == 0) {
            if (i + 1 >= argc) {
                std::fprintf(stderr, "error: %s requires a value\n", argv[i]);
                PrintBenchUsage(argv[0]);
                return 2;
            }
            const int v = std::atoi(argv[++i]);
            if (v < 0 || v > 1000) {
                std::fprintf(stderr, "error: %s must be 0..1000\n", argv[i - 1]);
                return 2;
            }
            if (std::strcmp(argv[i - 1], "--warmup") == 0) warmupIters = v;
            else timedIters = v;
        } else {
            std::fprintf(stderr, "error: unknown argument '%s'\n", argv[i]);
            PrintBenchUsage(argv[0]);
            return 2;
        }
    }
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    std::printf("================================================================\n");
    std::printf("gpu_bench_tests — Release-9 RDNA 4 1080p/1440p bench & 100f soak\n");
    std::printf("================================================================\n");
    warppulse::wrapper::D3D12WarpPulseBackend d3dGpu(WARPPULSE_SHADER_DIR);
    CHECK(d3dGpu.isAvailable(), "D3D12 backend available");
    warppulse::wrapper::D3D11On12WarpPulseBackend d3d11Gpu(WARPPULSE_SHADER_DIR);
    CHECK(d3d11Gpu.isAvailable(), "D3D11-on-12 backend available");
    warppulse::wrapper::VulkanWarpPulseBackend vkGpu(WARPPULSE_SHADER_DIR);
    CHECK(vkGpu.isAvailable(), "Vulkan 1.3 backend available");
    if (!d3dGpu.isAvailable() || !d3d11Gpu.isAvailable() || !vkGpu.isAvailable()) {
        return 1;
    }
    std::printf("  Adapter: D3D12    = %s (RDNA4=%s)\n", d3dGpu.adapterName().c_str(), d3dGpu.isRdna4() ? "true" : "false");
    std::printf("  Adapter: D3D11on12= %s (RDNA4=%s)\n", d3d11Gpu.adapterName().c_str(), d3d11Gpu.isRdna4() ? "true" : "false");
    std::printf("  Adapter: Vulkan   = %s (RDNA4=%s)\n", vkGpu.adapterName().c_str(), vkGpu.isRdna4() ? "true" : "false");
    const struct { uint32_t w, h; const char* label; } kRes[] = {
        {1920u, 1080u, "1080p"},
        {2560u, 1440u, "1440p"},
        {3840u, 2160u, "4K"},
    };
    std::vector<BenchResult> results;
    for (const auto& r : kRes) {
        double d01 = 0.0, d2 = 0.0, d3 = 0.0;
        double i01 = 0.0, i2 = 0.0, i3 = 0.0;
        double v01 = 0.0, v2 = 0.0, v3 = 0.0;
        const bool dOk = BenchD3D12Resolution(d3dGpu, r.w, r.h, warmupIters, timedIters, d01, d2, d3, 0);
        const bool iOk = BenchD3D11On12Resolution(d3d11Gpu, r.w, r.h, warmupIters, timedIters, i01, i2, i3);
        const bool vOk = BenchVulkanResolution(vkGpu, r.w, r.h, warmupIters, timedIters, v01, v2, v3, 0);
        std::printf("  BENCH %s D3D12:     Pass0+1=%.3f ms  Pass2=%.3f ms  Pass3=%.3f ms\n", r.label, d01, d2, d3);
        std::printf("  BENCH %s D3D11On12: Pass0+1=%.3f ms  Pass2=%.3f ms  Pass3=%.3f ms\n", r.label, i01, i2, i3);
        std::printf("  BENCH %s Vulkan:    Pass0+1=%.3f ms  Pass2=%.3f ms  Pass3=%.3f ms\n", r.label, v01, v2, v3);
        results.push_back({r.label, r.w, r.h, "D3D12", d3dGpu.adapterName(), d3dGpu.isRdna4(), d3dGpu.archName(), waveSizeFor(d3dGpu.arch()), shaderVariantFor(d3dGpu.arch()), d01, d2, d3});
        results.push_back({r.label, r.w, r.h, "D3D11On12", d3d11Gpu.adapterName(), d3d11Gpu.isRdna4(), d3d11Gpu.archName(), waveSizeFor(d3d11Gpu.arch()), shaderVariantFor(d3d11Gpu.arch()), i01, i2, i3});
        results.push_back({r.label, r.w, r.h, "Vulkan", vkGpu.adapterName(), vkGpu.isRdna4(), vkGpu.archName(), waveSizeFor(vkGpu.arch()), shaderVariantFor(vkGpu.arch()), v01, v2, v3});
        CHECK(dOk && d01 >= 0.0 && d01 < 500.0 && d2 >= 0.0 && d3 >= 0.0, "D3D12 native bench succeeded");
        CHECK(iOk && i01 >= 0.0 && i01 < 500.0 && i2 >= 0.0 && i3 >= 0.0, "D3D11-on-12 interop bench succeeded");
        CHECK(vOk && v01 >= 0.0 && v01 < 500.0 && v2 >= 0.0 && v3 >= 0.0, "Vulkan native bench succeeded");
    }
    double dummy0 = 0.0, dummy1 = 0.0, dummy2 = 0.0;
    const bool d3dSoakOk = BenchD3D12Resolution(d3dGpu, 1920u, 1080u, 0, 0, dummy0, dummy1, dummy2, 100);
    const bool vkSoakOk  = BenchVulkanResolution(vkGpu, 1920u, 1080u, 0, 0, dummy0, dummy1, dummy2, 100);
    CHECK(d3dSoakOk, "D3D12 100-frame 1080p soak test passed (0 device removals)");
    CHECK(vkSoakOk, "Vulkan 100-frame 1080p soak test passed (0 device lost)");
    const struct { uint32_t w, h; const char* label; } kResizeSeq[] = {
        {1920u, 1080u, "1080p"},
        {2560u, 1440u, "1440p"},
        {3840u, 2160u, "4K"},
        {1280u, 720u,  "720p"},
        {1920u, 1080u, "1080p"},
    };
    bool resizeD3dOk = true;
    bool resizeVkOk = true;
    for (const auto& step : kResizeSeq) {
        resizeD3dOk = resizeD3dOk && BenchD3D12Resolution(d3dGpu, step.w, step.h, 0, 0, dummy0, dummy1, dummy2, 5);
        resizeVkOk  = resizeVkOk  && BenchVulkanResolution(vkGpu, step.w, step.h, 0, 0, dummy0, dummy1, dummy2, 5);
    }
    CHECK(resizeD3dOk, "D3D12 dynamic resize sequence (1080p->1440p->4K->720p->1080p) passed");
    CHECK(resizeVkOk,  "Vulkan dynamic resize sequence (1080p->1440p->4K->720p->1080p) passed");
    if (stackMode) {
        double s01 = 0.0, s2 = 0.0, s3 = 0.0;
        const bool sd = StackBench(d3dGpu, timedIters, s01, s2, s3);
        std::printf("  BENCH 16x16-stack D3D12:     Pass0+1=%.4f ms  Pass2=%.4f ms  Pass3=%.4f ms\n", s01, s2, s3);
        results.push_back({"16x16-stack", 16u, 16u, "Stack-D3D12", d3dGpu.adapterName(), d3dGpu.isRdna4(), d3dGpu.archName(), waveSizeFor(d3dGpu.arch()), shaderVariantFor(d3dGpu.arch()), s01, s2, s3});
        CHECK(sd, "Stack D3D12 live EvaluateFeature bench succeeded");
        const bool si = StackBench(d3d11Gpu, timedIters, s01, s2, s3);
        std::printf("  BENCH 16x16-stack D3D11On12: Pass0+1=%.4f ms  Pass2=%.4f ms  Pass3=%.4f ms\n", s01, s2, s3);
        results.push_back({"16x16-stack", 16u, 16u, "Stack-D3D11On12", d3d11Gpu.adapterName(), d3d11Gpu.isRdna4(), d3d11Gpu.archName(), waveSizeFor(d3d11Gpu.arch()), shaderVariantFor(d3d11Gpu.arch()), s01, s2, s3});
        CHECK(si, "Stack D3D11On12 live EvaluateFeature bench succeeded");
        const bool sv = StackBench(vkGpu, timedIters, s01, s2, s3);
        std::printf("  BENCH 16x16-stack Vulkan:    Pass0+1=%.4f ms  Pass2=%.4f ms  Pass3=%.4f ms\n", s01, s2, s3);
        results.push_back({"16x16-stack", 16u, 16u, "Stack-Vulkan", vkGpu.adapterName(), vkGpu.isRdna4(), vkGpu.archName(), waveSizeFor(vkGpu.arch()), shaderVariantFor(vkGpu.arch()), s01, s2, s3});
        CHECK(sv, "Stack Vulkan live EvaluateFeature bench succeeded");
    }
    CHECK(d3dGpu.debugErrorCount() == 0u, "D3D12 debug layer reported 0 errors in gpu_bench_tests");
    CHECK(d3d11Gpu.debugErrorCount() == 0u && !d3d11Gpu.deviceRemoved(),
          "D3D11-on-12 reported 0 debug errors and no device removal");
    CHECK(!d3dGpu.deviceRemoved() && !vkGpu.deviceLost(),
          "Neither D3D12 nor Vulkan suffered device removal / TDR");
    if (!jsonPath.empty()) {
        bool jOk = EnsureParentDir(jsonPath);
        if (jOk) {
            errno = 0;
            std::ofstream jf(jsonPath, std::ios::out | std::ios::trunc);
            jOk = jf.is_open();
            if (!jOk) {
                PrintErrnoDiagnostic("JSON", jsonPath, errno);
            } else {
                jf << std::fixed << std::setprecision(4);
                jf << "{\n";
                jf << "  \"schema\": 3,\n";
                jf << "  \"arch\": \"" << d3dGpu.archName() << "\",\n";
                jf << "  \"wave_size\": " << waveSizeFor(d3dGpu.arch()) << ",\n";
                jf << "  \"shader_variant\": \"" << shaderVariantFor(d3dGpu.arch()) << "\",\n";
                jf << "  \"warmup\": " << warmupIters << ",\n";
                jf << "  \"iterations\": " << timedIters << ",\n";
                jf << "  \"d3d12_adapter\": \"" << JsonEscape(d3dGpu.adapterName()) << "\",\n";
                jf << "  \"d3d12_rdna4\": " << (d3dGpu.isRdna4() ? "true" : "false") << ",\n";
                jf << "  \"d3d11_adapter\": \"" << JsonEscape(d3d11Gpu.adapterName()) << "\",\n";
                jf << "  \"d3d11_rdna4\": " << (d3d11Gpu.isRdna4() ? "true" : "false") << ",\n";
                jf << "  \"vulkan_adapter\": \"" << JsonEscape(vkGpu.adapterName()) << "\",\n";
                jf << "  \"vulkan_rdna4\": " << (vkGpu.isRdna4() ? "true" : "false") << ",\n";
                jf << "  \"soak_100f_ok\": " << ((d3dSoakOk && vkSoakOk) ? "true" : "false") << ",\n";
                jf << "  \"resize_ok\": " << ((resizeD3dOk && resizeVkOk) ? "true" : "false") << ",\n";
                jf << "  \"checks\": " << g_checks << ",\n";
                jf << "  \"failures\": " << g_failures << ",\n";
                jf << "  \"benchmarks\": [\n";
                for (size_t i = 0; i < results.size(); ++i) {
                    const auto& b = results[i];
                    jf << "    {\"resolution\": \"" << b.label << "\", \"width\": " << b.w
                       << ", \"height\": " << b.h << ", \"api\": \"" << b.api
                       << "\", \"adapter\": \"" << JsonEscape(b.adapter)
                       << "\", \"rdna4\": " << (b.rdna4 ? "true" : "false") << ", \"arch\": \"" << b.arch << "\", \"wave_size\": " << b.waveSize << ", \"shader_variant\": \"" << b.shaderVariant << "\""
                       << ", \"pass01_ms\": " << b.pass01Ms
                       << ", \"pass2_ms\": " << b.pass2Ms
                       << ", \"pass3_ms\": " << b.pass3Ms << "}"
                       << (i + 1 < results.size() ? "," : "") << "\n";
                }
                jf << "  ]\n}\n";
                jf.flush();
                const bool writeOk = !jf.fail();
                jf.close();
                jOk = writeOk && !jf.fail();
                if (!jOk) {
                    PrintErrnoDiagnostic("JSON", jsonPath, errno);
                }
            }
        }
        CHECK(jOk, "Wrote benchmark JSON output");
    }
    if (!csvPath.empty()) {
        bool cOk = EnsureParentDir(csvPath);
        if (cOk) {
            errno = 0;
            std::ofstream cf(csvPath, std::ios::out | std::ios::trunc);
            cOk = cf.is_open();
            if (!cOk) {
                PrintErrnoDiagnostic("CSV", csvPath, errno);
            } else {
                cf << std::fixed << std::setprecision(4);
                cf << "resolution,width,height,api,adapter,rdna4,arch,wave_size,shader_variant,pass01_ms,pass2_ms,pass3_ms\n";
                for (const auto& b : results) {
                    cf << b.label << ',' << b.w << ',' << b.h << ',' << b.api << ",\""
                       << CsvEscape(b.adapter) << "\"," << (b.rdna4 ? "true" : "false") << ',' << b.arch << ',' << b.waveSize << ',' << b.shaderVariant << ','
                       << b.pass01Ms << ',' << b.pass2Ms << ',' << b.pass3Ms << '\n';
                }
                cf.flush();
                const bool writeOk = !cf.fail();
                cf.close();
                cOk = writeOk && !cf.fail();
                if (!cOk) {
                    PrintErrnoDiagnostic("CSV", csvPath, errno);
                }
            }
        }
        CHECK(cOk, "Wrote benchmark CSV output");
    }
    std::printf("\n================================================================\n");
    std::printf("%d checks, %d failures\n", g_checks, g_failures);
    std::printf("%s\n", g_failures == 0 ? "ALL TESTS PASSED" : "FAILURES PRESENT");
    std::printf("================================================================\n");
    return g_failures == 0 ? 0 : 1;
}
