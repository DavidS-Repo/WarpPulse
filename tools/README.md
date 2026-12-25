# Quake II RTX benchmark tools

Scripts to build a local `NO-WARP` vs `FULL-WARP` PresentMon A/B test
suite from the free Steam version of Quake II RTX (`NVIDIA/Q2RTX`
`v1.8.1`). No game assets or compiled binaries are stored here.

## Requirements (Windows 11)

- Git for Windows
- CMake 3.20+
- Ninja
- Visual Studio 2022 Build Tools (C++ desktop workload)
- Vulkan SDK
- Intel PresentMon Console (for ETW frame capture)
- Quake II RTX installed from Steam

## 1. Install build tools

```powershell
powershell -ExecutionPolicy Bypass -File tools\install_build_tools.ps1
```

Open a new terminal afterward so `PATH` and `VULKAN_SDK` update. Pass
`-SkipPresentMon` to skip Intel PresentMon Console.

## 2. Build WarpPulse

```powershell
cmake -S build -B build\out -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build\out --target warppulse_dist
```

## 3. Build the Quake II RTX A/B folder

```powershell
powershell -ExecutionPolicy Bypass -File tools\setup_q2rtx_bench.ps1
```

Optional flags:

- `-SteamDir <path>` if Steam auto-detection misses your library
- `-OutDir <path>` (default: `q2rtx_bench\` in the repo root)
- `-DistDir <path>` (default: `build\out\dist`)
- `-KeepBuild` to keep `_src\` and `_build\` after finishing

The script clones `NVIDIA/Q2RTX` `v1.8.1`, builds `q2rtx_nowarp.exe`,
applies `tools\q2rtx_warppulse.patch`, builds `q2rtx_fullwarp.exe`,
copies the game data from Steam (leaving the Steam folder untouched),
and writes `run_ab_presentmon.ps1` plus `run_ab_presentmon_admin.bat`.

## 4. Run the A/B capture

Run `q2rtx_bench\run_ab_presentmon_admin.bat`. Results are saved under
`q2rtx_bench\data\run_NNN_YYYY-MM-DD_HH-MM-SS\` (`nowarp.csv`,
`fullwarp.csv`, `SUMMARY.txt`) and `q2rtx_bench\data\LATEST.txt`.
