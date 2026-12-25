#pragma once
#include <cstddef>
#include <cstdint>
#include <cstring>
#if __has_include("warppulse_types.h")
#include "warppulse_types.h"
#endif
namespace warppulse::wrapper {
struct alignas(16) WarpPulseGpuConstants {
 uint32_t outAndDepthDim[4];
 int32_t outputSubrect[4];
 int32_t backbufferSubrect[4];
 int32_t hudlessSubrect[4];
 int32_t uiSubrect[4];
 int32_t depthSubrect[4];
 int32_t mvSubrect[4];
 int32_t noWarpSubrect[4];
 uint32_t seedRadiusFrame[4];
 float jitterAndFlags[4];
 uint32_t boolFlags[4];
 uint32_t extentPad[4];
 float camRelMatrixA[16];
 float camRelMatrixB[16];
};
static_assert(sizeof(WarpPulseGpuConstants) == 0x140u, "WarpPulseGpuConstants must be 320 bytes");
static_assert(offsetof(WarpPulseGpuConstants, outAndDepthDim) == 0x000u);
static_assert(offsetof(WarpPulseGpuConstants, outputSubrect) == 0x010u);
static_assert(offsetof(WarpPulseGpuConstants, seedRadiusFrame) == 0x080u);
static_assert(offsetof(WarpPulseGpuConstants, jitterAndFlags) == 0x090u);
static_assert(offsetof(WarpPulseGpuConstants, boolFlags) == 0x0A0u);
static_assert(offsetof(WarpPulseGpuConstants, camRelMatrixA) == 0x0C0u);
static_assert(offsetof(WarpPulseGpuConstants, camRelMatrixB) == 0x100u);
struct alignas(16) WarpPulseMatrixBufferGpu {
 float camRelMatrixA[16];
 float camRelMatrixB[16];
};
static_assert(sizeof(WarpPulseMatrixBufferGpu) == 128u, "WarpPulseMatrixBufferGpu must be 128 bytes");
#if __has_include("warppulse_types.h")
inline WarpPulseGpuConstants PackKernelParamsToGpuConstants(
 const warppulse::wp::WarpPulseKernelParamsBlock& blk,
 bool hasNoWarpMask = false,
 bool hasMotionVectors = false,
 bool useMatrixBuffer = false) noexcept {
 WarpPulseGpuConstants out{};
 out.outAndDepthDim[0] = blk.outDimA;
 out.outAndDepthDim[1] = blk.outDimB;
 out.outAndDepthDim[2] = blk.depthDimDup[0];
 out.outAndDepthDim[3] = blk.depthDimDup[1];
 std::memcpy(out.outputSubrect, blk.outputSubrect, sizeof(out.outputSubrect));
 std::memcpy(out.backbufferSubrect, blk.backbufferSubrect, sizeof(out.backbufferSubrect));
 std::memcpy(out.hudlessSubrect, blk.hudlessSubrect, sizeof(out.hudlessSubrect));
 std::memcpy(out.uiSubrect, blk.uiSubrect, sizeof(out.uiSubrect));
 std::memcpy(out.depthSubrect, blk.depthSubrect, sizeof(out.depthSubrect));
 std::memcpy(out.mvSubrect, blk.mvSubrect, sizeof(out.mvSubrect));
 std::memcpy(out.noWarpSubrect, blk.noWarpSubrect, sizeof(out.noWarpSubrect));
 uint32_t radiusBits = 0u;
 std::memcpy(&radiusBits, &blk.radiusR, sizeof(radiusBits));
 out.seedRadiusFrame[0] = blk.seed;
 out.seedRadiusFrame[1] = radiusBits;
 out.seedRadiusFrame[2] = blk.frameId;
 out.seedRadiusFrame[3] = blk.watchdogField;
 float promoFloat = 0.0f;
 std::memcpy(&promoFloat, &blk.promotionFlag, sizeof(promoFloat));
 out.jitterAndFlags[0] = blk.jitterX;
 out.jitterAndFlags[1] = blk.jitterY;
 out.jitterAndFlags[2] = promoFloat;
 out.jitterAndFlags[3] = 0.0f;
 out.boolFlags[0] = blk.flag3D0 ? 1u : 0u;
 out.boolFlags[1] = blk.backbufferFlag ? 1u : 0u;
 out.boolFlags[2] = hasNoWarpMask ? 1u : 0u;
 out.boolFlags[3] = (blk.flag3E6 != 0u) ? 1u : 0u;
 out.extentPad[0] = blk.outDimA;
 out.extentPad[1] = blk.outDimB;
 out.extentPad[2] = hasMotionVectors ? 1u : 0u;
 out.extentPad[3] = useMatrixBuffer ? 1u : 0u;
 std::memcpy(out.camRelMatrixA, blk.camRelMatrixA, sizeof(out.camRelMatrixA));
 std::memcpy(out.camRelMatrixB, blk.camRelMatrixB, sizeof(out.camRelMatrixB));
 return out;
}
#endif
}
