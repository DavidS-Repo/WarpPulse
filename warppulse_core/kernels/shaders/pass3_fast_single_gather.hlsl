#include "warppulse_common.hlsli"
[numthreads(WARPPULSE_WG, WARPPULSE_WG, 1)]
void main(WARPPULSE_MAIN_ARGS) {
 uint2 dst = WARPPULSE_COORD_FWD;
 uint2 outSize = uint2(gOutputSubrect.zw);
 if (dst.x >= outSize.x || dst.y >= outSize.y) {
  return;
 }
 uint2 outCoord = dst + uint2(gOutputSubrect.xy);
 if (gBackbufferFlag != 0u) {
  int2 bbCoord = ClampUCoordToSubrect(dst, gBackbufferSubrect);
  gOutputUav[outCoord] = gBackbuffer.Load(int3(bbCoord, 0));
  return;
 }
 bool masked = false;
 if (gHasNoWarpMask != 0u) {
  int2 maskCoord = ClampUCoordToSubrect(dst, gNoWarpSubrect);
  masked = gNoWarpMask.Load(int3(maskCoord, 0)) > 0u;
 }
 float4 color;
 if (masked) {
  int2 hCoord = ClampUCoordToSubrect(dst, gHudlessSubrect);
  color = gHudlessColor.Load(int3(hCoord, 0));
 } else {
  float d = (gConstHalfDepth != 0u) ? 0.5f : gDepth.Load(int3(ClampUCoordToSubrect(dst, gDepthSubrect), 0));
  float2 mv = float2(0.0f, 0.0f);
  if (gHasMotionVectors != 0u) {
   int2 mvCoord = ClampUCoordToSubrect(dst, gMvSubrect);
   mv = gMotionVecs.Load(int3(mvCoord, 0));
  }
  float4x4 mA = ActiveCamRelMatrixA();
  float2 invDim = 1.0f / float2(outSize);
  float4 colX = mul(mA, float4(2.0f * invDim.x, 0.0f, 0.0f, 0.0f));
  float4 colY = mul(mA, float4(0.0f, -2.0f * invDim.y, 0.0f, 0.0f));
  float4 colZ = mul(mA, float4(0.0f, 0.0f, 1.0f, 0.0f));
  float4 orig = mul(mA, float4(invDim.x - 1.0f, 1.0f - invDim.y, 0.0f, 1.0f));
  float4 baseClip = orig + (float)dst.x * colX + (float)dst.y * colY;
  float4 srcClip = baseClip + d * colZ;
  float2 srcF;
  if (NdcToPixel(srcClip, uint2(gHudlessSubrect.zw), srcF)) {
   if (gHasMotionVectors != 0u) {
    srcF -= mv;
   }
   int2 src = ClampToSubrect(int2(round(srcF)), gHudlessSubrect);
   color = gHudlessColor.Load(int3(src, 0));
  } else {
   int2 hCoord = ClampUCoordToSubrect(dst, gHudlessSubrect);
   color = gHudlessColor.Load(int3(hCoord, 0));
  }
 }
 if (gHasUi != 0u) {
  int2 uiCoord = ClampUCoordToSubrect(dst, gUiSubrect);
  float4 ui = gUiColorAlpha.Load(int3(uiCoord, 0));
  gOutputUav[outCoord] = CompositeUi(color, ui, gUiPremultiplied != 0u);
 } else {
  gOutputUav[outCoord] = color;
 }
}
