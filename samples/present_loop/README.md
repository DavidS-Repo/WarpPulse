# present_loop - windowed flip-model present-loop sample

Compiles against `dist\include\` with no internal headers or static
libraries. Loads the 3 DLLs from `<dist-dir>`, presents animated frames
through a flip-model swapchain, and calls
`WarpPulse_Predict_PushCameraAndPredict` plus `WarpPulse_Warp_Evaluate`
every frame against a 256x144 GPU scene.

## Build

Run from the repository root:

```powershell
cmake -S samples\present_loop -B samples\present_loop\build -G Ninja -DCMAKE_BUILD_TYPE=Release -DWARPPULSE_DIST_DIR=build\out\dist
ninja -C samples\present_loop\build
```

## Run

```powershell
present_loop.exe [--dist-dir <path>] [--headless-frames N] [--frames N]
 [--width W] [--height H] [--vulkan] [--d3d11] [--no-stack] [--help]
```

Interactive: `Esc` quits, `R` resets yaw; the title bar shows frame
time, predicted yaw, active pass, and resolution. Headless mode runs N
frames with a mid-run resize (640x360 -> 800x450) and exits.

## Verified (RX 9070 XT)

| Mode | Checks |
|---|---:|
| D3D12 `--headless-frames 12` | 22/22 |
| `--d3d11 --headless-frames 12` | 25/25 |
| `--vulkan --headless-frames 12` | 25/25 |
| `--headless-frames 6 --no-stack` | 8/8 |
