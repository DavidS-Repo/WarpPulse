# sdk_minimal - C99 single-header SDK example

Minimal C99 program that loads `warppulse.dll` using
`warppulse/include/warppulse_sdk.h` with no Vulkan or D3D12 headers.
`example_frame_hook` in `main.c` shows the 3-call Vulkan integration
(`CreateVk`, `SubmitVkAsync`, and `DestroyVk`).

## Build and run

```powershell
cmake -S samples\sdk_minimal -B samples\sdk_minimal\build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build samples\sdk_minimal\build
.\samples\sdk_minimal\build\sdk_minimal.exe build\out\dist\warppulse.dll
```
