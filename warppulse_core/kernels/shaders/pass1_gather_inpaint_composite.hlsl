#include "warppulse_common.hlsli"
WARPPULSE_ATTR_WAVESIZE
[numthreads(WARPPULSE_WG, WARPPULSE_WG, 1)]
void main(WARPPULSE_MAIN_ARGS) {
 uint2 dst = WARPPULSE_COORD_REV;
 if (dst.x >= (uint)gOutputSubrect.z || dst.y >= (uint)gOutputSubrect.w) {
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
 float4 color = float4(0.0f, 0.0f, 0.0f, 1.0f);
 uint64_t packed = gScatterSrv[ScatterIndex(dst)];
 bool validHit = IsValidScatter(packed);
 int2 delta;
 uint depthKey;
 bool scatterMasked;
 UnpackScatter64(packed, delta, depthKey, scatterMasked);
 masked = masked || (validHit && scatterMasked);
 if (masked) {
  int2 hCoord = ClampUCoordToSubrect(dst, gHudlessSubrect);
  color = gHudlessColor.Load(int3(hCoord, 0));
 } else if (validHit) {
  int2 src = ClampToSubrect(int2(dst) + delta, gHudlessSubrect);
  color = gHudlessColor.Load(int3(src, 0));
 }
 if (!WaveActiveAllTrue(masked || validHit)) {
  if (!(masked || validHit)) {
   static const int2 kRing1[8] = {
    int2(-1, -1), int2(0, -1), int2(1, -1),
    int2(-1,  0),              int2(1,  0),
    int2(-1,  1), int2(0,  1), int2(1,  1)
   };
   float4 acc = float4(0.0f, 0.0f, 0.0f, 0.0f);
   uint count = 0u;
   if (dst.x >= 1u && dst.x + 1u < gDepthDim.x && dst.y >= 1u && dst.y + 1u < gDepthDim.y) {
    uint64_t np[8];
    [unroll]
    for (int i = 0; i < 8; ++i) {
     np[i] = gScatterSrv[ScatterIndex(uint2(int2(dst) + kRing1[i]))];
    }
    [unroll]
    for (int i = 0; i < 8; ++i) {
     if (IsValidScatter(np[i])) {
      int2 n = int2(dst) + kRing1[i];
      int2 s = ClampToSubrect(n + UnpackScatterDelta(np[i]), gHudlessSubrect);
      acc += gHudlessColor.Load(int3(s, 0));
      ++count;
     }
    }
   } else {
    [unroll]
    for (int i = 0; i < 8; ++i) {
     int2 n = int2(dst) + kRing1[i];
     if ((uint)n.x < gDepthDim.x && (uint)n.y < gDepthDim.y) {
      uint64_t np = gScatterSrv[ScatterIndex(uint2(n))];
      if (IsValidScatter(np)) {
       int2 s = ClampToSubrect(n + UnpackScatterDelta(np), gHudlessSubrect);
       acc += gHudlessColor.Load(int3(s, 0));
       ++count;
      }
     }
    }
   }
   if (count == 0u) {
    int maxR = min(4, (int)ceil(gRadiusR));
    if (maxR >= 2) {
     uint bn = HashBlueNoise(dst, gSeed);
     int2 jitter = int2((int)(bn & 3u) - 1, (int)((bn >> 2) & 3u) - 1);
     int dyMin2 = max(-2, -(int)dst.y - jitter.y);
     int dyMax2 = min(2, (int)gDepthDim.y - 1 - (int)dst.y - jitter.y);
     [loop]
     for (int dy = dyMin2; dy <= dyMax2; ++dy) {
      [loop]
      for (int dx = -2; dx <= 2; ++dx) {
       int2 off = int2(dx, dy) + jitter;
       if ((uint)(off.x + 1) <= 2u && (uint)(off.y + 1) <= 2u) continue;
       int nx = (int)dst.x + off.x;
       if ((uint)nx >= gDepthDim.x) continue;
       int2 n = int2(nx, (int)dst.y + off.y);
       uint64_t np = gScatterSrv[ScatterIndex(uint2(n))];
       if (IsValidScatter(np)) {
        int2 s = ClampToSubrect(n + UnpackScatterDelta(np), gHudlessSubrect);
        acc += gHudlessColor.Load(int3(s, 0));
        ++count;
       }
      }
     }
     if (count == 0u && maxR >= 3) {
      [loop]
      for (int r = 3; r <= maxR && count == 0u; ++r) {
       int dyMin = max(-r, -(int)dst.y - jitter.y);
       int dyMax = min(r, (int)gDepthDim.y - 1 - (int)dst.y - jitter.y);
       [loop]
       for (int dy = dyMin; dy <= dyMax; ++dy) {
        int stepX = (abs(dy) == r) ? 1 : (2 * r);
        [loop]
        for (int dx = -r; dx <= r; dx += stepX) {
         int nx = (int)dst.x + dx + jitter.x;
         if ((uint)nx >= gDepthDim.x) continue;
         int2 n = int2(nx, (int)dst.y + dy + jitter.y);
         uint64_t np = gScatterSrv[ScatterIndex(uint2(n))];
         if (IsValidScatter(np)) {
          int2 s = ClampToSubrect(n + UnpackScatterDelta(np), gHudlessSubrect);
          acc += gHudlessColor.Load(int3(s, 0));
          ++count;
         }
        }
       }
      }
     }
    }
   }
   int2 fallbackCoord = ClampUCoordToSubrect(dst, gHudlessSubrect);
   color = (count > 0u) ? (acc / (float)count) : gHudlessColor.Load(int3(fallbackCoord, 0));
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
