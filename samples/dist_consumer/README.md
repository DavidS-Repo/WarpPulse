# dist_consumer - standalone out-of-tree `dist\` sample

Minimal C++20 consumer that builds and runs against the `dist\` bundle
(`dist\include\`, the 3 DLLs, and `dist\shaders\`). It does not include
internal headers or link static libraries. It runs a multi-frame compute
loop on a caller-owned device and queue (D3D12, D3D11-on-12, or
Vulkan 1.3).

## Build and run

Run from the repository root:

```powershell
$dist = (Resolve-Path "build\out\dist").Path
$sample = (Resolve-Path "samples\dist_consumer").Path
cmd /c '"C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvarsall.bat" x64 >nul && cmake -S "'$sample'" -B "'$sample'\build" -G Ninja -DWARPPULSE_DIST_DIR="'$dist'" && cmake --build "'$sample'\build"'
& "$sample\build\dist_consumer.exe" --dist-dir $dist --frames 6
```

Options: `--vulkan`, `--d3d11`, `--stack` (live
`WarpPulse_Predict_PushCameraAndPredict` before each evaluate),
`--telemetry` / `--telemetry-file <path>` (per-frame CSV),
`--resize-stress` (18-frame subrect stress), `--help`. Unknown arguments
exit 2; a missing dist DLL exits 1. Set
`$env:WARPPULSE_D3D12_DEBUG = '1'` to check for 0 D3D12 debug layer
errors.

## Verified (RX 9070 XT)

| Mode | Checks |
|---|---:|
| D3D12 `--frames 6` | 19/19 |
| `--d3d11 --frames 6` | 21/21 |
| `--vulkan --frames 6` | 20/20 |
| `--frames 6 --stack --telemetry` | 20/20 |
| `--resize-stress --stack` (D3D12 / D3D11 / Vulkan) | 20/20, 22/22, 21/21 |
