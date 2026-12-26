# Vulkan explicit layer (`VK_LAYER_WARPPULSE_late_warp`)

Tests WarpPulse Pass 3 on closed-source Vulkan applications without
modifying game files or adding global registry entries.

## Build (Windows x64)

```powershell
cmd /c ""C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvarsall.bat" x64 && cl.exe /nologo /O2 /EHsc /std:c++20 /LD /I"C:\VulkanSDK\1.4.341.0\Include" vk_layer_warppulse.cpp /Fe:VkLayer_warppulse.dll user32.lib"
```

Place `warppulse.dll` and `shaders/` next to `VkLayer_warppulse.dll`
and `VkLayer_warppulse.json`.

## Usage

Enable the layer per process with environment variables:

```powershell
$env:VK_ADD_LAYER_PATH = "C:\path\to\vk_layer"
$env:VK_INSTANCE_LAYERS = "VK_LAYER_WARPPULSE_late_warp"
$env:WARPPULSE_CS2_ENABLED = "1"
$env:WARPPULSE_CS2_SENS = "1.0"
& "C:\path\to\app.exe"
```

Press `F9` in-game to toggle WarpPulse on or off.

## Safeguards

- **sRGB direct storage:** Enables `VK_KHR_swapchain_mutable_format`
  when supported, sets `VK_SWAPCHAIN_CREATE_MUTABLE_FORMAT_BIT_KHR`
  with a `VkImageFormatListCreateInfo` listing `{SRGB, UNORM}`, and
  creates `_UNORM` storage views for zero-blit writes.
- **Mouse capture detection:** Reads relative mouse deltas through a
  `WH_MOUSE_LL` low-level hook (so games that own
  `RegisterRawInputDevices` do not override the layer) when the game
  window is foreground and the cursor is either hidden
  (`CURSOR_SHOWING == 0`) or clipped inside the desktop
  (`GetClipCursor`).
- **Telemetry:** Logs `warped`, `maxYaw`, `maxPitch`, `rawEv`,
  `hidden`, and `clipped` every 600 frames to `warppulse_cs2.log` (or
  `WARPPULSE_CS2_LOG`).
- **Anti-cheat guard:** On `cs2.exe`, the layer disables itself and
  passes every Vulkan call through unchanged unless `-insecure` is
  present on the command line. Use only for offline testing.
