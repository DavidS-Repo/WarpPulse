#include "warppulse_common.hlsli"
[numthreads(WARPPULSE_WG, WARPPULSE_WG, 1)]
void main(uint3 dtid : SV_DispatchThreadID) {
 uint2 dst = dtid.xy;
 if (dst.x >= (uint)gOutputSubrect.z || dst.y >= (uint)gOutputSubrect.w) {
 return;
 }
 uint2 outCoord = dst + uint2(gOutputSubrect.xy);
 if (gBackbufferFlag != 0u) {
 int2 bbCoord = ClampToSubrect(int2(dst), gBackbufferSubrect);
 gOutputUav[outCoord] = gBackbuffer.Load(int3(bbCoord, 0));
 return;
 }
 bool masked = false;
 if (gHasNoWarpMask != 0u) {
 int2 maskCoord = ClampToSubrect(int2(dst), gNoWarpSubrect);
 masked = gNoWarpMask.Load(int3(maskCoord, 0)) > 0u;
 }
 float4 color = float4(0.0f, 0.0f, 0.0f, 1.0f);
 uint64_t packed = gScatterSrv[ScatterIndex(dst)];
 bool validHit = IsValidScatter(packed);
 int2 delta;
 uint depthKey;
 bool scatterMasked;
 UnpackScatter64(packed, delta, depthKey, scatterMasked);
 masked = masked || (validHit && scatterMasked);
 if (masked) {
 int2 hCoord = ClampToSubrect(int2(dst), gHudlessSubrect);
 color = gHudlessColor.Load(int3(hCoord, 0));
 } else if (validHit) {
 int2 src = ClampToSubrect(int2(dst) + delta, gHudlessSubrect);
 color = gHudlessColor.Load(int3(src, 0));
 }
 if (!WaveActiveAllTrue(masked || validHit)) {
 if (!(masked || validHit)) {
 uint bn = HashBlueNoise(dst, gSeed);
 int2 jitter = int2((int)(bn & 3u) - 1, (int)((bn >> 2) & 3u) - 1);
 float4 acc = float4(0.0f, 0.0f, 0.0f, 0.0f);
 uint count = 0u;
 int maxR = max(1, min(4, (int)ceil(gRadiusR)));
 [loop]
 for (int r = 1; r <= maxR && count == 0u; ++r) {
 for (int dy = -r; dy <= r; ++dy) {
 for (int dx = -r; dx <= r; ++dx) {
 if (r == 1 && dx == 0 && dy == 0) continue;
 if ((r >= 3 || (r == 2 && jitter.x == 0 && jitter.y == 0)) && abs(dx) < r && abs(dy) < r) continue;
 int2 n = int2(dst) + int2(dx, dy) + (r > 1 ? jitter : int2(0, 0));
 if (n.x < 0 || n.y < 0 || (uint)n.x >= gDepthDim.x || (uint)n.y >= gDepthDim.y) {
 continue;
 }
 uint64_t np = gScatterSrv[ScatterIndex(uint2(n))];
 if (IsValidScatter(np)) {
 int2 nd;
 uint nk;
 bool nm;
 UnpackScatter64(np, nd, nk, nm);
 int2 s = ClampToSubrect(n + nd, gHudlessSubrect);
 acc += gHudlessColor.Load(int3(s, 0));
 ++count;
 }
 }
 }
 }
 int2 fallbackCoord = ClampToSubrect(int2(dst), gHudlessSubrect);
 color = (count > 0u) ? (acc / (float)count) : gHudlessColor.Load(int3(fallbackCoord, 0));
 }
 }
 if (gHasUi != 0u) {
 int2 uiCoord = ClampToSubrect(int2(dst), gUiSubrect);
 float4 ui = gUiColorAlpha.Load(int3(uiCoord, 0));
 gOutputUav[outCoord] = CompositeUi(color, ui, gUiPremultiplied != 0u);
 } else {
 gOutputUav[outCoord] = color;
 }
}
