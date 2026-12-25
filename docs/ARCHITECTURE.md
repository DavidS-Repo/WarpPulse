# Architecture

## Stack

```
game -> warppulse.dll -> D3D12 / D3D11-on-12 / Vulkan backends
              |
              +- warppulse_warp_plugin.dll     (warp evaluation)
              +- warppulse_predict_plugin.dll  (camera prediction)
              +- warppulse_amd.dll             (C-ABI probe)
```

The host contract (`warppulse_core/methods`, 79 files) holds
feature registration, handle/app registries, parameter packing, and
telemetry. The warp (16) and predict (21) plugins are separate
static libraries linked into their own DLLs.

## Late-warp pipeline

```
render (matrix A) -> Pass 0 scatter -> barrier -> Pass 1 gather/inpaint
newest input (matrix B) --------------------------> warp delta A to B
```

- **Pass 0** (`pass0_depth_scatter.hlsl`): project each depth pixel
  with matrix A, re-project with matrix B, keep the winner with a
  64-bit `InterlockedMax` on an 8x8 micro-tiled
  `RWStructuredBuffer<uint64_t>` with a 15-bit generation tag in bits
  49-63 (no per-frame clear). Projection transforms are pre-folded into
  SGPRs. Workgroup edge is `WARPPULSE_WG` (default 16). Pass 0 strides
  `wg-1`; other passes stride `wg`.
- **Pass 1** (`pass1_gather_inpaint_composite.hlsl`): gather the
  warped image, fill holes, composite UI. Uses a wave-level fast path
  (`WaveActiveAllTrue`) when a wave has no holes.
- **Pass 2** (`pass2_passthrough_composite.hlsl`): passthrough plus
  UI when the frame is the rendered frame.
- **Pass 3** (`pass3_fast_single_gather.hlsl`): single gather for
  small deltas. On Vulkan with `shaderStorageImageWriteWithoutFormat`
  (SPIR-V `StorageImageWriteWithoutFormat`), writes directly to the
  swapchain image with zero output blit.

## GPU tiers

| Tier | Architecture | Wave / warp | DXIL | SPIR-V | Hardware tested |
|---|---|---:|---|---|---|
| `gfx12` | AMD RDNA 4 | 64 | `cs_6_6` | `vulkan1.3` | Yes (RX 9070 XT) |
| `gfx11` | AMD RDNA 3 | 32 | `cs_6_6` | `vulkan1.3` | Not yet |
| `gfx10` | AMD RDNA 2 | 32 | `cs_6_6` | `vulkan1.2` | Not yet |
| `gfx9` | AMD RDNA 1 | 32 | `cs_6_6` | `vulkan1.2` | Not yet |
| `generic` | NVIDIA Pascal-Blackwell (`sm_61`-`sm_120`) | 32 | `cs_6_6` | `vulkan1.3` | Not yet |
| `generic` | Intel DG1 / Arc Alchemist (`Xe-LP` / `Xe-HPG`) | 8-32 | `cs_6_6` | `vulkan1.3` | Not yet |
| `generic` | Intel Arc Battlemage (`Xe2-HPG`) | 16-32 | `cs_6_6` | `vulkan1.3` | Not yet |

64-bit atomics need SM 6.6+, so every tier uses `cs_6_6`.
`arch_manifest.json` lists the required features per variant. NVIDIA
10-50 series and Intel discrete GPUs use the `generic` tier with
runtime probing for `shaderInt64`, `shaderBufferInt64Atomics`, and
`shaderStorageImageWriteWithoutFormat`. No CUDA dependency is needed.
Pass 1 (`WaveActiveAllTrue`) does not assume 64-lane subgroups, which
keeps it safe on Battlemage (16 or 32 lanes). None of the four passes
use FP64 or shared local memory (SLM), and Pass 3 uses no global
atomics.

## Measured performance (RX 9070 XT)

`gpu_bench_tests` (schema 3, 20 iterations, 3 warmup, gfx12 wave 64):

### Pass 0+1 (depth scatter + gather/inpaint)

| Resolution | D3D12 | D3D11-on-12 | Vulkan |
|---|---|---|---|
| 1080p | 0.138 ms | 0.137 ms | 0.072 ms |
| 1440p | 0.198 ms | 0.200 ms | 0.206 ms |
| 4K | 0.631 ms | 0.630 ms | 0.570 ms |

### Pass 3 (fast single-gather)

| Resolution | D3D12 | D3D11-on-12 | Vulkan |
|---|---|---|---|
| 1080p | 0.037 ms | 0.024 ms | 0.024 ms |
| 1440p | 0.082 ms | 0.080 ms | 0.070 ms |
| 4K | 0.262 ms | 0.262 ms | 0.265 ms |

Pass 2 (passthrough) at 4K: 0.209 ms (D3D12), 0.209 ms (D3D11-on-12),
0.213 ms (Vulkan).

## In-game PresentMon A/B (vkQuake, 1440p uncapped, 60 s)

Pass 3 async native Vulkan with direct swapchain storage write:

| Metric | NO-WARP | FULL-WARP | Delta |
|---|---|---|---|
| Avg FPS | 314.6 | 312.1 | -2.5 FPS (-0.8%) |
| 1% low FPS | 278.5 | 281.4 | +2.9 FPS (+1.0%) |
| Median frame time | 3.118 ms | 3.189 ms | +0.072 ms |
| GPU busy (median) | 3.066 ms | 3.133 ms | +0.067 ms |
| PresentMon input-to-photon (median) | 4.986 ms | 4.758 ms | -0.228 ms (-4.6%) |

PresentMon measures OS input to scanout. Optical camera-to-photon
latency needs a high-speed camera or LDAT.

## In-game PresentMon A/B (Quake II RTX, 1440p default, 60 s)

Tested on Quake II RTX (free on Steam, `NVIDIA/Q2RTX` v1.8.1) with RTX
enabled at 1440p, vsync off, and all other settings at default. Pass 3
inline native Vulkan with a `_UNORM` storage view on the swapchain
image (`VK_KHR_swapchain_mutable_format`):

| Metric | NO-WARP | FULL-WARP | Delta |
|---|---|---|---|
| Avg FPS | 104.0 | 103.5 | -0.5 FPS (-0.5%) |
| 1% low FPS | 91.8 | 91.5 | -0.3 FPS (-0.3%) |
| Median frame time | 9.663 ms | 9.745 ms | +0.083 ms |
| p95 / p99 frame time | 10.582 / 10.898 ms | 10.520 / 10.929 ms | -0.062 / +0.031 ms |
| GPU busy (median) | 9.675 ms | 9.773 ms | +0.098 ms |
| PresentMon input-to-photon (median) | 15.723 ms | 15.917 ms | +0.194 ms |

PresentMon measures OS input to scanout. Optical camera-to-photon
latency needs a high-speed camera or LDAT.
