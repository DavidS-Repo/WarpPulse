#pragma once
#include <algorithm>
#include <cstdlib>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <vector>
#include "warppulse_types.h"
namespace warppulse::warp_ref {
struct Float2 {
 float x = 0.0f;
 float y = 0.0f;
};
struct Float4 {
 float r = 0.0f;
 float g = 0.0f;
 float b = 0.0f;
 float a = 1.0f;
};
struct Grid2D {
 uint32_t x = 0;
 uint32_t y = 0;
};
struct Subrect2D {
 int32_t x = 0;
 int32_t y = 0;
 int32_t w = 0;
 int32_t h = 0;
 static constexpr Subrect2D FromArray(const int32_t a[4]) noexcept {
 return Subrect2D{a[0], a[1], a[2], a[3]};
 }
 static constexpr Subrect2D Full(uint32_t imgW, uint32_t imgH) noexcept {
 return Subrect2D{0, 0, static_cast<int32_t>(imgW), static_cast<int32_t>(imgH)};
 }
 constexpr bool empty() const noexcept { return w <= 0 || h <= 0; }
};
inline void ClampToSubrect(int32_t localX, int32_t localY,
 const Subrect2D& sr, uint32_t imgW, uint32_t imgH,
 uint32_t& outX, uint32_t& outY) noexcept {
 const int32_t baseW = sr.empty() ? static_cast<int32_t>(imgW) : sr.w;
 const int32_t baseH = sr.empty() ? static_cast<int32_t>(imgH) : sr.h;
 const int32_t baseX = sr.empty() ? 0 : sr.x;
 const int32_t baseY = sr.empty() ? 0 : sr.y;
 const int32_t maxLocalX = std::max(baseW - 1, 0);
 const int32_t maxLocalY = std::max(baseH - 1, 0);
 const int32_t cx = std::clamp(localX, 0, maxLocalX) + baseX;
 const int32_t cy = std::clamp(localY, 0, maxLocalY) + baseY;
 outX = static_cast<uint32_t>(std::clamp(cx, 0, static_cast<int32_t>(imgW) - 1));
 outY = static_cast<uint32_t>(std::clamp(cy, 0, static_cast<int32_t>(imgH) - 1));
}

inline uint32_t workgroupSize() noexcept {
 static const uint32_t wg = [] {
  const char* e = std::getenv("WARPPULSE_WG");
  if (!e) return 16u;
  const int v = std::atoi(e);
  return (v == 8 || v == 16 || v == 32) ? static_cast<uint32_t>(v) : 16u;
 }();
 return wg;
}
inline Grid2D ComputeScatterGrid(uint32_t depthW, uint32_t depthH) noexcept {
 const uint32_t stride = workgroupSize() - 1u;
 return Grid2D{(depthW + stride - 1u) / stride, (depthH + stride - 1u) / stride};
}
inline Grid2D ComputeOutputGrid(uint32_t outW, uint32_t outH) noexcept {
 const uint32_t wg = workgroupSize();
 return Grid2D{(outW + wg - 1u) / wg, (outH + wg - 1u) / wg};
}
template <typename T>
class Image2D {
public:
 Image2D() = default;
 Image2D(uint32_t w, uint32_t h, const T& init = T{})
 : width_(w), height_(h), data_(static_cast<size_t>(w) * static_cast<size_t>(h), init) {}
 uint32_t width() const noexcept { return width_; }
 uint32_t height() const noexcept { return height_; }
 T& at(uint32_t x, uint32_t y) {
 return data_[static_cast<size_t>(y) * width_ + x];
 }
 const T& at(uint32_t x, uint32_t y) const {
 return data_[static_cast<size_t>(y) * width_ + x];
 }
 bool inBounds(int32_t x, int32_t y) const noexcept {
 return x >= 0 && y >= 0 && static_cast<uint32_t>(x) < width_ &&
 static_cast<uint32_t>(y) < height_;
 }
 const std::vector<T>& raw() const noexcept { return data_; }
private:
 uint32_t width_ = 0;
 uint32_t height_ = 0;
 std::vector<T> data_{};
};
struct ScatterEntry {
 int32_t srcX = -1;
 int32_t srcY = -1;
 float depth = std::numeric_limits<float>::infinity();
 bool valid = false;
};
struct NdcPoint {
 float x = 0.0f;
 float y = 0.0f;
 float z = 0.0f;
 float w = 1.0f;
};
inline NdcPoint PixelToNdc(float px, float py, float depth, uint32_t w, uint32_t h) noexcept {
 const float u = (px + 0.5f) / static_cast<float>(w);
 const float v = (py + 0.5f) / static_cast<float>(h);
 return NdcPoint{u * 2.0f - 1.0f, 1.0f - v * 2.0f, depth, 1.0f};
}
inline bool NdcToPixel(const NdcPoint& p, uint32_t w, uint32_t h, float& outX, float& outY) noexcept {
 if (std::fabs(p.w) < 1e-8f) {
 return false;
 }
 const float ndcX = p.x / p.w;
 const float ndcY = p.y / p.w;
 const float u = (ndcX + 1.0f) * 0.5f;
 const float v = (1.0f - ndcY) * 0.5f;
 outX = u * static_cast<float>(w) - 0.5f;
 outY = v * static_cast<float>(h) - 0.5f;
 return std::isfinite(outX) && std::isfinite(outY);
}
inline NdcPoint ReprojectPoint(const float m[16], const NdcPoint& p) noexcept {
 return NdcPoint{
 m[0] * p.x + m[1] * p.y + m[2] * p.z + m[3] * p.w,
 m[4] * p.x + m[5] * p.y + m[6] * p.z + m[7] * p.w,
 m[8] * p.x + m[9] * p.y + m[10] * p.z + m[11] * p.w,
 m[12] * p.x + m[13] * p.y + m[14] * p.z + m[15] * p.w,
 };
}
inline Float4 CompositeUiPixel(const Float4& base, const Float4& ui, bool premultipliedAlpha) noexcept {
 const float alpha = std::clamp(ui.a, 0.0f, 1.0f);
 const float invA = 1.0f - alpha;
 if (premultipliedAlpha) {
 return Float4{
 ui.r + base.r * invA,
 ui.g + base.g * invA,
 ui.b + base.b * invA,
 base.a,
 };
 }
 return Float4{
 ui.r * alpha + base.r * invA,
 ui.g * alpha + base.g * invA,
 ui.b * alpha + base.b * invA,
 base.a,
 };
}
inline bool IsCloserDepth(float cand, float cur, bool depthInverted) noexcept {
 return depthInverted ? (cand > cur) : (cand < cur);
}
inline uint32_t HashBlueNoise2D(uint32_t x, uint32_t y, uint32_t seed = 0u) noexcept {
 uint32_t h = (x + seed) * 374761393u + (y + seed) * 668265263u;
 h = (h ^ (h >> 13)) * 1274126177u;
 return h ^ (h >> 16);
}
inline constexpr uint64_t kScatterNoWarpSentinel = (1ull << 32);
inline uint64_t PackScatterEntry64(int16_t dx, int16_t dy, float depth, bool depthInverted, bool noWarpMasked) noexcept {
 const float keyF = std::clamp(depthInverted ? depth : (1.0f - depth), 0.0f, 1.0f);
 const uint32_t depthKey = static_cast<uint32_t>(std::lround(keyF * 65535.0f));
 const uint32_t hi = (depthKey << 1) | (noWarpMasked ? 1u : 0u);
 const uint32_t lo = (static_cast<uint32_t>(static_cast<uint16_t>(dy)) << 16) |
 static_cast<uint32_t>(static_cast<uint16_t>(dx));
 return (static_cast<uint64_t>(hi) << 32) | static_cast<uint64_t>(lo);
}
inline void UnpackScatterEntry64(uint64_t packed, int16_t& outDx, int16_t& outDy,
 uint32_t& outDepthKey, bool& outNoWarpMasked) noexcept {
 const uint32_t hi = static_cast<uint32_t>(packed >> 32);
 const uint32_t lo = static_cast<uint32_t>(packed & 0xFFFFFFFFull);
 outNoWarpMasked = (hi & 1u) != 0u;
 outDepthKey = hi >> 1;
 outDx = static_cast<int16_t>(lo & 0xFFFFu);
 outDy = static_cast<int16_t>((lo >> 16) & 0xFFFFu);
}
struct PassOptions {
 Subrect2D outputSubrect{};
 Subrect2D backbufferSubrect{};
 Subrect2D hudlessSubrect{};
 Subrect2D uiSubrect{};
 Subrect2D depthSubrect{};
 Subrect2D noWarpSubrect{};
 bool depthInverted = false;
 bool backbufferFlag = false;
 bool premultipliedUiAlpha = false;
 uint32_t seed = 0u;
 float radiusR = 4.0f;
 Subrect2D mvSubrect{};
 bool hasMotionVectors = false;
};
inline void RunPass2_PassthroughComposite(const Image2D<Float4>& hudless,
 const Image2D<Float4>* ui,
 const Image2D<Float4>* backbuffer,
 const PassOptions& opts,
 Image2D<Float4>& output) {
 const uint32_t w = opts.outputSubrect.empty() ? output.width() : static_cast<uint32_t>(opts.outputSubrect.w);
 const uint32_t h = opts.outputSubrect.empty() ? output.height() : static_cast<uint32_t>(opts.outputSubrect.h);
 const int32_t outX = opts.outputSubrect.empty() ? 0 : opts.outputSubrect.x;
 const int32_t outY = opts.outputSubrect.empty() ? 0 : opts.outputSubrect.y;
 for (uint32_t y = 0; y < h; ++y) {
 for (uint32_t x = 0; x < w; ++x) {
 const int32_t dstX = outX + static_cast<int32_t>(x);
 const int32_t dstY = outY + static_cast<int32_t>(y);
 if (!output.inBounds(dstX, dstY)) {
 continue;
 }
 if (opts.backbufferFlag && backbuffer != nullptr &&
 backbuffer->width() > 0u && backbuffer->height() > 0u) {
 uint32_t bx = 0u, by = 0u;
 ClampToSubrect(static_cast<int32_t>(x), static_cast<int32_t>(y),
 opts.backbufferSubrect, backbuffer->width(), backbuffer->height(), bx, by);
 output.at(static_cast<uint32_t>(dstX), static_cast<uint32_t>(dstY)) = backbuffer->at(bx, by);
 continue;
 }
 uint32_t hx = 0u, hy = 0u;
 ClampToSubrect(static_cast<int32_t>(x), static_cast<int32_t>(y),
 opts.hudlessSubrect, hudless.width(), hudless.height(), hx, hy);
 Float4 c = hudless.at(hx, hy);
 if (ui != nullptr && ui->width() > 0u && ui->height() > 0u) {
 uint32_t ux = 0u, uy = 0u;
 ClampToSubrect(static_cast<int32_t>(x), static_cast<int32_t>(y),
 opts.uiSubrect, ui->width(), ui->height(), ux, uy);
 c = CompositeUiPixel(c, ui->at(ux, uy), opts.premultipliedUiAlpha);
 }
 output.at(static_cast<uint32_t>(dstX), static_cast<uint32_t>(dstY)) = c;
 }
 }
}
inline void RunPass2_PassthroughComposite(const Image2D<Float4>& hudless,
 const Image2D<Float4>* ui,
 bool premultipliedUiAlpha,
 uint32_t offsetX,
 uint32_t offsetY,
 Image2D<Float4>& output) {
 PassOptions opts{};
 opts.premultipliedUiAlpha = premultipliedUiAlpha;
 opts.hudlessSubrect = Subrect2D{static_cast<int32_t>(offsetX), static_cast<int32_t>(offsetY),
 static_cast<int32_t>(hudless.width()) - static_cast<int32_t>(offsetX),
 static_cast<int32_t>(hudless.height()) - static_cast<int32_t>(offsetY)};
 opts.uiSubrect = ui ? Subrect2D{static_cast<int32_t>(offsetX), static_cast<int32_t>(offsetY),
 static_cast<int32_t>(ui->width()) - static_cast<int32_t>(offsetX),
 static_cast<int32_t>(ui->height()) - static_cast<int32_t>(offsetY)}
 : Subrect2D{};
 RunPass2_PassthroughComposite(hudless, ui, nullptr, opts, output);
}
inline void RunPass3_FastSingleGatherWarp(const Image2D<Float4>& hudless,
 const Image2D<float>& depth,
 const Image2D<uint8_t>* noWarpMask,
 const Image2D<Float4>* ui,
 const Image2D<Float4>* backbuffer,
 const float invCamRelMatrix[16],
 const PassOptions& opts,
 Image2D<Float4>& output,
 const Image2D<Float2>* motionVectors = nullptr) {
 const uint32_t w = opts.outputSubrect.empty() ? output.width() : static_cast<uint32_t>(opts.outputSubrect.w);
 const uint32_t h = opts.outputSubrect.empty() ? output.height() : static_cast<uint32_t>(opts.outputSubrect.h);
 const int32_t outX = opts.outputSubrect.empty() ? 0 : opts.outputSubrect.x;
 const int32_t outY = opts.outputSubrect.empty() ? 0 : opts.outputSubrect.y;
 const uint32_t hudW = opts.hudlessSubrect.empty() ? hudless.width() : static_cast<uint32_t>(opts.hudlessSubrect.w);
 const uint32_t hudH = opts.hudlessSubrect.empty() ? hudless.height() : static_cast<uint32_t>(opts.hudlessSubrect.h);
 for (uint32_t y = 0; y < h; ++y) {
 for (uint32_t x = 0; x < w; ++x) {
 const int32_t dstX = outX + static_cast<int32_t>(x);
 const int32_t dstY = outY + static_cast<int32_t>(y);
 if (!output.inBounds(dstX, dstY)) {
 continue;
 }
 if (opts.backbufferFlag && backbuffer != nullptr &&
 backbuffer->width() > 0u && backbuffer->height() > 0u) {
 uint32_t bx = 0u, by = 0u;
 ClampToSubrect(static_cast<int32_t>(x), static_cast<int32_t>(y),
 opts.backbufferSubrect, backbuffer->width(), backbuffer->height(), bx, by);
 output.at(static_cast<uint32_t>(dstX), static_cast<uint32_t>(dstY)) = backbuffer->at(bx, by);
 continue;
 }
 bool masked = false;
 if (noWarpMask != nullptr && noWarpMask->width() > 0u && noWarpMask->height() > 0u) {
 uint32_t mx = 0u, my = 0u;
 ClampToSubrect(static_cast<int32_t>(x), static_cast<int32_t>(y),
 opts.noWarpSubrect, noWarpMask->width(), noWarpMask->height(), mx, my);
 masked = noWarpMask->at(mx, my) != 0u;
 }
 Float4 c{};
 uint32_t hx = 0u, hy = 0u;
 if (masked) {
 ClampToSubrect(static_cast<int32_t>(x), static_cast<int32_t>(y),
 opts.hudlessSubrect, hudless.width(), hudless.height(), hx, hy);
 c = hudless.at(hx, hy);
 } else {
 uint32_t dx = 0u, dy = 0u;
 ClampToSubrect(static_cast<int32_t>(x), static_cast<int32_t>(y),
 opts.depthSubrect, depth.width(), depth.height(), dx, dy);
 const float d = depth.at(dx, dy);
 const NdcPoint ndc = PixelToNdc(static_cast<float>(x), static_cast<float>(y), d, w, h);
 const NdcPoint srcNdc = ReprojectPoint(invCamRelMatrix, ndc);
 float sxF = 0.0f;
 float syF = 0.0f;
 if (NdcToPixel(srcNdc, hudW, hudH, sxF, syF)) {
 if (opts.hasMotionVectors && motionVectors != nullptr &&
 motionVectors->width() > 0u && motionVectors->height() > 0u) {
 uint32_t mvx = 0u, mvy = 0u;
 ClampToSubrect(static_cast<int32_t>(x), static_cast<int32_t>(y),
 opts.mvSubrect, motionVectors->width(), motionVectors->height(), mvx, mvy);
 const Float2& mv = motionVectors->at(mvx, mvy);
 sxF -= mv.x;
 syF -= mv.y;
 }
 const int32_t sx = static_cast<int32_t>(std::lround(sxF));
 const int32_t sy = static_cast<int32_t>(std::lround(syF));
 ClampToSubrect(sx, sy, opts.hudlessSubrect, hudless.width(), hudless.height(), hx, hy);
 c = hudless.at(hx, hy);
 } else {
 ClampToSubrect(static_cast<int32_t>(x), static_cast<int32_t>(y),
 opts.hudlessSubrect, hudless.width(), hudless.height(), hx, hy);
 c = hudless.at(hx, hy);
 }
 }
 if (ui != nullptr && ui->width() > 0u && ui->height() > 0u) {
 uint32_t ux = 0u, uy = 0u;
 ClampToSubrect(static_cast<int32_t>(x), static_cast<int32_t>(y),
 opts.uiSubrect, ui->width(), ui->height(), ux, uy);
 c = CompositeUiPixel(c, ui->at(ux, uy), opts.premultipliedUiAlpha);
 }
 output.at(static_cast<uint32_t>(dstX), static_cast<uint32_t>(dstY)) = c;
 }
 }
}
inline void RunPass3_FastSingleGatherWarp(const Image2D<Float4>& hudless,
 const Image2D<float>& depth,
 const Image2D<uint8_t>* noWarpMask,
 const Image2D<Float4>* ui,
 const float invCamRelMatrix[16],
 bool premultipliedUiAlpha,
 Image2D<Float4>& output) {
 PassOptions opts{};
 opts.premultipliedUiAlpha = premultipliedUiAlpha;
 RunPass3_FastSingleGatherWarp(hudless, depth, noWarpMask, ui, nullptr, invCamRelMatrix, opts, output);
}
inline void RunPass0_DepthScatter(const Image2D<float>& depth,
 const float camRelMatrix[16],
 const PassOptions& opts,
 Image2D<ScatterEntry>& scatterBuf,
 const Image2D<Float2>* motionVectors = nullptr) {
 const float initDepth = opts.depthInverted
 ? -std::numeric_limits<float>::infinity()
 : std::numeric_limits<float>::infinity();
 for (uint32_t y = 0; y < scatterBuf.height(); ++y) {
 for (uint32_t x = 0; x < scatterBuf.width(); ++x) {
 scatterBuf.at(x, y) = ScatterEntry{-1, -1, initDepth, false};
 }
 }
 const uint32_t w = opts.depthSubrect.empty() ? depth.width() : static_cast<uint32_t>(opts.depthSubrect.w);
 const uint32_t h = opts.depthSubrect.empty() ? depth.height() : static_cast<uint32_t>(opts.depthSubrect.h);
 for (uint32_t sy = 0; sy < h; ++sy) {
 for (uint32_t sx = 0; sx < w; ++sx) {
 uint32_t cx = 0u, cy = 0u;
 ClampToSubrect(static_cast<int32_t>(sx), static_cast<int32_t>(sy),
 opts.depthSubrect, depth.width(), depth.height(), cx, cy);
 const float d = depth.at(cx, cy);
 const NdcPoint ndc = PixelToNdc(static_cast<float>(sx), static_cast<float>(sy), d, w, h);
 const NdcPoint dstNdc = ReprojectPoint(camRelMatrix, ndc);
 float dxF = 0.0f;
 float dyF = 0.0f;
 if (!NdcToPixel(dstNdc, scatterBuf.width(), scatterBuf.height(), dxF, dyF)) {
 continue;
 }
 if (opts.hasMotionVectors && motionVectors != nullptr &&
 motionVectors->width() > 0u && motionVectors->height() > 0u) {
 uint32_t mvx = 0u, mvy = 0u;
 ClampToSubrect(static_cast<int32_t>(sx), static_cast<int32_t>(sy),
 opts.mvSubrect, motionVectors->width(), motionVectors->height(), mvx, mvy);
 const Float2& mv = motionVectors->at(mvx, mvy);
 dxF += mv.x;
 dyF += mv.y;
 }
 const int32_t dx = static_cast<int32_t>(std::lround(dxF));
 const int32_t dy = static_cast<int32_t>(std::lround(dyF));
 if (!scatterBuf.inBounds(dx, dy)) {
 continue;
 }
 const float warpedDepth = (std::fabs(dstNdc.w) > 1e-8f) ? (dstNdc.z / dstNdc.w) : d;
 ScatterEntry& dst = scatterBuf.at(static_cast<uint32_t>(dx), static_cast<uint32_t>(dy));
 if (!dst.valid || IsCloserDepth(warpedDepth, dst.depth, opts.depthInverted)) {
 dst.srcX = static_cast<int32_t>(sx);
 dst.srcY = static_cast<int32_t>(sy);
 dst.depth = warpedDepth;
 dst.valid = true;
 }
 }
 }
}
inline void RunPass0_DepthScatter(const Image2D<float>& depth,
 const float camRelMatrix[16],
 bool depthInverted,
 Image2D<ScatterEntry>& scatterBuf) {
 PassOptions opts{};
 opts.depthInverted = depthInverted;
 RunPass0_DepthScatter(depth, camRelMatrix, opts, scatterBuf);
}
inline void RunPass1_FullGatherInpaintComposite(const Image2D<Float4>& hudless,
 const Image2D<ScatterEntry>& scatterBuf,
 const Image2D<uint8_t>* noWarpMask,
 const Image2D<Float4>* ui,
 const Image2D<Float4>* backbuffer,
 const PassOptions& opts,
 Image2D<Float4>& output) {
 const uint32_t w = opts.outputSubrect.empty() ? output.width() : static_cast<uint32_t>(opts.outputSubrect.w);
 const uint32_t h = opts.outputSubrect.empty() ? output.height() : static_cast<uint32_t>(opts.outputSubrect.h);
 const int32_t outX = opts.outputSubrect.empty() ? 0 : opts.outputSubrect.x;
 const int32_t outY = opts.outputSubrect.empty() ? 0 : opts.outputSubrect.y;
 const int32_t maxR = std::clamp(static_cast<int32_t>(std::ceil(opts.radiusR)), 1, 8);
 for (uint32_t y = 0; y < h; ++y) {
 for (uint32_t x = 0; x < w; ++x) {
 const int32_t dstX = outX + static_cast<int32_t>(x);
 const int32_t dstY = outY + static_cast<int32_t>(y);
 if (!output.inBounds(dstX, dstY)) {
 continue;
 }
 if (opts.backbufferFlag && backbuffer != nullptr &&
 backbuffer->width() > 0u && backbuffer->height() > 0u) {
 uint32_t bx = 0u, by = 0u;
 ClampToSubrect(static_cast<int32_t>(x), static_cast<int32_t>(y),
 opts.backbufferSubrect, backbuffer->width(), backbuffer->height(), bx, by);
 output.at(static_cast<uint32_t>(dstX), static_cast<uint32_t>(dstY)) = backbuffer->at(bx, by);
 continue;
 }
 bool masked = false;
 if (noWarpMask != nullptr && noWarpMask->width() > 0u && noWarpMask->height() > 0u) {
 uint32_t mx = 0u, my = 0u;
 ClampToSubrect(static_cast<int32_t>(x), static_cast<int32_t>(y),
 opts.noWarpSubrect, noWarpMask->width(), noWarpMask->height(), mx, my);
 masked = noWarpMask->at(mx, my) != 0u;
 }
 Float4 c{};
 uint32_t hx = 0u, hy = 0u;
 if (masked) {
 ClampToSubrect(static_cast<int32_t>(x), static_cast<int32_t>(y),
 opts.hudlessSubrect, hudless.width(), hudless.height(), hx, hy);
 c = hudless.at(hx, hy);
 } else {
 const ScatterEntry& entry = scatterBuf.inBounds(static_cast<int32_t>(x), static_cast<int32_t>(y))
 ? scatterBuf.at(x, y)
 : ScatterEntry{};
 if (entry.valid) {
 ClampToSubrect(entry.srcX, entry.srcY, opts.hudlessSubrect,
 hudless.width(), hudless.height(), hx, hy);
 c = hudless.at(hx, hy);
 } else {
 const uint32_t bn = HashBlueNoise2D(x, y, opts.seed);
 const int32_t jx = static_cast<int32_t>(bn & 3u) - 1;
 const int32_t jy = static_cast<int32_t>((bn >> 2) & 3u) - 1;
 Float4 acc{0.0f, 0.0f, 0.0f, 0.0f};
 uint32_t count = 0u;
 for (int32_t r = 1; r <= maxR && count == 0u; ++r) {
 for (int32_t dy = -r; dy <= r; ++dy) {
 for (int32_t dx = -r; dx <= r; ++dx) {
 const int32_t nx = static_cast<int32_t>(x) + dx + (r > 1 ? jx : 0);
 const int32_t ny = static_cast<int32_t>(y) + dy + (r > 1 ? jy : 0);
 if (!scatterBuf.inBounds(nx, ny)) {
 continue;
 }
 const ScatterEntry& ne = scatterBuf.at(static_cast<uint32_t>(nx), static_cast<uint32_t>(ny));
 if (ne.valid) {
 ClampToSubrect(ne.srcX, ne.srcY, opts.hudlessSubrect,
 hudless.width(), hudless.height(), hx, hy);
 const Float4 sc = hudless.at(hx, hy);
 acc.r += sc.r;
 acc.g += sc.g;
 acc.b += sc.b;
 acc.a += sc.a;
 ++count;
 }
 }
 }
 }
 if (count > 0u) {
 const float invC = 1.0f / static_cast<float>(count);
 c = Float4{acc.r * invC, acc.g * invC, acc.b * invC, acc.a * invC};
 } else {
 ClampToSubrect(static_cast<int32_t>(x), static_cast<int32_t>(y),
 opts.hudlessSubrect, hudless.width(), hudless.height(), hx, hy);
 c = hudless.at(hx, hy);
 }
 }
 }
 if (ui != nullptr && ui->width() > 0u && ui->height() > 0u) {
 uint32_t ux = 0u, uy = 0u;
 ClampToSubrect(static_cast<int32_t>(x), static_cast<int32_t>(y),
 opts.uiSubrect, ui->width(), ui->height(), ux, uy);
 c = CompositeUiPixel(c, ui->at(ux, uy), opts.premultipliedUiAlpha);
 }
 output.at(static_cast<uint32_t>(dstX), static_cast<uint32_t>(dstY)) = c;
 }
 }
}
inline void RunPass1_FullGatherInpaintComposite(const Image2D<Float4>& hudless,
 const Image2D<ScatterEntry>& scatterBuf,
 const Image2D<uint8_t>* noWarpMask,
 const Image2D<Float4>* ui,
 bool premultipliedUiAlpha,
 Image2D<Float4>& output) {
 PassOptions opts{};
 opts.premultipliedUiAlpha = premultipliedUiAlpha;
 RunPass1_FullGatherInpaintComposite(hudless, scatterBuf, noWarpMask, ui, nullptr, opts, output);
}
inline PassOptions OptionsFromKernelBlock(const warppulse::wp::WarpPulseKernelParamsBlock& blk) noexcept {
 PassOptions opts{};
 opts.outputSubrect = Subrect2D::FromArray(blk.outputSubrect);
 opts.backbufferSubrect = Subrect2D::FromArray(blk.backbufferSubrect);
 opts.hudlessSubrect = Subrect2D::FromArray(blk.hudlessSubrect);
 opts.uiSubrect = Subrect2D::FromArray(blk.uiSubrect);
 opts.depthSubrect = Subrect2D::FromArray(blk.depthSubrect);
 opts.noWarpSubrect = Subrect2D::FromArray(blk.noWarpSubrect);
 opts.depthInverted = blk.flag3D0;
 opts.backbufferFlag = blk.backbufferFlag;
 opts.premultipliedUiAlpha = (blk.flag3E6 != 0u);
 opts.seed = blk.seed;
 opts.radiusR = (blk.radiusR > 0.0f) ? blk.radiusR : 4.0f;
 return opts;
}
}
