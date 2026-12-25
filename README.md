# WarpPulse

Late warp for AMD GPUs. D3D12, D3D11-on-12, and Vulkan 1.3.
Written from scratch in C++20 and HLSL.

## What it does

Late warp separates render time from display time. The game renders
with the camera matrix from render time. Just before present, the
newest camera matrix is applied instead. The frame on screen shows
where the player is looking now, not where they looked when the frame
was rendered. Input-to-photon latency drops by the render-to-present
gap.

## Passes

Four HLSL compute passes in `warppulse_core/kernels/shaders/`:

| Pass | File | Role |
|---|---|---|
| 0 | `pass0_depth_scatter` | Scatter depth pixels by the A-to-B camera delta. 64-bit `InterlockedMax` on an 8x8 micro-tiled buffer with a 15-bit generation tag (bits 49-63). No per-frame buffer clear. |
| 1 | `pass1_gather_inpaint_composite` | Gather the warped image, fill holes, composite UI. Includes a wave-level fast path for tiles with no holes. |
| 2 | `pass2_passthrough_composite` | Passthrough plus UI when no warp is needed. |
| 3 | `pass3_fast_single_gather` | Single gather for small deltas. Writes directly to the swapchain image when `shaderStorageImageWriteWithoutFormat` is enabled. |

`dxc` compiles each pass per GPU architecture (gfx9/10/11/12):
`cs_6_6` DXIL, SPIR-V vulkan1.2 or vulkan1.3. The host picks the
variant by PCI ID and feature probing.

## Supported architectures

| Tier | Architecture | Wave size | DXIL | SPIR-V | Test status |
|---|---|---:|---|---|---|
| `gfx12` | RDNA 4 | 64 | `cs_6_6` | `vulkan1.3` | Measured on RX 9070 XT |
| `gfx11` | RDNA 3 | 32 | `cs_6_6` | `vulkan1.3` | Compile- and emulation-tested |
| `gfx10` | RDNA 2 | 32 | `cs_6_6` | `vulkan1.2` | Compile- and emulation-tested |
| `gfx9` | RDNA 1 | 32 | `cs_6_6` | `vulkan1.2` | Compile- and emulation-tested |

`dxc` compiles each pass per architecture tier. The host selects the
variant at init from PCI ID and feature probing.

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

## Use

See the [integration guide](docs/INTEGRATION.md). The quickest path is
the single-header C99/C++ SDK in
[warppulse_sdk.h](warppulse/include/warppulse_sdk.h) (3 calls):

1. `WarpPulse_CreateVk` or `WarpPulse_CreateD3D12`
2. `WarpPulse_SubmitVkAsync`, `WarpPulse_RecordVk`, or `WarpPulse_RecordD3D12`
3. `WarpPulse_DestroyVk` or `WarpPulse_DestroyD3D12`

The low-level feature API (`WarpPulse_InitExternal*`,
`WarpPulse_CreateFeature`, `WarpPulse_EvaluateFeatureNative`) is also
exported from `warppulse.dll`.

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

MIT + NO CLAUDE (MITNC-1.0) — see [LICENSE](LICENSE).
