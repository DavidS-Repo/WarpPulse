#include "warppulse_common.hlsli"
[numthreads(WARPPULSE_WG, WARPPULSE_WG, 1)]
void main(WARPPULSE_MAIN_ARGS) {
 uint2 src = WARPPULSE_COORD_FWD;
 if (src.x >= gDepthDim.x || src.y >= gDepthDim.y) {
  return;
 }
 if (gHasNoWarpMask != 0u) {
  int2 maskCoord = ClampUCoordToSubrect(src, gNoWarpSubrect);
  if (gNoWarpMask.Load(int3(maskCoord, 0)) > 0u) {
   uint64_t entry = PackScatter64(int2(0, 0), 0.0f, true, true);
   InterlockedMax(gScatterBuf[ScatterIndex(src)], entry);
   return;
  }
 }
 float d = (gConstHalfDepth != 0u) ? 0.5f : gDepth.Load(int3(ClampUCoordToSubrect(src, gDepthSubrect), 0));
 float2 mv = float2(0.0f, 0.0f);
 if (gHasMotionVectors != 0u) {
  int2 mvCoord = ClampUCoordToSubrect(src, gMvSubrect);
  mv = gMotionVecs.Load(int3(mvCoord, 0));
 }
 float4x4 mB = ActiveCamRelMatrixB();
 float2 invDim = 1.0f / float2(gDepthDim);
 float4 colX = mul(mB, float4(2.0f * invDim.x, 0.0f, 0.0f, 0.0f));
 float4 colY = mul(mB, float4(0.0f, -2.0f * invDim.y, 0.0f, 0.0f));
 float4 colZ = mul(mB, float4(0.0f, 0.0f, 1.0f, 0.0f));
 float4 orig = mul(mB, float4(invDim.x - 1.0f, 1.0f - invDim.y, 0.0f, 1.0f));
 float4 baseClip = orig + (float)src.x * colX + (float)src.y * colY;
 float4 clip = baseClip + d * colZ;
 float2 dstF;
 float warpedZ;
 if (!ProjectClipToPixelAndZ(clip, gDepthDim, dstF, warpedZ)) {
  return;
 }
 if (gHasMotionVectors != 0u) {
  dstF += mv;
 }
 int2 dst = int2(round(dstF));
 if ((uint)dst.x < gDepthDim.x && (uint)dst.y < gDepthDim.y) {
  int2 delta = int2(src) - dst;
  uint64_t entry = PackScatter64(delta, warpedZ, gDepthInverted != 0u, false);
  InterlockedMax(gScatterBuf[ScatterIndex(uint2(dst))], entry);
 }
}
