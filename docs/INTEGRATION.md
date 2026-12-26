# Integration

## Quick integration (single-header SDK)

Include `warppulse/include/warppulse_sdk.h` (pure C99 and C++). No
`<vulkan/vulkan.h>` or `<d3d12.h>` header is required. Define
`WARPPULSE_SDK_DYNAMIC` on Windows to load `warppulse.dll` without an
import library.

```c
#define WARPPULSE_SDK_DYNAMIC
#include "warppulse_sdk.h"

WarpPulseSdkApi wp;
WarpPulse_LoadSdk(NULL, &wp);          // loads warppulse.dll next to the exe
WarpPulseHandle ctx = wp.CreateVk(&ci); // shaderDir = NULL auto-locates shaders/

// Once per frame before vkQueuePresentKHR:
wp.SubmitVkAsync(ctx, &fi, frameSlot, (void**)&renderedSemaphore);

// On shutdown:
wp.DestroyVk(ctx);
WarpPulse_UnloadSdk(&wp);
```

Exported SDK functions:

- **Vulkan**: `WarpPulse_CreateVk`, `WarpPulse_RecordVk`,
  `WarpPulse_SubmitVkAsync`, `WarpPulse_DestroyVk`
- **D3D12**: `WarpPulse_CreateD3D12`, `WarpPulse_RecordD3D12`,
  `WarpPulse_DestroyD3D12`
- **Diagnostics**: `WarpPulse_SdkGetLastError`

Defaults:

- `shaderDir = NULL` resolves `shaders\` next to `warppulse.dll`.
- Non-NULL `swapchainView` (created with `VK_IMAGE_USAGE_STORAGE_BIT`)
  enables zero-blit direct writes to the swapchain image. For sRGB
  swapchains (`VK_FORMAT_R8G8B8A8_SRGB` or `VK_FORMAT_B8G8R8A8_SRGB`),
  enable `VK_KHR_swapchain_mutable_format`, set
  `VK_SWAPCHAIN_CREATE_MUTABLE_FORMAT_BIT_KHR`, pass a
  `VkImageFormatListCreateInfo` listing both the sRGB and `_UNORM`
  formats, and create the storage `VkImageView` with the `_UNORM`
  format.
- When `swapchainView == NULL`, the SDK allocates a fallback
  `VK_FORMAT_R16G16B16A16_SFLOAT` intermediate image (`8 B/px`) and
  blits to the swapchain.
- `depthView = NULL` (or `depthResource = NULL`) sets an internal
  constant-depth flag (`0.5f`) to skip per-pixel depth texture fetches
  while keeping a 1x1 descriptor bound for validation.

## Low-level feature API

### Ship the DLLs

Copy from `build\out\dist\`:

```
warppulse.dll
warppulse_warp_plugin.dll
warppulse_predict_plugin.dll
warppulse_amd.dll          (optional; C-ABI probe)
shaders\                  (per-arch .dxil / .spv + arch_manifest.json)
include\*.h               (headers)
```

Load with `LoadLibrary` and `LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR`.

### Init (once)

```cpp
// D3D12
WarpPulse_InitExternalD3D12(device, queue, shaderDir);
// D3D11-on-12
WarpPulse_InitExternalD3D11(device, queue, d3d11Device, d3d11Context, shaderDir);
// Vulkan
WarpPulse_InitExternalVulkan(physicalDevice, device, queue, queueFamily, shaderDir);
```

The backend probes the GPU (PCI ID, feature probing), picks a
shader variant (`gfx12`/`gfx11`/`gfx10`/`gfx9` per
`arch_manifest.json`), and reports `arch()`, `archName()`, and
`waveSizeFor()`.

### Create a feature (once)

```cpp
WarpPulse_CreateFeature(15 /*WarpPulse*/, &params, &handle);
```

`params` must answer `WPParameter::GetByName` for:

| Key | Type | Meaning |
|---|---|---|
| `WarpPulse.Output.Width` / `.Height` | int32 | Output resolution |
| `HudlessColor` | pointer | World-only colour texture |
| `Depth` | pointer | Depth texture |
| `Output` | pointer | Output texture |
| `UIColorAlpha` | pointer | UI colour/alpha texture |
| `NoWarpMask` | pointer | Pixels that must not warp |
| `WarpPulse.WorldToViewMatrix` | pointer | Newest camera matrix (B) |
| `WarpPulse.ViewToClipMatrix` | pointer | Projection matrix |
| `WarpPulse.PrevRenderedWorldToViewMatrix` | pointer | Matrix used when rendering (A) |
| `WarpPulse.PrevRenderedViewToClipMatrix` | pointer | Previous projection |
| `WarpPulse.DepthInverted` | int32 | 1 if depth is inverted |
| `WarpPulse.IsRenderedFrame` | int32 | 1 = rendered frame (Pass 2), 0 = warp frame |

### Evaluate (each frame)

```cpp
WarpPulse_EvaluateFeatureNative(cmdList, handle, &params, bindings);
```

The backend dispatches Pass 0, a barrier, then Pass 1 on the
command list (Pass 2 or 3 as appropriate). Use a 5 s fence
timeout. The scatter buffer is an 8x8 micro-tiled 64-bit structured buffer;
do not use 2D 64-bit image atomics.

### Release and shutdown

```cpp
WarpPulse_ReleaseFeature(handle);
WarpPulse_Shutdown();
```

## AMD probe (optional)

```cpp
WarpPulseAmd_Init(shaderDir);          // 1 on success
WarpPulseAmd_GetArchName();            // e.g. "Rdna4_Gfx12"
WarpPulseAmd_GetWaveSize();            // 64 on RDNA 4, 32 otherwise
WarpPulseAmd_Shutdown();
```

## Emulation (testing only)

Set `WARPPULSE_EMULATE_GFX=gfx9|gfx10|gfx11|gfx12|generic` before init to
force a shader variant on real hardware. This proves variant load
and dispatch. Driver behaviour on RDNA 1/2/3 is untested on hardware.

## Samples

- `samples/dist_consumer` — consumer of `dist\` only.
- `samples/present_loop` — windowed flip-model present loop.
- `tools/vk_layer` — explicit Vulkan layer (`VK_LAYER_WARPPULSE_late_warp`) for testing closed-source Vulkan apps without engine integration.
