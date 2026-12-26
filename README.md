# WarpPulse

[![Build and test](https://github.com/DavidS-Repo/WarpPulse/actions/workflows/build.yml/badge.svg)](https://github.com/DavidS-Repo/WarpPulse/actions/workflows/build.yml)

Late warp for AMD, NVIDIA, and Intel GPUs. D3D12, D3D11-on-12, and Vulkan 1.3.
Written from scratch in C++20 and HLSL.

## What it does

Late warp separates render time from display time. The game renders
with the camera matrix from render time. Just before present, the
newest camera matrix is applied instead. The frame on screen shows
where the player is looking now, not where they looked when the frame
was rendered. Input-to-photon latency drops by the render-to-present
gap.

On an RX 9070 XT at 1440p, Pass 3 takes `0.065 ms` on D3D12 (`0.074 ms` on Vulkan; `0.3%` FPS cost over 5 minutes in Quake II RTX, `0.8%` in vkQuake) and Pass 0+1 takes `0.201 ms` on Vulkan (`0.071 ms` D3D12 / `0.065 ms` Vulkan at 1080p).
Because it runs after rendering finishes, it stacks with render-queue
reducers such as AMD Anti-Lag 2, NVIDIA Reflex, and Intel XeLL.

## Quick start

Download the latest Windows x64 zip from
[Releases](https://github.com/DavidS-Repo/WarpPulse/releases), place
`warppulse.dll` and `shaders/` next to your executable, and include
[warppulse_sdk.h](warppulse/include/warppulse_sdk.h):

```c
#define WARPPULSE_SDK_DYNAMIC
#include "warppulse_sdk.h"

WarpPulseSdkApi wp;
WarpPulse_LoadSdk(NULL, &wp);

WarpPulseHandle ctx = wp.CreateVk(&ci);          /* or CreateD3D12 */
wp.SubmitVkAsync(ctx, &fi, slot, &renderedSem);  /* or RecordVk / RecordD3D12 */
wp.DestroyVk(ctx);
```

What your engine provides per frame:

- Swapchain color image (and view or state)
- Camera delta since render time (`deltaYawDeg`, `deltaPitchDeg`,
  `deltaRollDeg`, or a 4x4 `camRelMatrix` with
  `WARPPULSE_FLAG_USE_MATRIX4X4`)
- Depth buffer (optional on Pass 3, used on Pass 0+1 scatter)
- Optional UI overlay, motion vectors, and no-warp mask

See the [integration guide](docs/INTEGRATION.md) for D3D12 and Vulkan
setup details. The low-level feature API (`WarpPulse_InitExternal*`,
`WarpPulse_CreateFeature`, `WarpPulse_EvaluateFeatureNative`) is also
exported from `warppulse.dll`.

## Passes

Four HLSL compute passes in `warppulse_core/kernels/shaders/`:

| Pass | File | Role |
|---|---|---|
| 0 | `pass0_depth_scatter` | Scatter depth pixels by the A-to-B camera delta. 64-bit `InterlockedMax` on an 8x8 micro-tiled buffer with a 15-bit generation tag (bits 49-63). No per-frame buffer clear. |
| 1 | `pass1_gather_inpaint_composite` | Gather the warped image, fill holes, composite UI. Includes a wave-level fast path for tiles with no holes. |
| 2 | `pass2_passthrough_composite` | Passthrough plus UI when no warp is needed. |
| 3 | `pass3_fast_single_gather` | Single gather for small deltas. Writes directly to the swapchain image when `shaderStorageImageWriteWithoutFormat` is enabled. |

## Supported architectures

| GPU architecture | Shader tier | Wave / warp | Hardware tested |
|---|---|---:|---|
| AMD RDNA 4 (`gfx12`, RX 9000) | `gfx12` | 64 | Yes (RX 9070 XT) |
| AMD RDNA 3 (`gfx11`, RX 7000) | `gfx11` | 32 | Not yet |
| AMD RDNA 2 (`gfx10`, RX 6000) | `gfx10` | 32 | Not yet |
| AMD RDNA 1 (`gfx9`, RX 5000) | `gfx9` | 32 | Not yet |
| NVIDIA Pascal (`sm_61`, GTX 10 series) | `generic` | 32 | Not yet |
| NVIDIA Turing (`sm_75`, RTX 20 / GTX 16) | `generic` | 32 | Not yet |
| NVIDIA Ampere (`sm_86`, RTX 30 series) | `generic` | 32 | Not yet |
| NVIDIA Ada (`sm_89`, RTX 40 series) | `generic` | 32 | Not yet |
| NVIDIA Blackwell (`sm_120`, RTX 50 series) | `generic` | 32 | Not yet |
| Intel DG1 (`Xe-LP`, Iris Xe MAX / Desktop) | `generic` | 8-32 | Not yet |
| Intel Arc Alchemist (`Xe-HPG`, A-series) | `generic` | 8-32 | Not yet |
| Intel Arc Battlemage (`Xe2-HPG`, B-series) | `generic` | 16-32 | Not yet |

`dxc` compiles each pass per tier (`cs_6_6` DXIL, `vulkan1.2` or
`vulkan1.3` SPIR-V). The host picks the variant from PCI ID and
runtime feature probing (`shaderInt64`, `shaderBufferInt64Atomics`,
`shaderStorageImageWriteWithoutFormat`). All NVIDIA 10-50 series and
Intel discrete GPUs (DG1, Arc A-series, Arc B-series) use the
`generic` tier with zero CUDA dependency.

Reports from untested GPUs are welcome. Open an issue with your
`gpu_bench_tests` output or [Quake II RTX](tools/README.md) PresentMon
results.

## Build

Visual Studio 2022 BuildTools (MSVC x64), CMake 3.20+, Ninja, and
the Vulkan SDK at `C:\VulkanSDK\1.4.341.0`.

```powershell
cmd /c ""C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvarsall.bat" x64 && cmake -S build -B build\out -G Ninja -DCMAKE_BUILD_TYPE=Release"
ninja -C build\out
ctest --test-dir build\out --output-on-failure
ninja -C build\out warppulse_dist
```

Output: four DLLs in `build\out\dist\` — `warppulse.dll`,
`warppulse_warp_plugin.dll`, `warppulse_predict_plugin.dll`, and
`warppulse_amd.dll` (C-ABI probe).

## Docs and samples

- [Integration guide](docs/INTEGRATION.md)
- [Architecture and benchmarks](docs/ARCHITECTURE.md)
- [Single-header C99/C++ SDK](warppulse/include/warppulse_sdk.h)
- [Minimal C99 sample](samples/sdk_minimal/README.md)
- [dist consumer sample](samples/dist_consumer/README.md)
- [Present loop sample](samples/present_loop/README.md)
- [Windows 11 toolchain and Quake II RTX benchmark tools](tools/README.md)

## Layout

```
warppulse/          DLL stack: backends, arch classifier, exports
warppulse_core/     Host contract (79 methods), kernels, HLSL shaders
warppulse_warp/     Warp plugin (16 methods)
warppulse_predict/  Predict plugin (21 methods)
build/              CMakeLists.txt, CTest suite
samples/            sdk_minimal, dist_consumer, present_loop
docs/               Integration and architecture guides
tools/              Windows 11 tool installer and Q2RTX A/B bench setup
```

## License

Apache-2.0 — see [LICENSE](LICENSE) and [NOTICE](NOTICE).
