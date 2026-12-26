#include "warppulse_common.hlsli"
[numthreads(WARPPULSE_WG, WARPPULSE_WG, 1)]
void main(WARPPULSE_MAIN_ARGS) {
 uint2 dst = WARPPULSE_COORD_FWD;
 uint2 outSize = (gOutputSubrect.z > 0 && gOutputSubrect.w > 0) ? uint2(gOutputSubrect.zw) : gOutDim;
 if (dst.x >= outSize.x || dst.y >= outSize.y) {
  return;
 }
 uint2 outCoord = dst + uint2(gOutputSubrect.xy);
 if (gBackbufferFlag != 0u) {
  int2 bbCoord = ClampUCoordToSubrect(dst, gBackbufferSubrect);
  gOutputUav[outCoord] = gBackbuffer.Load(int3(bbCoord, 0));
  return;
 }
 int2 hCoord = ClampUCoordToSubrect(dst, gHudlessSubrect);
 float4 baseColor = gHudlessColor.Load(int3(hCoord, 0));
 if (gHasUi != 0u) {
  int2 uCoord = ClampUCoordToSubrect(dst, gUiSubrect);
  float4 uiColor = gUiColorAlpha.Load(int3(uCoord, 0));
  gOutputUav[outCoord] = CompositeUi(baseColor, uiColor, gUiPremultiplied != 0u);
 } else {
  gOutputUav[outCoord] = baseColor;
 }
}
