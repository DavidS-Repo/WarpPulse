#pragma once
#include <cstdint>
#include <vector>
#include "warppulse_gpu_constants.h"
#if __has_include("warppulse_warp_ref.h")
#include "warppulse_warp_ref.h"
#endif
namespace warppulse::wrapper {
enum class WarpPass : uint32_t {
 Pass0_DepthScatter = 0,
 Pass1_GatherInpaintComposite = 1,
 Pass2_PassthroughComposite = 2,
 Pass3_FastSingleGather = 3,
};
struct WarpPulseBindingTable {
 WarpPass pass;
 const char* hlslFile;
 const char* entryPoint;
 uint32_t cbvRegisterB0;
 uint32_t srvMask;
 uint32_t uavMask;
};
inline constexpr WarpPulseBindingTable kPassBindings[4] = {
 { WarpPass::Pass0_DepthScatter, "pass0_depth_scatter.hlsl", "main", 0u, (1u << 3) | (1u << 4) | (1u << 5) | (1u << 6), (1u << 0) },
 { WarpPass::Pass1_GatherInpaintComposite, "pass1_gather_inpaint_composite.hlsl","main", 0u, (1u << 0) | (1u << 1) | (1u << 2), (1u << 0) | (1u << 1) },
 { WarpPass::Pass2_PassthroughComposite, "pass2_passthrough_composite.hlsl", "main", 0u, (1u << 0) | (1u << 1) | (1u << 2), (1u << 1) },
 { WarpPass::Pass3_FastSingleGather, "pass3_fast_single_gather.hlsl", "main", 0u, (1u << 0) | (1u << 1) | (1u << 2) | (1u << 3) | (1u << 4) | (1u << 5) | (1u << 6), (1u << 1) },
};
#if __has_include("warppulse_warp_ref.h")
struct WarpPulseResourceBindings {
 const warp_ref::Image2D<warp_ref::Float4>* backbuffer = nullptr;
 const warp_ref::Image2D<warp_ref::Float4>* hudless = nullptr;
 const warp_ref::Image2D<warp_ref::Float4>* ui = nullptr;
 const warp_ref::Image2D<float>* depth = nullptr;
 const warp_ref::Image2D<uint8_t>* noWarpMask = nullptr;
 warp_ref::Image2D<warp_ref::ScatterEntry>* scatterBuf = nullptr;
 warp_ref::Image2D<warp_ref::Float4>* output = nullptr;
 const warp_ref::Image2D<warp_ref::Float2>* motionVectors = nullptr;
 const WarpPulseMatrixBufferGpu* matrixBuffer = nullptr;
};
struct RecordedCommand {
 enum class Kind : uint32_t { Dispatch, ScatterBarrier };
 Kind kind = Kind::Dispatch;
 WarpPass pass = WarpPass::Pass2_PassthroughComposite;
 warp_ref::Grid2D grid{};
 WarpPulseGpuConstants constants{};
};
class IWarpPulseGpuBackend {
public:
 virtual ~IWarpPulseGpuBackend() = default;
 virtual void Dispatch(WarpPass pass,
 warp_ref::Grid2D grid,
 const WarpPulseGpuConstants& constants,
 const WarpPulseResourceBindings& resources) = 0;
 virtual void ScatterBarrier() = 0;
};
class CpuRefWarpPulseBackend final : public IWarpPulseGpuBackend {
public:
 void Dispatch(WarpPass pass,
 warp_ref::Grid2D ,
 const WarpPulseGpuConstants& c,
 const WarpPulseResourceBindings& res) override {
 warp_ref::PassOptions opts{};
 opts.outputSubrect = warp_ref::Subrect2D::FromArray(c.outputSubrect);
 opts.backbufferSubrect = warp_ref::Subrect2D::FromArray(c.backbufferSubrect);
 opts.hudlessSubrect = warp_ref::Subrect2D::FromArray(c.hudlessSubrect);
 opts.uiSubrect = warp_ref::Subrect2D::FromArray(c.uiSubrect);
 opts.depthSubrect = warp_ref::Subrect2D::FromArray(c.depthSubrect);
 opts.mvSubrect = warp_ref::Subrect2D::FromArray(c.mvSubrect);
 opts.noWarpSubrect = warp_ref::Subrect2D::FromArray(c.noWarpSubrect);
 opts.depthInverted = (c.boolFlags[0] != 0u);
 opts.backbufferFlag = (c.boolFlags[1] != 0u);
 opts.premultipliedUiAlpha = (c.boolFlags[3] != 0u);
 opts.hasMotionVectors = (c.extentPad[2] != 0u && res.motionVectors != nullptr);
 opts.seed = c.seedRadiusFrame[0];
 float r = 4.0f;
 std::memcpy(&r, &c.seedRadiusFrame[1], sizeof(r));
 opts.radiusR = (r > 0.0f) ? r : 4.0f;
 const bool useMatBuf = (c.extentPad[3] != 0u && res.matrixBuffer != nullptr);
 const float* matA = useMatBuf ? res.matrixBuffer->camRelMatrixA : c.camRelMatrixA;
 const float* matB = useMatBuf ? res.matrixBuffer->camRelMatrixB : c.camRelMatrixB;
 switch (pass) {
 case WarpPass::Pass0_DepthScatter:
 if (res.depth != nullptr && res.scatterBuf != nullptr) {
 warp_ref::RunPass0_DepthScatter(*res.depth, matB, opts, *res.scatterBuf, res.motionVectors);
 }
 break;
 case WarpPass::Pass1_GatherInpaintComposite:
 if (res.hudless != nullptr && res.scatterBuf != nullptr && res.output != nullptr) {
 warp_ref::RunPass1_FullGatherInpaintComposite(
 *res.hudless, *res.scatterBuf, res.noWarpMask, res.ui, res.backbuffer, opts, *res.output);
 }
 break;
 case WarpPass::Pass2_PassthroughComposite:
 if (res.hudless != nullptr && res.output != nullptr) {
 warp_ref::RunPass2_PassthroughComposite(
 *res.hudless, res.ui, res.backbuffer, opts, *res.output);
 }
 break;
 case WarpPass::Pass3_FastSingleGather:
 if (res.hudless != nullptr && res.depth != nullptr && res.output != nullptr) {
 warp_ref::RunPass3_FastSingleGatherWarp(
 *res.hudless, *res.depth, res.noWarpMask, res.ui, res.backbuffer,
 matA, opts, *res.output, res.motionVectors);
 }
 break;
 }
 }
 void ScatterBarrier() override {}
};
class CommandRecorderBackendStub : public IWarpPulseGpuBackend {
public:
 explicit CommandRecorderBackendStub(const char* apiName) : apiName_(apiName) {}
 const char* apiName() const noexcept { return apiName_; }
 const std::vector<RecordedCommand>& commands() const noexcept { return commands_; }
 void clear() { commands_.clear(); }
 void Dispatch(WarpPass pass,
 warp_ref::Grid2D grid,
 const WarpPulseGpuConstants& constants,
 const WarpPulseResourceBindings& ) override {
 commands_.push_back(RecordedCommand{RecordedCommand::Kind::Dispatch, pass, grid, constants});
 }
 void ScatterBarrier() override {
 commands_.push_back(RecordedCommand{RecordedCommand::Kind::ScatterBarrier,
 WarpPass::Pass0_DepthScatter, {}, {}});
 }
private:
 const char* apiName_;
 std::vector<RecordedCommand> commands_;
};
class D3D12CommandRecorderStub final : public CommandRecorderBackendStub {
public:
 D3D12CommandRecorderStub() : CommandRecorderBackendStub("D3D12") {}
};
class VulkanCommandRecorderStub final : public CommandRecorderBackendStub {
public:
 VulkanCommandRecorderStub() : CommandRecorderBackendStub("Vulkan") {}
};
#endif
}
