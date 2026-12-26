#ifndef WARPPULSE_COMMON_HLSLI
#define WARPPULSE_COMMON_HLSLI
#ifndef WARPPULSE_WG
#define WARPPULSE_WG 16
#endif
#if !defined(WARPPULSE_ARCH_GFX12) && !defined(WARPPULSE_ARCH_GFX11) && !defined(WARPPULSE_ARCH_GFX10) && !defined(WARPPULSE_ARCH_GFX9) && !defined(WARPPULSE_ARCH_GENERIC)
#define WARPPULSE_ARCH_GFX12
#endif
#if !defined(__spirv__) && (defined(WARPPULSE_ARCH_GFX12) || defined(WARPPULSE_ARCH_GFX11) || defined(WARPPULSE_ARCH_GFX10))
#define WARPPULSE_ATTR_WAVESIZE [WaveSize(32)]
#else
#define WARPPULSE_ATTR_WAVESIZE
#endif
#if defined(WARPPULSE_ARCH_GFX12)
#define WARPPULSE_WAVE_SIZE 64u
#elif defined(WARPPULSE_ARCH_GFX9)
#define WARPPULSE_WAVE_SIZE 32u
#define WARPPULSE_SCATTER_FALLBACK_32
#else
#define WARPPULSE_WAVE_SIZE 32u
#endif
cbuffer WarpPulseKernelParams : register(b0) {
 uint4 gOutAndDepthDim;
 int4 gOutputSubrect;
 int4 gBackbufferSubrect;
 int4 gHudlessSubrect;
 int4 gUiSubrect;
 int4 gDepthSubrect;
 int4 gMvSubrect;
 int4 gNoWarpSubrect;
 uint4 gSeedRadiusFrame;
 float4 gJitterAndFlags;
 uint4 gBoolFlags;
 uint4 gExtentPad;
 row_major float4x4 gCamRelMatrixA;
 row_major float4x4 gCamRelMatrixB;
};
static const uint2 gOutDim = gOutAndDepthDim.xy;
static const uint2 gDepthDim = gOutAndDepthDim.zw;
static const uint gSeed = gSeedRadiusFrame.x;
static const float gRadiusR = asfloat(gSeedRadiusFrame.y);
static const uint gFrameId = gSeedRadiusFrame.z;
static const uint gWatchdogMode = gSeedRadiusFrame.w;
static const uint gPromotionFlag = asuint(gJitterAndFlags.z);
static const uint gDepthInverted = gBoolFlags.x;
static const uint gBackbufferFlag = gBoolFlags.y;
static const uint gHasNoWarpMask = gBoolFlags.z;
static const uint gUiPremultiplied = gBoolFlags.w;
struct WarpPulseMatrixBufferGpu {
 row_major float4x4 camRelMatrixA;
 row_major float4x4 camRelMatrixB;
};
Texture2D<float4> gBackbuffer : register(t0);
Texture2D<float4> gHudlessColor : register(t1);
Texture2D<float4> gUiColorAlpha : register(t2);
Texture2D<float2> gMotionVecs : register(t3);
Texture2D<float> gDepth : register(t4);
Texture2D<uint> gNoWarpMask : register(t5);
StructuredBuffer<WarpPulseMatrixBufferGpu> gMatrixBuffer : register(t6);
static const uint gHasMotionVectors = gExtentPad.z & 1u;
static const uint gHasUi = (gExtentPad.z >> 1) & 1u;
static const uint gConstHalfDepth = (gExtentPad.z >> 3) & 1u;
static const uint gScatterGen = gExtentPad.z >> 16;
static const uint gUseMatrixBuffer = gExtentPad.w;
float4x4 ActiveCamRelMatrixA() {
 return (gUseMatrixBuffer != 0u) ? gMatrixBuffer[0].camRelMatrixA : gCamRelMatrixA;
}
float4x4 ActiveCamRelMatrixB() {
 return (gUseMatrixBuffer != 0u) ? gMatrixBuffer[0].camRelMatrixB : gCamRelMatrixB;
}
RWStructuredBuffer<uint64_t> gScatterBuf : register(u0);
StructuredBuffer<uint64_t> gScatterSrv : register(t7);
RWTexture2D<float4> gOutputUav : register(u1);
static const uint gScatterTilesX = (gDepthDim.x + 7u) >> 3;
uint ScatterIndex(uint2 coord) {
 return (((coord.y >> 3) * gScatterTilesX + (coord.x >> 3)) << 6) | ((coord.y & 7u) << 3) | (coord.x & 7u);
}
uint2 SwizzleGroupId(uint2 gid, bool reverseOrder) {
 if ((gExtentPad.z & 4u) == 0u) {
  return gid;
 }
 uint gridW = gExtentPad.x;
 uint gridH = gExtentPad.y;
 uint linearIdx = gid.y * gridW + gid.x;
 if (reverseOrder) {
  linearIdx = (gridW * gridH - 1u) - linearIdx;
 }
 const uint kTileW = 8u;
 uint fullStripElems = kTileW * gridH;
 uint stripIdx = linearIdx / fullStripElems;
 uint rem = linearIdx - stripIdx * fullStripElems;
 uint baseX = stripIdx * kTileW;
 uint remW = gridW - baseX;
 if (remW >= kTileW) {
  return uint2(baseX + (rem & 7u), rem >> 3);
 }
 uint sy = rem / remW;
 return uint2(baseX + (rem - sy * remW), sy);
}
uint2 SwizzleThread2D(uint3 tid, uint gi) {
#if WARPPULSE_WG == 16
 uint sub = gi >> 6;
 uint inSub = gi & 63u;
 return uint2(((sub & 1u) << 3) | (inSub & 7u), ((sub >> 1) << 3) | (inSub >> 3));
#else
 return tid.xy;
#endif
}
#if defined(__spirv__)
#define WARPPULSE_MAIN_ARGS uint3 dtid : SV_DispatchThreadID
#define WARPPULSE_COORD_FWD dtid.xy
#define WARPPULSE_COORD_REV dtid.xy
#else
#define WARPPULSE_MAIN_ARGS uint3 groupId : SV_GroupID, uint3 tid : SV_GroupThreadID, uint gi : SV_GroupIndex
#define WARPPULSE_COORD_FWD (SwizzleGroupId(groupId.xy, false) * WARPPULSE_WG + SwizzleThread2D(tid, gi))
#define WARPPULSE_COORD_REV (SwizzleGroupId(groupId.xy, true) * WARPPULSE_WG + SwizzleThread2D(tid, gi))
#endif
int2 ClampUCoordToSubrect(uint2 coord, int4 subrect) {
 uint2 maxLocal = uint2(max(subrect.zw - int2(1, 1), int2(0, 0)));
 return int2(min(coord, maxLocal)) + subrect.xy;
}
float4 PixelToNdc(float2 px, float depth, uint2 dim) {
 float2 uv = (px + 0.5f) / float2(dim);
 return float4(uv.x * 2.0f - 1.0f, 1.0f - uv.y * 2.0f, depth, 1.0f);
}
bool NdcToPixel(float4 clip, uint2 dim, out float2 outPx) {
 if (abs(clip.w) < 1e-8f) {
  outPx = float2(0.0f, 0.0f);
  return false;
 }
 float invW = 1.0f / clip.w;
 float2 ndc = clip.xy * invW;
 float2 fDim = float2(dim);
 outPx = ndc * (float2(0.5f, -0.5f) * fDim) + (0.5f * fDim - 0.5f);
 return all(abs(ndc) <= 1.0f);
}
bool ProjectClipToPixelAndZ(float4 clip, uint2 dim, out float2 outPx, out float outZ) {
 if (abs(clip.w) < 1e-8f) {
  outPx = float2(0.0f, 0.0f);
  outZ = 0.0f;
  return false;
 }
 float invW = 1.0f / clip.w;
 float2 ndc = clip.xy * invW;
 outZ = clip.z * invW;
 float2 fDim = float2(dim);
 outPx = ndc * (float2(0.5f, -0.5f) * fDim) + (0.5f * fDim - 0.5f);
 return all(abs(ndc) <= 1.0f);
}
int2 UnpackScatterDelta(uint64_t packed) {
 uint lo = (uint)packed;
 return int2(((int)(lo << 16)) >> 16, ((int)lo) >> 16);
}
float4 CompositeUi(float4 baseColor, float4 uiColor, bool premultiplied) {
 float alpha = saturate(uiColor.a);
 float invA = 1.0f - alpha;
 float3 rgb = premultiplied
 ? (uiColor.rgb + baseColor.rgb * invA)
 : (uiColor.rgb * alpha + baseColor.rgb * invA);
 return float4(rgb, baseColor.a);
}
int2 ClampToSubrect(int2 coord, int4 subrect) {
 int2 maxLocal = max(subrect.zw - int2(1, 1), int2(0, 0));
 return clamp(coord, int2(0, 0), maxLocal) + subrect.xy;
}
uint64_t PackScatter64(int2 delta, float depth, bool depthInverted, bool masked) {
 float keyF = saturate(depthInverted ? depth : (1.0f - depth));
 uint key = (uint)round(keyF * 65535.0f);
 uint hi = (gScatterGen << 17) | (key << 1) | (masked ? 1u : 0u);
 uint lo = ((uint)(delta.y & 0xFFFF) << 16) | (uint)(delta.x & 0xFFFF);
 return ((uint64_t)hi << 32) | (uint64_t)lo;
}
void UnpackScatter64(uint64_t packed, out int2 delta, out uint depthKey, out bool masked) {
 uint hi = (uint)(packed >> 32);
 uint lo = (uint)(packed & 0xFFFFFFFFu);
 masked = (hi & 1u) != 0u;
 depthKey = (hi >> 1) & 0xFFFFu;
 delta.x = ((int)(lo << 16)) >> 16;
 delta.y = ((int)lo) >> 16;
}
bool IsValidScatter(uint64_t packed) {
 return ((uint)(packed >> 49)) == gScatterGen;
}
uint HashBlueNoise(uint2 p, uint seed) {
 uint h = (p.x + seed) * 374761393u + (p.y + seed) * 668265263u;
 h = (h ^ (h >> 13)) * 1274126177u;
 return h ^ (h >> 16);
}
#endif
