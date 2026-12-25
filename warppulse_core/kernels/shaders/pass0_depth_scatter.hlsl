#include "warppulse_common.hlsli"
[numthreads(WARPPULSE_WG, WARPPULSE_WG, 1)]
void main(uint3 groupId : SV_GroupID, uint3 tid : SV_GroupThreadID) {

 uint2 src = groupId.xy * WARPPULSE_WG + tid.xy;
 if (src.x >= gDepthDim.x || src.y >= gDepthDim.y) {
 return;
 }
 int2 depthCoord = ClampToSubrect(int2(src), gDepthSubrect);
 float d = gDepth.Load(int3(depthCoord, 0));
 bool masked = false;
 if (gHasNoWarpMask != 0u) {
 int2 maskCoord = ClampToSubrect(int2(src), gNoWarpSubrect);
 masked = gNoWarpMask.Load(int3(maskCoord, 0)) > 0u;
 }
 if (masked) {
 uint64_t entry = PackScatter64(int2(0, 0), 0.0f, true, true);
 InterlockedMax(gScatterBuf[ScatterIndex(src)], entry);
 return;
 }
 float4x4 mB = ActiveCamRelMatrixB();
 float2 invDim = 1.0f / float2(gDepthDim);
 float4 colX = mul(mB, float4(2.0f * invDim.x, 0.0f, 0.0f, 0.0f));
 float4 colY = mul(mB, float4(0.0f, -2.0f * invDim.y, 0.0f, 0.0f));
 float4 colZ = mul(mB, float4(0.0f, 0.0f, 1.0f, 0.0f));
 float4 orig = mul(mB, float4(invDim.x - 1.0f, 1.0f - invDim.y, 0.0f, 1.0f));
 float4 clip = orig + (float)src.x * colX + (float)src.y * colY + d * colZ;
 float2 dstF;
 if (!NdcToPixel(clip, gDepthDim, dstF)) {
 return;
 }
 if (gHasMotionVectors != 0u) {
 int2 mvCoord = ClampToSubrect(int2(src), gMvSubrect);
 dstF += gMotionVecs.Load(int3(mvCoord, 0));
 }
 int2 dst = int2(round(dstF));
 if (dst.x >= 0 && dst.y >= 0 && (uint)dst.x < gDepthDim.x && (uint)dst.y < gDepthDim.y) {
 float warpedZ = (abs(clip.w) > 1e-8f) ? (clip.z / clip.w) : d;
 int2 delta = int2(src) - dst;
 uint64_t entry = PackScatter64(delta, warpedZ, gDepthInverted != 0u, false);
 InterlockedMax(gScatterBuf[ScatterIndex(uint2(dst))], entry);
 }
}
