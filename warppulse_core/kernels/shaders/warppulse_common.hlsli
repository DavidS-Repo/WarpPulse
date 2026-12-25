#ifndef WARPPULSE_COMMON_HLSLI
#define WARPPULSE_COMMON_HLSLI
#ifndef WARPPULSE_WG
#define WARPPULSE_WG 16
#endif
#if !defined(WARPPULSE_ARCH_GFX12) && !defined(WARPPULSE_ARCH_GFX11) && !defined(WARPPULSE_ARCH_GFX10) && !defined(WARPPULSE_ARCH_GFX9)
#define WARPPULSE_ARCH_GFX12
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
uint ScatterIndex(uint2 coord) {
 uint tilesX = (gDepthDim.x + 7u) >> 3;
 return (((coord.y >> 3) * tilesX + (coord.x >> 3)) << 6) | ((coord.y & 7u) << 3) | (coord.x & 7u);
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
 float2 ndc = clip.xy / clip.w;
 float2 uv = float2((ndc.x + 1.0f) * 0.5f, (1.0f - ndc.y) * 0.5f);
 outPx = uv * float2(dim) - 0.5f;
 return all(abs(ndc) <= 1.0f);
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
