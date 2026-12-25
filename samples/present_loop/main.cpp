#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#define VK_USE_PLATFORM_WIN32_KHR
#include <windows.h>
#include <d3d11.h>
#include <d3d11on12.h>
#include <d3d12.h>
#include <d3d12sdklayers.h>
#include <dxgi1_4.h>
#include <wrl/client.h>
#include <vulkan/vulkan.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <string>
#include <vector>
#include "warppulse_backend_d3d12.h"
#include "warppulse_backend_vulkan.h"
#include "warppulse_gpu_constants.h"
#include "warppulse_exports.h"
#include "warppulse_warp_plugin_exports.h"
#include "warppulse_predict_plugin_exports.h"
using Microsoft::WRL::ComPtr;
namespace fs = std::filesystem;
namespace {
int g_checks = 0;
int g_failures = 0;
#define CHECK(cond, msg) \
 do { \
 ++g_checks; \
 if (!(cond)) { \
 ++g_failures; \
 std::printf(" FAIL %s:%d: %s\n", __FILE__, __LINE__, (msg)); \
 } \
 } while (0)
bool g_quitRequested = false;
std::vector<double> g_frameMs;
bool g_resetYaw = false;
struct ParamEntry { std::string key; int32_t i32 = 0; void* ptr = nullptr; int kind = 0; };
struct ConsumerWPParameter {
 virtual ~ConsumerWPParameter() = default;
 virtual int GetByName(const char* name, void* out) = 0;
};
struct DemoParams final : ConsumerWPParameter {
 std::vector<ParamEntry> entries;
 ParamEntry* find(const char* name) {
 for (auto& e : entries) if (e.key == name) return &e;
 return nullptr;
 }
 void setI32(const char* name, int32_t v) {
 if (auto* e = find(name)) { e->i32 = v; e->kind = 1; return; }
 entries.push_back(ParamEntry{name, v, nullptr, 1});
 }
 void setPtr(const char* name, void* v) {
 if (auto* e = find(name)) { e->ptr = v; e->kind = 4; return; }
 entries.push_back(ParamEntry{name, 0, v, 4});
 }
 int GetByName(const char* name, void* out) override {
 auto* e = find(name);
 if (!e) return 0;
 if (e->kind == 1) { *static_cast<int32_t*>(out) = e->i32; return 1; }
 if (e->kind == 4) { *static_cast<void**>(out) = e->ptr; return 1; }
 return 0;
 }
};
using FnPredictInit = decltype(&WarpPulse_Predict_InitContext);
using FnPredictGetShared = decltype(&WarpPulse_Predict_GetInternalSharedData);
using FnPredictShutdown = decltype(&WarpPulse_Predict_ShutdownContext);
using FnPredictPredict = int32_t (*)(uint32_t, const float*, const float*, const float*, float*);
using FnLwInit = decltype(&WarpPulse_Warp_InitContext);
using FnLwEvaluate = decltype(&WarpPulse_Warp_Evaluate);
using FnLwGetStats = decltype(&WarpPulse_Warp_GetStats);
using FnLwShutdown = decltype(&WarpPulse_Warp_ShutdownContext);
using FnWpInitExtD3D12 = decltype(&WarpPulse_InitExternalD3D12);
using FnWpInitExtD3D11 = decltype(&WarpPulse_InitExternalD3D11);
using FnWpInitExtVk = decltype(&WarpPulse_InitExternalVulkan);
using FnWpCreate = decltype(&WarpPulse_CreateFeature);
using FnWpEvalNative = decltype(&WarpPulse_EvaluateFeatureNative);
using FnWpRelease = decltype(&WarpPulse_ReleaseFeature);
using FnWpShutdown = decltype(&WarpPulse_Shutdown);
FnWpEvalNative g_fnWpEvalNative = nullptr;
DemoParams* g_evalParams = nullptr;
const void* g_evalBindings = nullptr;
uint32_t EvalCallbackTrampoline(void* cmdList, void* handle, const char* ) {
 if (!g_fnWpEvalNative || !g_evalParams || !g_evalBindings) return 1u;
 return g_fnWpEvalNative(cmdList, handle, g_evalParams, g_evalBindings);
}
void SetIdentity(float m[16]) {
 for (int i = 0; i < 16; ++i) m[i] = (i % 5 == 0) ? 1.0f : 0.0f;
}
void MakeYaw(float rad, float m[16]) {
 SetIdentity(m);
 const float c = std::cos(rad), s = std::sin(rad);
 m[0] = c; m[2] = s; m[8] = -s; m[10] = c;
}
void MakePerspective(float m[16], uint32_t w, uint32_t h) {
 std::memset(m, 0, sizeof(float) * 16);
 const float aspect = (h > 0u) ? (static_cast<float>(w) / static_cast<float>(h)) : (16.0f / 9.0f);
 m[0] = 1.0f / std::clamp(aspect, 0.25f, 4.0f);
 m[5] = 1.0f;
 m[10] = 100.0f / 99.9f;
 m[11] = 1.0f;
 m[14] = -10.0f / 99.9f;
}
float ExtractYawDeg(const float m[16]) {
 return std::atan2(m[2], m[0]) * 180.0f / 3.14159265358979323846f;
}
const char* WarpPassForMode(int mode, float yawDeg) {
 if (mode == 0) return "Pass 2";
 return yawDeg < 2.0f ? "Pass 3" : "Pass 0+1";
}
struct StackStats { int32_t pclMarkers = 0; int32_t fenceWaits = 0; int32_t wpEvals = 0; uint32_t hasPredict = 0u; };
uint32_t AlignUp(uint32_t v, uint32_t a) { return (v + a - 1u) / a * a; }
struct GpuScene {
 uint32_t w = 256u, h = 144u;
 ComPtr<ID3D12Resource> hudless, ui, depth, mv, mask, output;
 ComPtr<ID3D12Resource> stgHud, stgUi, stgDep, stgMv, stgMask;
 uint32_t pitchHud = 0, pitchUi = 0, pitchDep = 0, pitchMv = 0, pitchMask = 0;
 bool Create(ID3D12Device* dev) {
 auto makeTex = [&](DXGI_FORMAT fmt, D3D12_RESOURCE_FLAGS flags, D3D12_RESOURCE_STATES state,
 ComPtr<ID3D12Resource>& out) {
 D3D12_HEAP_PROPERTIES hp{}; hp.Type = D3D12_HEAP_TYPE_DEFAULT;
 D3D12_RESOURCE_DESC rd{}; rd.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
 rd.Width = w; rd.Height = h; rd.DepthOrArraySize = 1; rd.MipLevels = 1;
 rd.Format = fmt; rd.SampleDesc.Count = 1; rd.Flags = flags;
 return SUCCEEDED(dev->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &rd, state, nullptr, IID_PPV_ARGS(&out)));
 };
 auto makeBuf = [&](D3D12_RESOURCE_STATES state, uint32_t bpp, uint32_t& pitch, ComPtr<ID3D12Resource>& out) {
 pitch = AlignUp(w * bpp, D3D12_TEXTURE_DATA_PITCH_ALIGNMENT);
 D3D12_HEAP_PROPERTIES hp{}; hp.Type = D3D12_HEAP_TYPE_UPLOAD;
 D3D12_RESOURCE_DESC rd{}; rd.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
 rd.Width = static_cast<UINT64>(pitch) * h; rd.Height = 1; rd.DepthOrArraySize = 1; rd.MipLevels = 1;
 rd.SampleDesc.Count = 1; rd.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
 return SUCCEEDED(dev->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &rd, state, nullptr, IID_PPV_ARGS(&out)));
 };
 return makeTex(DXGI_FORMAT_R32G32B32A32_FLOAT, D3D12_RESOURCE_FLAG_NONE, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE, hudless) &&
 makeTex(DXGI_FORMAT_R32G32B32A32_FLOAT, D3D12_RESOURCE_FLAG_NONE, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE, ui) &&
 makeTex(DXGI_FORMAT_R32_FLOAT, D3D12_RESOURCE_FLAG_NONE, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE, depth) &&
 makeTex(DXGI_FORMAT_R32G32_FLOAT, D3D12_RESOURCE_FLAG_NONE, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE, mv) &&
 makeTex(DXGI_FORMAT_R8_UINT, D3D12_RESOURCE_FLAG_NONE, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE, mask) &&
 makeTex(DXGI_FORMAT_R32G32B32A32_FLOAT, D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS, D3D12_RESOURCE_STATE_UNORDERED_ACCESS, output) &&
 makeBuf(D3D12_RESOURCE_STATE_GENERIC_READ, 16u, pitchHud, stgHud) &&
 makeBuf(D3D12_RESOURCE_STATE_GENERIC_READ, 16u, pitchUi, stgUi) &&
 makeBuf(D3D12_RESOURCE_STATE_GENERIC_READ, 4u, pitchDep, stgDep) &&
 makeBuf(D3D12_RESOURCE_STATE_GENERIC_READ, 8u, pitchMv, stgMv) &&
 makeBuf(D3D12_RESOURCE_STATE_GENERIC_READ, 1u, pitchMask, stgMask);
 }
 void FillAndUpload(ID3D12GraphicsCommandList* cmd) {
 uint8_t *pHud = nullptr, *pUi = nullptr, *pDep = nullptr, *pMv = nullptr, *pMask = nullptr;
 stgHud->Map(0, nullptr, reinterpret_cast<void**>(&pHud));
 stgUi->Map(0, nullptr, reinterpret_cast<void**>(&pUi));
 stgDep->Map(0, nullptr, reinterpret_cast<void**>(&pDep));
 stgMv->Map(0, nullptr, reinterpret_cast<void**>(&pMv));
 stgMask->Map(0, nullptr, reinterpret_cast<void**>(&pMask));
 for (uint32_t y = 0; y < h; ++y) {
 auto* rHud = reinterpret_cast<float*>(pHud + static_cast<size_t>(y) * pitchHud);
 auto* rUi = reinterpret_cast<float*>(pUi + static_cast<size_t>(y) * pitchUi);
 auto* rDep = reinterpret_cast<float*>(pDep + static_cast<size_t>(y) * pitchDep);
 auto* rMv = reinterpret_cast<float*>(pMv + static_cast<size_t>(y) * pitchMv);
 auto* rMask = pMask + static_cast<size_t>(y) * pitchMask;
 for (uint32_t x = 0; x < w; ++x) {
 const bool fg = (x >= w / 3u && x < (2u * w) / 3u && y >= h / 3u && y < (2u * h) / 3u);
 rHud[x * 4 + 0] = fg ? 0.90f : 0.20f; rHud[x * 4 + 1] = fg ? 0.45f : 0.35f;
 rHud[x * 4 + 2] = fg ? 0.15f : 0.55f; rHud[x * 4 + 3] = 1.0f;
 rDep[x] = fg ? 0.85f : 0.25f;
 rMv[x * 2 + 0] = fg ? 4.0f : 0.0f; rMv[x * 2 + 1] = 0.0f;
 if (y < 16u && x < 64u) {
 rUi[x * 4 + 0] = 0.1f; rUi[x * 4 + 1] = 0.9f; rUi[x * 4 + 2] = 0.4f; rUi[x * 4 + 3] = 0.5f;
 rMask[x] = 1u;
 } else {
 rUi[x * 4 + 0] = 0.0f; rUi[x * 4 + 1] = 0.0f; rUi[x * 4 + 2] = 0.0f; rUi[x * 4 + 3] = 0.0f;
 rMask[x] = 0u;
 }
 }
 }
 stgHud->Unmap(0, nullptr); stgUi->Unmap(0, nullptr); stgDep->Unmap(0, nullptr);
 stgMv->Unmap(0, nullptr); stgMask->Unmap(0, nullptr);
 ID3D12Resource* texs[5] = {hudless.Get(), ui.Get(), depth.Get(), mv.Get(), mask.Get()};
 ID3D12Resource* stgs[5] = {stgHud.Get(), stgUi.Get(), stgDep.Get(), stgMv.Get(), stgMask.Get()};
 DXGI_FORMAT fmts[5] = {DXGI_FORMAT_R32G32B32A32_FLOAT, DXGI_FORMAT_R32G32B32A32_FLOAT,
 DXGI_FORMAT_R32_FLOAT, DXGI_FORMAT_R32G32_FLOAT, DXGI_FORMAT_R8_UINT};
 uint32_t pitches[5] = {pitchHud, pitchUi, pitchDep, pitchMv, pitchMask};
 D3D12_RESOURCE_BARRIER bToDst[5]{}, bToSrv[5]{};
 for (int i = 0; i < 5; ++i) {
 bToDst[i].Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
 bToDst[i].Transition = {texs[i], D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES,
 D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_COPY_DEST};
 bToSrv[i].Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
 bToSrv[i].Transition = {texs[i], D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES,
 D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE};
 }
 cmd->ResourceBarrier(5, bToDst);
 for (int i = 0; i < 5; ++i) {
 D3D12_TEXTURE_COPY_LOCATION dst{}; dst.pResource = texs[i];
 dst.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
 D3D12_TEXTURE_COPY_LOCATION src{}; src.pResource = stgs[i];
 src.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
 src.PlacedFootprint.Footprint.Format = fmts[i];
 src.PlacedFootprint.Footprint.Width = w;
 src.PlacedFootprint.Footprint.Height = h;
 src.PlacedFootprint.Footprint.Depth = 1u;
 src.PlacedFootprint.Footprint.RowPitch = pitches[i];
 cmd->CopyTextureRegion(&dst, 0, 0, 0, &src, nullptr);
 }
 cmd->ResourceBarrier(5, bToSrv);
 }
 void Reset() {
 stgMask.Reset(); stgMv.Reset(); stgDep.Reset(); stgUi.Reset(); stgHud.Reset();
 output.Reset(); mask.Reset(); mv.Reset(); depth.Reset(); ui.Reset(); hudless.Reset();
 }
};
struct StackHandles {
 HMODULE hPredict = nullptr, hLw = nullptr, hWp = nullptr;
 FnPredictInit fnPredictInit = nullptr;
 FnPredictGetShared fnPredictShared = nullptr;
 FnPredictShutdown fnPredictShut = nullptr;
 FnPredictPredict fnPredictPredict = nullptr;
 FnLwInit fnLwInit = nullptr;
 FnLwEvaluate fnLwEval = nullptr;
 FnLwGetStats fnLwStats = nullptr;
 FnLwShutdown fnLwShut = nullptr;
 FnWpEvalNative fnWpEvalNat = nullptr;
 FnWpCreate fnNgxCreate = nullptr;
 FnWpRelease fnNgxRelease = nullptr;
 FnWpShutdown fnWpShut = nullptr;
 void* handle = nullptr;
};
bool LoadStack(const fs::path& distDir, StackHandles& s) {
 const DWORD flags = LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32;
 s.hPredict = LoadLibraryExA((distDir / "warppulse_predict_plugin.dll").string().c_str(), nullptr, flags);
 s.hLw = LoadLibraryExA((distDir / "warppulse_warp_plugin.dll").string().c_str(), nullptr, flags);
 s.hWp = LoadLibraryExA((distDir / "warppulse.dll").string().c_str(), nullptr, flags);
 CHECK(s.hPredict && s.hLw && s.hWp, "Loaded all 3 DLLs from dist dir");
 if (!s.hPredict || !s.hLw || !s.hWp) return false;
 s.fnPredictInit = reinterpret_cast<FnPredictInit>(GetProcAddress(s.hPredict, "WarpPulse_Predict_InitContext"));
 s.fnPredictShared = reinterpret_cast<FnPredictGetShared>(GetProcAddress(s.hPredict, "WarpPulse_Predict_GetInternalSharedData"));
 s.fnPredictShut = reinterpret_cast<FnPredictShutdown>(GetProcAddress(s.hPredict, "WarpPulse_Predict_ShutdownContext"));
 s.fnPredictPredict = reinterpret_cast<FnPredictPredict>(GetProcAddress(s.hPredict, "WarpPulse_Predict_PushCameraAndPredict"));
 s.fnLwInit = reinterpret_cast<FnLwInit>(GetProcAddress(s.hLw, "WarpPulse_Warp_InitContext"));
 s.fnLwEval = reinterpret_cast<FnLwEvaluate>(GetProcAddress(s.hLw, "WarpPulse_Warp_Evaluate"));
 s.fnLwStats = reinterpret_cast<FnLwGetStats>(GetProcAddress(s.hLw, "WarpPulse_Warp_GetStats"));
 s.fnLwShut = reinterpret_cast<FnLwShutdown>(GetProcAddress(s.hLw, "WarpPulse_Warp_ShutdownContext"));
 s.fnNgxCreate = reinterpret_cast<FnWpCreate>(GetProcAddress(s.hWp, "WarpPulse_CreateFeature"));
 s.fnWpEvalNat = reinterpret_cast<FnWpEvalNative>(GetProcAddress(s.hWp, "WarpPulse_EvaluateFeatureNative"));
 s.fnNgxRelease = reinterpret_cast<FnWpRelease>(GetProcAddress(s.hWp, "WarpPulse_ReleaseFeature"));
 s.fnWpShut = reinterpret_cast<FnWpShutdown>(GetProcAddress(s.hWp, "WarpPulse_Shutdown"));
 CHECK(s.fnPredictInit && s.fnPredictShared && s.fnPredictShut && s.fnPredictPredict &&
 s.fnLwInit && s.fnLwEval && s.fnLwStats && s.fnLwShut &&
 s.fnNgxCreate && s.fnWpEvalNat && s.fnNgxRelease && s.fnWpShut,
 "Resolved all 3-DLL stack C-ABI exports");
 g_fnWpEvalNative = s.fnWpEvalNat;
 return s.fnPredictInit && s.fnLwEval && s.fnNgxCreate;
}
void UnloadStack(StackHandles& s) {
 if (s.hWp) { CHECK(FreeLibrary(s.hWp) != 0, "FreeLibrary(warppulse.dll)"); s.hWp = nullptr; }
 if (s.hLw) { CHECK(FreeLibrary(s.hLw) != 0, "FreeLibrary(warppulse_warp_plugin.dll)"); s.hLw = nullptr; }
 if (s.hPredict) { CHECK(FreeLibrary(s.hPredict) != 0, "FreeLibrary(warppulse_predict_plugin.dll)"); s.hPredict = nullptr; }
}
DemoParams MakeStackParams(uint32_t w, uint32_t h, float curMat[16], float perspMat[16], float idMat[16]) {
 DemoParams params;
 params.setI32("WarpPulse.Output.Width", static_cast<int32_t>(w));
 params.setI32("WarpPulse.Output.Height", static_cast<int32_t>(h));
 static uint64_t dummyHud = 1u, dummyDep = 2u, dummyOut = 3u, dummyUi = 4u, dummyMask = 5u;
 params.setPtr("HudlessColor", &dummyHud);
 params.setPtr("Depth", &dummyDep);
 params.setPtr("Output", &dummyOut);
 params.setPtr("UIColorAlpha", &dummyUi);
 params.setPtr("NoWarpMask", &dummyMask);
 params.setPtr("WarpPulse.WorldToViewMatrix", curMat);
 params.setPtr("WarpPulse.ViewToClipMatrix", perspMat);
 params.setPtr("WarpPulse.PrevRenderedViewToClipMatrix", perspMat);
 params.setPtr("WarpPulse.PrevRenderedWorldToViewMatrix", idMat);
 params.setI32("WarpPulse.DepthInverted", 1);
 params.setI32("WarpPulse.IsRenderedFrame", 1);
 return params;
}
LRESULT CALLBACK PresentWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
 if (msg == WM_DESTROY) {
 g_quitRequested = true;
 PostQuitMessage(0);
 return 0;
 }
 if (msg == WM_KEYDOWN) {
 if (wParam == VK_ESCAPE) { g_quitRequested = true; DestroyWindow(hwnd); return 0; }
 if (wParam == 'R') g_resetYaw = true;
 }
 return DefWindowProcW(hwnd, msg, wParam, lParam);
}
HWND CreatePresentWindow(uint32_t w, uint32_t h, bool headless) {
 static bool registered = false;
 if (!registered) {
 WNDCLASSW wc{};
 wc.lpfnWndProc = PresentWndProc;
 wc.hInstance = GetModuleHandleW(nullptr);
 wc.lpszClassName = L"WarpPulsePresentLoop";
 wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
 RegisterClassW(&wc);
 registered = true;
 }
 RECT rc{0, 0, static_cast<LONG>(w), static_cast<LONG>(h)};
 AdjustWindowRect(&rc, WS_OVERLAPPEDWINDOW, FALSE);
 HWND hwnd = CreateWindowExW(0, L"WarpPulsePresentLoop", L"WarpPulse Present Loop",
 WS_OVERLAPPEDWINDOW, 100, 100,
 rc.right - rc.left, rc.bottom - rc.top,
 nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
 if (hwnd && !headless) ShowWindow(hwnd, SW_SHOW);
 return hwnd;
}
void UpdateHud(HWND hwnd, const char* backend, double frameMs, float yawDeg,
 const char* warpPass, uint32_t w, uint32_t h, bool stackOn) {
 if (!hwnd) return;
 wchar_t buf[256]{};
 swprintf_s(buf, L"WarpPulse Present Loop [%S] | %.2f ms | %S | yaw %.2f deg | %ux%u | stack %s | [Esc] Quit [R] Reset yaw",
 backend, frameMs, warpPass, yawDeg, w, h, stackOn ? L"ON" : L"OFF");
 SetWindowTextW(hwnd, buf);
}
bool PumpMessages() {
 MSG msg{};
 while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
 if (msg.message == WM_QUIT) return true;
 TranslateMessage(&msg);
 DispatchMessageW(&msg);
 }
 return g_quitRequested;
}
struct PresentOptions {
 fs::path distDir;
 int headlessFrames = 0;
 uint32_t initW = 640u, initH = 360u;
 bool useVulkan = false, useD3D11 = false, useStack = true, telemetry = false;
};
int RunD3D12Present(const PresentOptions& opts) {
 const bool headless = opts.headlessFrames > 0;
 HWND hwnd = CreatePresentWindow(opts.initW, opts.initH, headless);
 CHECK(hwnd != nullptr, "Created present-loop window (D3D12)");
 if (!hwnd) return 1;
 ComPtr<IDXGIFactory4> factory;
 ComPtr<ID3D12Device> device;
 ComPtr<ID3D12CommandQueue> queue;
 ComPtr<ID3D12CommandAllocator> alloc;
 ComPtr<ID3D12GraphicsCommandList> cmd;
 ComPtr<ID3D12Fence> fence;
 HANDLE fenceEvent = CreateEventW(nullptr, FALSE, FALSE, nullptr);
 UINT64 fenceVal = 0;
 CHECK(SUCCEEDED(CreateDXGIFactory2(0, IID_PPV_ARGS(&factory))), "Created DXGI factory (D3D12)");
 ComPtr<IDXGIAdapter1> adapter;
 bool devOk = false;
 for (UINT i = 0; factory && factory->EnumAdapters1(i, &adapter) != DXGI_ERROR_NOT_FOUND; ++i) {
 DXGI_ADAPTER_DESC1 desc{}; adapter->GetDesc1(&desc);
 if ((desc.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) != 0) { adapter.Reset(); continue; }
 if (SUCCEEDED(D3D12CreateDevice(adapter.Get(), D3D_FEATURE_LEVEL_12_0, IID_PPV_ARGS(&device)))) { devOk = true; break; }
 adapter.Reset();
 }
 CHECK(devOk, "Created caller-owned D3D12 hardware device");
 if (!devOk) return 1;
 D3D12_COMMAND_QUEUE_DESC qd{}; qd.Type = D3D12_COMMAND_LIST_TYPE_DIRECT;
 CHECK(SUCCEEDED(device->CreateCommandQueue(&qd, IID_PPV_ARGS(&queue))) &&
 SUCCEEDED(device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&alloc))) &&
 SUCCEEDED(device->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, alloc.Get(), nullptr, IID_PPV_ARGS(&cmd))) &&
 SUCCEEDED(cmd->Close()) &&
 SUCCEEDED(device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&fence))) && fenceEvent != nullptr,
 "Created D3D12 queue, command list, and fence");
 auto waitFence = [&]() -> bool {
 ++fenceVal;
 if (FAILED(queue->Signal(fence.Get(), fenceVal))) return false;
 if (fence->GetCompletedValue() < fenceVal) {
 if (FAILED(fence->SetEventOnCompletion(fenceVal, fenceEvent))) return false;
 return WaitForSingleObject(fenceEvent, 5000u) == WAIT_OBJECT_0;
 }
 return true;
 };
 uint32_t curW = opts.initW, curH = opts.initH;
 auto createSwapchain = [&](uint32_t w, uint32_t h, ComPtr<IDXGISwapChain1>& sc) -> bool {
 DXGI_SWAP_CHAIN_DESC1 sd{};
 sd.Width = w; sd.Height = h; sd.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
 sd.SampleDesc.Count = 1; sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
 sd.BufferCount = 2; sd.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
 return SUCCEEDED(factory->CreateSwapChainForHwnd(queue.Get(), hwnd, &sd, nullptr, nullptr, &sc));
 };
 ComPtr<IDXGISwapChain1> swapChain;
 CHECK(createSwapchain(curW, curH, swapChain), "Created flip-model DXGI swapchain (D3D12)");
 if (!swapChain) return 1;
 ComPtr<ID3D12DescriptorHeap> rtvHeap;
 D3D12_DESCRIPTOR_HEAP_DESC hd{}; hd.Type = D3D12_DESCRIPTOR_HEAP_TYPE_RTV; hd.NumDescriptors = 2u;
 CHECK(SUCCEEDED(device->CreateDescriptorHeap(&hd, IID_PPV_ARGS(&rtvHeap))), "Created RTV descriptor heap");
 const UINT rtvInc = device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
 auto recreateRtvs = [&]() -> bool {
 for (UINT i = 0; i < 2u; ++i) {
 ComPtr<ID3D12Resource> backBuf;
 if (FAILED(swapChain->GetBuffer(i, IID_PPV_ARGS(&backBuf)))) return false;
 D3D12_CPU_DESCRIPTOR_HANDLE h = rtvHeap->GetCPUDescriptorHandleForHeapStart();
 h.ptr += static_cast<SIZE_T>(i) * rtvInc;
 device->CreateRenderTargetView(backBuf.Get(), nullptr, h);
 }
 return true;
 };
 CHECK(recreateRtvs(), "Created swapchain RTVs");
 StackHandles stack;
 warppulse::wrapper::D3D12NativeResourceBindings nr{};
 GpuScene scene;
 DemoParams params;
 float idMat[16]{}, perspMat[16]{}, curMat[16]{}, prevMat[16]{}, predMat[16]{};
 SetIdentity(idMat); MakePerspective(perspMat, curW, curH); SetIdentity(curMat);
 void* handle = nullptr;
 if (opts.useStack) {
 CHECK(LoadStack(opts.distDir, stack), "Loaded 3-DLL stack for present loop");
 auto fnInitExt = reinterpret_cast<FnWpInitExtD3D12>(
 GetProcAddress(stack.hWp, "WarpPulse_InitExternalD3D12"));
 CHECK(stack.fnPredictInit() == 1u, "Predict InitContext succeeded");
 CHECK(fnInitExt(device.Get(), queue.Get(), (opts.distDir / "shaders").string().c_str()) == 1u,
 "InitExternalD3D12 succeeded");
 CHECK(scene.Create(device.Get()), "Created present-loop GPU scene");
 params = MakeStackParams(scene.w, scene.h, curMat, perspMat, idMat);
 CHECK(stack.fnNgxCreate(15u, &params, &handle) == 1u && handle != nullptr, "CreateFeature(15) succeeded");
 CHECK(stack.fnLwInit(reinterpret_cast<void*>(stack.fnPredictShared),
 reinterpret_cast<void*>(&EvalCallbackTrampoline), handle) == 1u,
 "wp.warppulse InitContext succeeded");
 nr.hudless = scene.hudless.Get(); nr.ui = scene.ui.Get(); nr.depth = scene.depth.Get();
 nr.motionVecs = scene.mv.Get(); nr.noWarpMask = scene.mask.Get(); nr.output = scene.output.Get();
 nr.scatterW = scene.w; nr.scatterH = scene.h;
 g_evalParams = &params; g_evalBindings = &nr;
 }
 bool allFramesOk = true;
 uint32_t framesRendered = 0;
 const int resizeAt = (headless && opts.headlessFrames > 1) ? opts.headlessFrames / 2 : -1;
 while (!g_quitRequested && (!headless || static_cast<int>(framesRendered) < opts.headlessFrames)) {
 if (headless && static_cast<int>(framesRendered) == resizeAt) {
 waitFence();
 if (FAILED(swapChain->ResizeBuffers(2, 800, 450, DXGI_FORMAT_B8G8R8A8_UNORM, 0)) || !recreateRtvs()) {
 allFramesOk = false; break;
 }
 curW = 800u; curH = 450u;
 MakePerspective(perspMat, curW, curH);
 }
 if (PumpMessages()) break;
 const auto t0 = std::chrono::steady_clock::now();
 const int mode = static_cast<int>(framesRendered % 3u);
 if (g_resetYaw) { g_resetYaw = false; SetIdentity(curMat); }
 else if (mode == 0) SetIdentity(curMat);
 else if (mode == 1) MakeYaw(0.01745329f * static_cast<float>(1 + framesRendered % 4), curMat);
 else MakeYaw(0.1745329f, curMat);
 if (opts.useStack) {
 params.setPtr("WarpPulse.WorldToViewMatrix", curMat);
 params.setI32("WarpPulse.IsRenderedFrame", mode == 0 ? 1 : 0);
 if (stack.fnPredictPredict) {
 stack.fnPredictPredict(framesRendered + 1u, curMat, perspMat, prevMat, predMat);
 std::memcpy(prevMat, curMat, sizeof(float) * 16);
 params.setPtr("WarpPulse.WorldToViewMatrix", predMat);
 }
 }
 if (FAILED(alloc->Reset()) || FAILED(cmd->Reset(alloc.Get(), nullptr))) { allFramesOk = false; break; }
 ComPtr<IDXGISwapChain3> swapChain3;
 if (FAILED(swapChain.As(&swapChain3))) { allFramesOk = false; break; }
 const UINT backIdx = swapChain3->GetCurrentBackBufferIndex();
 D3D12_CPU_DESCRIPTOR_HANDLE rtv = rtvHeap->GetCPUDescriptorHandleForHeapStart();
 rtv.ptr += static_cast<SIZE_T>(backIdx) * rtvInc;
 ComPtr<ID3D12Resource> backBuf;
 if (FAILED(swapChain->GetBuffer(backIdx, IID_PPV_ARGS(&backBuf)))) { allFramesOk = false; break; }
 D3D12_RESOURCE_BARRIER toRtv{};
 toRtv.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
 toRtv.Transition = {backBuf.Get(), D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES,
 D3D12_RESOURCE_STATE_PRESENT, D3D12_RESOURCE_STATE_RENDER_TARGET};
 cmd->ResourceBarrier(1, &toRtv);
 const float pulse = 0.35f + 0.25f * std::sin(static_cast<float>(framesRendered) * 0.35f);
 const float clearCol[4] = {pulse, 0.25f, 0.65f - pulse, 1.0f};
 cmd->ClearRenderTargetView(rtv, clearCol, 0, nullptr);
 if (opts.useStack) {
 if (framesRendered == 0) scene.FillAndUpload(cmd.Get());
 if (stack.fnLwEval(cmd.Get(), framesRendered + 1u) != 0) { allFramesOk = false; break; }
 }
 D3D12_RESOURCE_BARRIER toPresent{};
 toPresent.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
 toPresent.Transition = {backBuf.Get(), D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES,
 D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_PRESENT};
 cmd->ResourceBarrier(1, &toPresent);
 if (FAILED(cmd->Close())) { allFramesOk = false; break; }
 ID3D12CommandList* lists[1] = {cmd.Get()};
 queue->ExecuteCommandLists(1, lists);
 if (FAILED(swapChain->Present(1, 0))) { allFramesOk = false; break; }
 if (!waitFence()) { allFramesOk = false; break; }
 const double frameMs = std::chrono::duration<double, std::milli>(
 std::chrono::steady_clock::now() - t0).count();
 g_frameMs.push_back(frameMs);
 if (!headless) UpdateHud(hwnd, "D3D12", frameMs, ExtractYawDeg(curMat), WarpPassForMode(mode, ExtractYawDeg(curMat)), curW, curH, opts.useStack);
 ++framesRendered;
 }
 if (opts.useStack) {
 StackStats st{};
 stack.fnLwStats(&st.pclMarkers, &st.fenceWaits, &st.wpEvals, &st.hasPredict);
 CHECK(st.wpEvals == static_cast<int32_t>(framesRendered), "present loop: wpEvals == frames rendered");
 CHECK(st.hasPredict == 1u, "present loop: Predict handshake active");
 CHECK(stack.fnNgxRelease(handle) == 1u, "present loop: ReleaseFeature succeeded");
 stack.fnLwShut(); stack.fnPredictShut(); stack.fnWpShut();
 scene.Reset();
 }
 waitFence();
 UnloadStack(stack);
 swapChain.Reset(); rtvHeap.Reset(); cmd.Reset(); alloc.Reset(); queue.Reset(); fence.Reset();
 if (fenceEvent) CloseHandle(fenceEvent);
 device.Reset(); adapter.Reset(); factory.Reset();
 DestroyWindow(hwnd);
 CHECK(allFramesOk && framesRendered > 0u, "All D3D12 present-loop frames presented cleanly");
 std::printf(" Rendered %u D3D12 present-loop frames (final %ux%u)\n", framesRendered, curW, curH);
 return g_failures == 0 ? 0 : 1;
}
int RunD3D11Present(const PresentOptions& opts) {
 const bool headless = opts.headlessFrames > 0;
 HWND hwnd = CreatePresentWindow(opts.initW, opts.initH, headless);
 CHECK(hwnd != nullptr, "Created present-loop window (D3D11-on-12)");
 if (!hwnd) return 1;
 ComPtr<IDXGIFactory4> factory;
 ComPtr<ID3D12Device> device;
 ComPtr<ID3D12CommandQueue> queue;
 ComPtr<ID3D12CommandAllocator> alloc;
 ComPtr<ID3D12GraphicsCommandList> cmd;
 ComPtr<ID3D12Fence> fence;
 HANDLE fenceEvent = CreateEventW(nullptr, FALSE, FALSE, nullptr);
 UINT64 fenceVal = 0;
 CHECK(SUCCEEDED(CreateDXGIFactory2(0, IID_PPV_ARGS(&factory))), "Created DXGI factory (D3D11-on-12)");
 ComPtr<IDXGIAdapter1> adapter;
 bool devOk = false;
 for (UINT i = 0; factory && factory->EnumAdapters1(i, &adapter) != DXGI_ERROR_NOT_FOUND; ++i) {
 DXGI_ADAPTER_DESC1 desc{}; adapter->GetDesc1(&desc);
 if ((desc.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) != 0) { adapter.Reset(); continue; }
 if (SUCCEEDED(D3D12CreateDevice(adapter.Get(), D3D_FEATURE_LEVEL_12_0, IID_PPV_ARGS(&device)))) { devOk = true; break; }
 adapter.Reset();
 }
 CHECK(devOk, "Created underlying D3D12 device (D3D11-on-12)");
 if (!devOk) return 1;
 D3D12_COMMAND_QUEUE_DESC qd{}; qd.Type = D3D12_COMMAND_LIST_TYPE_DIRECT;
 CHECK(SUCCEEDED(device->CreateCommandQueue(&qd, IID_PPV_ARGS(&queue))) &&
 SUCCEEDED(device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&alloc))) &&
 SUCCEEDED(device->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, alloc.Get(), nullptr, IID_PPV_ARGS(&cmd))) &&
 SUCCEEDED(cmd->Close()) &&
 SUCCEEDED(device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&fence))) && fenceEvent != nullptr,
 "Created D3D12 queue, command list, and fence (D3D11-on-12)");
 auto waitFence = [&]() -> bool {
 ++fenceVal;
 if (FAILED(queue->Signal(fence.Get(), fenceVal))) return false;
 if (fence->GetCompletedValue() < fenceVal) {
 if (FAILED(fence->SetEventOnCompletion(fenceVal, fenceEvent))) return false;
 return WaitForSingleObject(fenceEvent, 5000u) == WAIT_OBJECT_0;
 }
 return true;
 };
 ComPtr<ID3D11Device> d3d11Dev;
 ComPtr<ID3D11DeviceContext> d3d11Ctx;
 IUnknown* queues[1] = {queue.Get()};
 const D3D_FEATURE_LEVEL levels[] = {D3D_FEATURE_LEVEL_11_1, D3D_FEATURE_LEVEL_11_0};
 D3D_FEATURE_LEVEL chosen = D3D_FEATURE_LEVEL_11_0;
 CHECK(SUCCEEDED(D3D11On12CreateDevice(device.Get(), 0u, levels, 2u, queues, 1u, 0u,
 &d3d11Dev, &d3d11Ctx, &chosen)),
 "D3D11On12CreateDevice succeeded");
 ComPtr<IDXGIDevice> dxgiDev;
 CHECK(SUCCEEDED(d3d11Dev.As(&dxgiDev)), "Queried IDXGIDevice for D3D11 swapchain");
 ComPtr<IDXGIAdapter> dxgiAdapter;
 CHECK(SUCCEEDED(dxgiDev->GetAdapter(&dxgiAdapter)), "Got DXGI adapter (D3D11-on-12)");
 ComPtr<IDXGIFactory2> factory2;
 CHECK(SUCCEEDED(dxgiAdapter->GetParent(IID_PPV_ARGS(&factory2))), "Got DXGI factory 2 (D3D11-on-12)");
 uint32_t curW = opts.initW, curH = opts.initH;
 StackHandles stack;
 warppulse::wrapper::D3D12NativeResourceBindings nr{};
 GpuScene scene;
 DemoParams params;
 float idMat[16]{}, perspMat[16]{}, curMat[16]{}, prevMat[16]{}, predMat[16]{};
 SetIdentity(idMat); MakePerspective(perspMat, curW, curH); SetIdentity(curMat);
 void* handle = nullptr;
 if (opts.useStack) {
 CHECK(LoadStack(opts.distDir, stack), "Loaded 3-DLL stack for present loop (D3D11)");
 auto fnInitExt = reinterpret_cast<FnWpInitExtD3D11>(
 GetProcAddress(stack.hWp, "WarpPulse_InitExternalD3D11"));
 CHECK(stack.fnPredictInit() == 1u, "Predict InitContext succeeded (D3D11)");
 CHECK(fnInitExt(device.Get(), queue.Get(), d3d11Dev.Get(), d3d11Ctx.Get(),
 (opts.distDir / "shaders").string().c_str()) == 1u,
 "InitExternalD3D11 succeeded");
 CHECK(scene.Create(device.Get()), "Created present-loop GPU scene (D3D11)");
 params = MakeStackParams(scene.w, scene.h, curMat, perspMat, idMat);
 CHECK(stack.fnNgxCreate(15u, &params, &handle) == 1u && handle != nullptr, "CreateFeature(15) succeeded (D3D11)");
 CHECK(stack.fnLwInit(reinterpret_cast<void*>(stack.fnPredictShared),
 reinterpret_cast<void*>(&EvalCallbackTrampoline), handle) == 1u,
 "wp.warppulse InitContext succeeded (D3D11)");
 nr.hudless = scene.hudless.Get(); nr.ui = scene.ui.Get(); nr.depth = scene.depth.Get();
 nr.motionVecs = scene.mv.Get(); nr.noWarpMask = scene.mask.Get(); nr.output = scene.output.Get();
 nr.scatterW = scene.w; nr.scatterH = scene.h;
 g_evalParams = &params; g_evalBindings = &nr;
 }
 ComPtr<IDXGISwapChain1> swapChain;
 auto createSwapchain = [&](uint32_t w, uint32_t h) -> bool {
 DXGI_SWAP_CHAIN_DESC1 sd{};
 sd.Width = w; sd.Height = h; sd.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
 sd.SampleDesc.Count = 1; sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
 sd.BufferCount = 2; sd.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
 return SUCCEEDED(factory2->CreateSwapChainForHwnd(d3d11Dev.Get(), hwnd, &sd, nullptr, nullptr, &swapChain));
 };
 CHECK(createSwapchain(curW, curH), "Created flip-model DXGI swapchain (D3D11-on-12)");
 if (!swapChain) return 1;
 ComPtr<ID3D11RenderTargetView> rtv;
 auto recreateRtv = [&]() -> bool {
 rtv.Reset();
 ComPtr<ID3D11Texture2D> backBuf;
 if (FAILED(swapChain->GetBuffer(0, IID_PPV_ARGS(&backBuf)))) return false;
 return SUCCEEDED(d3d11Dev->CreateRenderTargetView(backBuf.Get(), nullptr, &rtv));
 };
 CHECK(recreateRtv(), "Created D3D11 render target view");
 bool allFramesOk = true;
 uint32_t framesRendered = 0;
 const int resizeAt = (headless && opts.headlessFrames > 1) ? opts.headlessFrames / 2 : -1;
 while (!g_quitRequested && (!headless || static_cast<int>(framesRendered) < opts.headlessFrames)) {
 if (headless && static_cast<int>(framesRendered) == resizeAt) {
 waitFence();
 d3d11Ctx->OMSetRenderTargets(0, nullptr, nullptr);
 rtv.Reset();
 if (FAILED(swapChain->ResizeBuffers(2, 800, 450, DXGI_FORMAT_B8G8R8A8_UNORM, 0)) || !recreateRtv()) {
 allFramesOk = false; break;
 }
 curW = 800u; curH = 450u;
 MakePerspective(perspMat, curW, curH);
 }
 if (PumpMessages()) break;
 const auto t0 = std::chrono::steady_clock::now();
 const int mode = static_cast<int>(framesRendered % 3u);
 if (g_resetYaw) { g_resetYaw = false; SetIdentity(curMat); }
 else if (mode == 0) SetIdentity(curMat);
 else if (mode == 1) MakeYaw(0.01745329f * static_cast<float>(1 + framesRendered % 4), curMat);
 else MakeYaw(0.1745329f, curMat);
 if (opts.useStack) {
 params.setPtr("WarpPulse.WorldToViewMatrix", curMat);
 params.setI32("WarpPulse.IsRenderedFrame", mode == 0 ? 1 : 0);
 if (stack.fnPredictPredict) {
 stack.fnPredictPredict(framesRendered + 1u, curMat, perspMat, prevMat, predMat);
 std::memcpy(prevMat, curMat, sizeof(float) * 16);
 params.setPtr("WarpPulse.WorldToViewMatrix", predMat);
 }
 if (FAILED(alloc->Reset()) || FAILED(cmd->Reset(alloc.Get(), nullptr))) { allFramesOk = false; break; }
 if (framesRendered == 0) scene.FillAndUpload(cmd.Get());
 if (stack.fnLwEval(cmd.Get(), framesRendered + 1u) != 0 || FAILED(cmd->Close())) { allFramesOk = false; break; }
 ID3D12CommandList* lists[1] = {cmd.Get()};
 queue->ExecuteCommandLists(1, lists);
 if (!waitFence()) { allFramesOk = false; break; }
 }
 const float pulse = 0.35f + 0.25f * std::sin(static_cast<float>(framesRendered) * 0.35f);
 const float clearCol[4] = {pulse, 0.25f, 0.65f - pulse, 1.0f};
 d3d11Ctx->OMSetRenderTargets(1, rtv.GetAddressOf(), nullptr);
 d3d11Ctx->ClearRenderTargetView(rtv.Get(), clearCol);
 if (FAILED(swapChain->Present(1, 0))) { allFramesOk = false; break; }
 const double frameMs = std::chrono::duration<double, std::milli>(
 std::chrono::steady_clock::now() - t0).count();
 g_frameMs.push_back(frameMs);
 if (!headless) UpdateHud(hwnd, "D3D11On12", frameMs, ExtractYawDeg(curMat), WarpPassForMode(mode, ExtractYawDeg(curMat)), curW, curH, opts.useStack);
 ++framesRendered;
 }
 if (opts.useStack) {
 StackStats st{};
 stack.fnLwStats(&st.pclMarkers, &st.fenceWaits, &st.wpEvals, &st.hasPredict);
 CHECK(st.wpEvals == static_cast<int32_t>(framesRendered), "present loop D3D11: wpEvals == frames rendered");
 CHECK(st.hasPredict == 1u, "present loop D3D11: Predict handshake active");
 CHECK(stack.fnNgxRelease(handle) == 1u, "present loop D3D11: ReleaseFeature succeeded");
 stack.fnLwShut(); stack.fnPredictShut(); stack.fnWpShut();
 scene.Reset();
 }
 waitFence();
 UnloadStack(stack);
 rtv.Reset(); swapChain.Reset(); d3d11Ctx.Reset(); d3d11Dev.Reset();
 cmd.Reset(); alloc.Reset(); queue.Reset(); fence.Reset();
 if (fenceEvent) CloseHandle(fenceEvent);
 device.Reset(); adapter.Reset(); factory.Reset();
 DestroyWindow(hwnd);
 CHECK(allFramesOk && framesRendered > 0u, "All D3D11-on-12 present-loop frames presented cleanly");
 std::printf(" Rendered %u D3D11-on-12 present-loop frames (final %ux%u)\n", framesRendered, curW, curH);
 return g_failures == 0 ? 0 : 1;
}
int RunVulkanPresent(const PresentOptions& opts) {
 const bool headless = opts.headlessFrames > 0;
 HWND hwnd = CreatePresentWindow(opts.initW, opts.initH, headless);
 CHECK(hwnd != nullptr, "Created present-loop window (Vulkan)");
 if (!hwnd) return 1;
 const char* exts[2] = {VK_KHR_SURFACE_EXTENSION_NAME, VK_KHR_WIN32_SURFACE_EXTENSION_NAME};
 VkApplicationInfo appInfo{};
 appInfo.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
 appInfo.pApplicationName = "warppulse_present_loop";
 appInfo.apiVersion = VK_API_VERSION_1_3;
 VkInstanceCreateInfo ici{};
 ici.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
 ici.pApplicationInfo = &appInfo;
 ici.enabledExtensionCount = 2;
 ici.ppEnabledExtensionNames = exts;
 VkInstance instance = VK_NULL_HANDLE;
 CHECK(vkCreateInstance(&ici, nullptr, &instance) == VK_SUCCESS, "Created Vulkan 1.3 instance (WSI)");
 if (instance == VK_NULL_HANDLE) return 1;
 VkWin32SurfaceCreateInfoKHR sci{};
 sci.sType = VK_STRUCTURE_TYPE_WIN32_SURFACE_CREATE_INFO_KHR;
 sci.hwnd = hwnd;
 sci.hinstance = GetModuleHandleW(nullptr);
 VkSurfaceKHR surface = VK_NULL_HANDLE;
 CHECK(vkCreateWin32SurfaceKHR(instance, &sci, nullptr, &surface) == VK_SUCCESS, "Created Win32 surface");
 uint32_t pdCount = 0;
 vkEnumeratePhysicalDevices(instance, &pdCount, nullptr);
 std::vector<VkPhysicalDevice> pds(pdCount);
 if (pdCount > 0) vkEnumeratePhysicalDevices(instance, &pdCount, pds.data());
 VkPhysicalDevice pd = VK_NULL_HANDLE;
 uint32_t qf = 0;
 for (VkPhysicalDevice cand : pds) {
 VkPhysicalDeviceVulkan12Features vk12{};
 vk12.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES;
 VkPhysicalDeviceFeatures2 f2{};
 f2.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2;
 f2.pNext = &vk12;
 vkGetPhysicalDeviceFeatures2(cand, &f2);
 if (!f2.features.shaderInt64 || !vk12.shaderBufferInt64Atomics) continue;
 uint32_t qc = 0;
 vkGetPhysicalDeviceQueueFamilyProperties(cand, &qc, nullptr);
 std::vector<VkQueueFamilyProperties> qps(qc);
 vkGetPhysicalDeviceQueueFamilyProperties(cand, &qc, qps.data());
 for (uint32_t qi = 0; qi < qc; ++qi) {
 VkBool32 present = VK_FALSE;
 vkGetPhysicalDeviceSurfaceSupportKHR(cand, qi, surface, &present);
 if ((qps[qi].queueFlags & (VK_QUEUE_GRAPHICS_BIT | VK_QUEUE_COMPUTE_BIT)) ==
 (VK_QUEUE_GRAPHICS_BIT | VK_QUEUE_COMPUTE_BIT) && present) {
 pd = cand; qf = qi; break;
 }
 }
 if (pd != VK_NULL_HANDLE) break;
 }
 CHECK(pd != VK_NULL_HANDLE, "Found Vulkan 1.3 device with graphics+compute+present and int64 atomics");
 if (pd == VK_NULL_HANDLE) return 1;
 float qPrio = 1.0f;
 VkDeviceQueueCreateInfo qci{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO, nullptr, 0, qf, 1, &qPrio};
 VkPhysicalDeviceVulkan12Features en12{};
 en12.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES;
 en12.shaderBufferInt64Atomics = VK_TRUE;
 VkPhysicalDeviceFeatures2 en2{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2, &en12, {}};
 en2.features.shaderInt64 = VK_TRUE;
 const char* devExts[1] = {VK_KHR_SWAPCHAIN_EXTENSION_NAME};
 VkDeviceCreateInfo dci{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO, &en2, 0, 1, &qci, 0, nullptr, 1, devExts, nullptr};
 VkDevice dev = VK_NULL_HANDLE;
 CHECK(vkCreateDevice(pd, &dci, nullptr, &dev) == VK_SUCCESS, "Created Vulkan device (WSI)");
 if (dev == VK_NULL_HANDLE) return 1;
 VkQueue queue = VK_NULL_HANDLE;
 vkGetDeviceQueue(dev, qf, 0, &queue);
 VkCommandPool pool = VK_NULL_HANDLE;
 VkCommandPoolCreateInfo cpci{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO, nullptr,
 VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT, qf};
 VkCommandBuffer cmd = VK_NULL_HANDLE;
 VkFence fence = VK_NULL_HANDLE;
 CHECK(vkCreateCommandPool(dev, &cpci, nullptr, &pool) == VK_SUCCESS, "Created Vulkan command pool");
 VkCommandBufferAllocateInfo cba{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, nullptr, pool,
 VK_COMMAND_BUFFER_LEVEL_PRIMARY, 1};
 CHECK(vkAllocateCommandBuffers(dev, &cba, &cmd) == VK_SUCCESS, "Allocated Vulkan command buffer");
 VkFenceCreateInfo fci{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO, nullptr, 0};
 CHECK(vkCreateFence(dev, &fci, nullptr, &fence) == VK_SUCCESS, "Created Vulkan fence");
 VkSemaphoreCreateInfo semi{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO, nullptr, 0};
 VkSemaphore imgAvail = VK_NULL_HANDLE, renderDone = VK_NULL_HANDLE;
 CHECK(vkCreateSemaphore(dev, &semi, nullptr, &imgAvail) == VK_SUCCESS &&
 vkCreateSemaphore(dev, &semi, nullptr, &renderDone) == VK_SUCCESS, "Created Vulkan semaphores");
 auto findMem = [&](uint32_t typeBits, VkMemoryPropertyFlags props) -> uint32_t {
 VkPhysicalDeviceMemoryProperties mp{};
 vkGetPhysicalDeviceMemoryProperties(pd, &mp);
 for (uint32_t i = 0; i < mp.memoryTypeCount; ++i) {
 if ((typeBits & (1u << i)) && ((mp.memoryTypes[i].propertyFlags & props) == props)) return i;
 }
 return UINT32_MAX;
 };
 uint32_t curW = opts.initW, curH = opts.initH;
 VkSwapchainKHR swapchain = VK_NULL_HANDLE;
 std::vector<VkImage> scImages;
 std::vector<VkImageView> scViews;
 auto createSwapchain = [&](uint32_t w, uint32_t h) -> bool {
 VkSurfaceCapabilitiesKHR caps{};
 if (vkGetPhysicalDeviceSurfaceCapabilitiesKHR(pd, surface, &caps) != VK_SUCCESS) return false;
 uint32_t fmtCount = 0;
 vkGetPhysicalDeviceSurfaceFormatsKHR(pd, surface, &fmtCount, nullptr);
 std::vector<VkSurfaceFormatKHR> fmts(fmtCount);
 vkGetPhysicalDeviceSurfaceFormatsKHR(pd, surface, &fmtCount, fmts.data());
 if (caps.maxImageExtent.width > 0u) {
 w = std::clamp(w, caps.minImageExtent.width, caps.maxImageExtent.width);
 h = std::clamp(h, caps.minImageExtent.height, caps.maxImageExtent.height);
 }
 VkSurfaceFormatKHR chosen = fmts.empty() ? VkSurfaceFormatKHR{VK_FORMAT_B8G8R8A8_UNORM, VK_COLOR_SPACE_SRGB_NONLINEAR_KHR} : fmts[0];
 VkSwapchainCreateInfoKHR sci2{};
 sci2.sType = VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR;
 sci2.surface = surface;
 sci2.minImageCount = std::max(2u, caps.minImageCount);
 sci2.imageFormat = chosen.format;
 sci2.imageColorSpace = chosen.colorSpace;
 sci2.imageExtent = {w, h};
 sci2.imageArrayLayers = 1;
 sci2.imageUsage = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
 sci2.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE;
 sci2.preTransform = caps.currentTransform;
 sci2.compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
 sci2.presentMode = VK_PRESENT_MODE_FIFO_KHR;
 sci2.clipped = VK_TRUE;
 if (vkCreateSwapchainKHR(dev, &sci2, nullptr, &swapchain) != VK_SUCCESS) return false;
 uint32_t imgCount = 0;
 vkGetSwapchainImagesKHR(dev, swapchain, &imgCount, nullptr);
 scImages.resize(imgCount);
 vkGetSwapchainImagesKHR(dev, swapchain, &imgCount, scImages.data());
 scViews.clear();
 for (VkImage img : scImages) {
 VkImageViewCreateInfo vi{};
 vi.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
 vi.image = img; vi.viewType = VK_IMAGE_VIEW_TYPE_2D; vi.format = chosen.format;
 vi.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
 VkImageView v = VK_NULL_HANDLE;
 if (vkCreateImageView(dev, &vi, nullptr, &v) != VK_SUCCESS) return false;
 scViews.push_back(v);
 }
 return true;
 };
 CHECK(createSwapchain(curW, curH), "Created Vulkan WSI swapchain");
 constexpr uint32_t SW = 256u, SH = 144u;
 struct VkTex { VkImage img = VK_NULL_HANDLE; VkDeviceMemory mem = VK_NULL_HANDLE; VkImageView view = VK_NULL_HANDLE; VkBuffer stg = VK_NULL_HANDLE; VkDeviceMemory stgMem = VK_NULL_HANDLE; };
 auto makeBuf = [&](VkDeviceSize bytes, VkBufferUsageFlags usage, VkMemoryPropertyFlags props, VkBuffer& b, VkDeviceMemory& m) -> bool {
 VkBufferCreateInfo bi{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, nullptr, 0, bytes, usage, VK_SHARING_MODE_EXCLUSIVE, 0, nullptr};
 if (vkCreateBuffer(dev, &bi, nullptr, &b) != VK_SUCCESS) return false;
 VkMemoryRequirements mr{}; vkGetBufferMemoryRequirements(dev, b, &mr);
 const uint32_t mt = findMem(mr.memoryTypeBits, props);
 if (mt == UINT32_MAX) return false;
 VkMemoryAllocateInfo mai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, nullptr, mr.size, mt};
 return vkAllocateMemory(dev, &mai, nullptr, &m) == VK_SUCCESS && vkBindBufferMemory(dev, b, m, 0) == VK_SUCCESS;
 };
 auto makeImg = [&](VkFormat fmt, VkImageUsageFlags usage, VkTex& o) -> bool {
 VkImageCreateInfo ii{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO, nullptr, 0, VK_IMAGE_TYPE_2D,
 fmt, {SW, SH, 1}, 1, 1, VK_SAMPLE_COUNT_1_BIT, VK_IMAGE_TILING_OPTIMAL,
 usage, VK_SHARING_MODE_EXCLUSIVE, 0, nullptr, VK_IMAGE_LAYOUT_UNDEFINED};
 if (vkCreateImage(dev, &ii, nullptr, &o.img) != VK_SUCCESS) return false;
 VkMemoryRequirements mr{}; vkGetImageMemoryRequirements(dev, o.img, &mr);
 const uint32_t mt = findMem(mr.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
 if (mt == UINT32_MAX) return false;
 VkMemoryAllocateInfo mai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, nullptr, mr.size, mt};
 if (vkAllocateMemory(dev, &mai, nullptr, &o.mem) != VK_SUCCESS) return false;
 if (vkBindImageMemory(dev, o.img, o.mem, 0) != VK_SUCCESS) return false;
 VkImageViewCreateInfo vi{};
 vi.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
 vi.image = o.img; vi.viewType = VK_IMAGE_VIEW_TYPE_2D; vi.format = fmt;
 vi.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
 return vkCreateImageView(dev, &vi, nullptr, &o.view) == VK_SUCCESS;
 };
 auto barrier = [&](VkImage img, VkImageLayout ol, VkImageLayout nl,
 VkAccessFlags sa, VkAccessFlags da,
 VkPipelineStageFlags ss, VkPipelineStageFlags ds) {
 VkImageMemoryBarrier b{};
 b.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
 b.oldLayout = ol; b.newLayout = nl;
 b.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED; b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
 b.image = img;
 b.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
 b.srcAccessMask = sa; b.dstAccessMask = da;
 vkCmdPipelineBarrier(cmd, ss, ds, 0, 0, nullptr, 0, nullptr, 1, &b);
 };
 auto submitAndWait = [&]() -> bool {
 vkResetFences(dev, 1, &fence);
 VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO, nullptr, 0, nullptr, nullptr, 1, &cmd, 0, nullptr};
 if (vkQueueSubmit(queue, 1, &si, fence) != VK_SUCCESS) return false;
 return vkWaitForFences(dev, 1, &fence, VK_TRUE, 5000000000ULL) == VK_SUCCESS;
 };
 StackHandles stack;
 warppulse::wrapper::VulkanNativeResourceBindings nr{};
 VkTex tex[5]{}, outTex{};
 DemoParams params;
 float idMat[16]{}, perspMat[16]{}, curMat[16]{}, prevMat[16]{}, predMat[16]{};
 SetIdentity(idMat); MakePerspective(perspMat, curW, curH); SetIdentity(curMat);
 void* handle = nullptr;
 if (opts.useStack) {
 CHECK(LoadStack(opts.distDir, stack), "Loaded 3-DLL stack for present loop (Vulkan)");
 auto fnInitExt = reinterpret_cast<FnWpInitExtVk>(
 GetProcAddress(stack.hWp, "WarpPulse_InitExternalVulkan"));
 CHECK(stack.fnPredictInit() == 1u, "Predict InitContext succeeded (Vulkan)");
 CHECK(fnInitExt(pd, dev, queue, qf, (opts.distDir / "shaders").string().c_str()) == 1u,
 "InitExternalVulkan succeeded");
 std::vector<float> hudData(static_cast<size_t>(SW) * SH * 4u);
 std::vector<float> uiData(static_cast<size_t>(SW) * SH * 4u, 0.0f);
 std::vector<float> depData(static_cast<size_t>(SW) * SH, 0.0f);
 std::vector<float> mvData(static_cast<size_t>(SW) * SH * 2u, 0.0f);
 std::vector<uint8_t> maskData(static_cast<size_t>(SW) * SH, 0u);
 for (uint32_t y = 0; y < SH; ++y) {
 for (uint32_t x = 0; x < SW; ++x) {
 const bool fg = (x >= SW / 3u && x < (2u * SW) / 3u && y >= SH / 3u && y < (2u * SH) / 3u);
 const size_t idx = static_cast<size_t>(y) * SW + x;
 hudData[idx * 4 + 0] = fg ? 0.90f : 0.20f; hudData[idx * 4 + 1] = fg ? 0.45f : 0.35f;
 hudData[idx * 4 + 2] = fg ? 0.15f : 0.55f; hudData[idx * 4 + 3] = 1.0f;
 depData[idx] = fg ? 0.85f : 0.25f;
 mvData[idx * 2 + 0] = fg ? 4.0f : 0.0f;
 if (y < 16u && x < 64u) {
 uiData[idx * 4 + 0] = 0.1f; uiData[idx * 4 + 1] = 0.9f; uiData[idx * 4 + 2] = 0.4f; uiData[idx * 4 + 3] = 0.5f;
 maskData[idx] = 1u;
 }
 }
 }
 auto uploadTex = [&](int slot, VkFormat fmt, uint32_t bpp, const void* src) -> bool {
 const VkDeviceSize bytes = static_cast<VkDeviceSize>(SW) * SH * bpp;
 if (!makeBuf(bytes, VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
 VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
 tex[slot].stg, tex[slot].stgMem)) return false;
 void* p = nullptr;
 if (vkMapMemory(dev, tex[slot].stgMem, 0, bytes, 0, &p) != VK_SUCCESS) return false;
 std::memcpy(p, src, static_cast<size_t>(bytes));
 vkUnmapMemory(dev, tex[slot].stgMem);
 if (!makeImg(fmt, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, tex[slot])) return false;
 barrier(tex[slot].img, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
 0, VK_ACCESS_TRANSFER_WRITE_BIT,
 VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);
 VkBufferImageCopy r{};
 r.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
 r.imageExtent = {SW, SH, 1u};
 vkCmdCopyBufferToImage(cmd, tex[slot].stg, tex[slot].img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &r);
 barrier(tex[slot].img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
 VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT,
 VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
 return true;
 };
 VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO, nullptr,
 VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT, nullptr};
 bool sceneOk = (vkBeginCommandBuffer(cmd, &bi) == VK_SUCCESS) &&
 uploadTex(0, VK_FORMAT_R32G32B32A32_SFLOAT, 16u, hudData.data()) &&
 uploadTex(1, VK_FORMAT_R32G32B32A32_SFLOAT, 16u, uiData.data()) &&
 uploadTex(2, VK_FORMAT_R32_SFLOAT, 4u, depData.data()) &&
 uploadTex(3, VK_FORMAT_R32G32_SFLOAT, 8u, mvData.data()) &&
 uploadTex(4, VK_FORMAT_R8_UINT, 1u, maskData.data()) &&
 makeImg(VK_FORMAT_R32G32B32A32_SFLOAT,
 VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT, outTex);
 if (sceneOk) {
 barrier(outTex.img, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_GENERAL,
 0, VK_ACCESS_SHADER_WRITE_BIT,
 VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
 sceneOk = (vkEndCommandBuffer(cmd) == VK_SUCCESS) && submitAndWait();
 }
 CHECK(sceneOk, "Created and uploaded Vulkan present-loop scene");
 params = MakeStackParams(SW, SH, curMat, perspMat, idMat);
 CHECK(stack.fnNgxCreate(15u, &params, &handle) == 1u && handle != nullptr, "CreateFeature(15) succeeded (Vulkan)");
 CHECK(stack.fnLwInit(reinterpret_cast<void*>(stack.fnPredictShared),
 reinterpret_cast<void*>(&EvalCallbackTrampoline), handle) == 1u,
 "wp.warppulse InitContext succeeded (Vulkan)");
 nr.hudlessView = tex[0].view; nr.uiView = tex[1].view; nr.depthView = tex[2].view;
 nr.motionVecsView = tex[3].view; nr.noWarpMaskView = tex[4].view; nr.outputView = outTex.view;
 nr.scatterW = SW; nr.scatterH = SH;
 g_evalParams = &params; g_evalBindings = &nr;
 }
 bool allFramesOk = true;
 uint32_t framesRendered = 0;
 const int resizeAt = (headless && opts.headlessFrames > 1) ? opts.headlessFrames / 2 : -1;
 VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO, nullptr, 0, nullptr};
 while (!g_quitRequested && (!headless || static_cast<int>(framesRendered) < opts.headlessFrames)) {
 if (headless && static_cast<int>(framesRendered) == resizeAt) {
 vkDeviceWaitIdle(dev);
 for (auto v : scViews) vkDestroyImageView(dev, v, nullptr);
 scViews.clear();
 if (swapchain) vkDestroySwapchainKHR(dev, swapchain, nullptr);
 swapchain = VK_NULL_HANDLE;
 if (!createSwapchain(800, 450)) { allFramesOk = false; break; }
 curW = 800u; curH = 450u;
 MakePerspective(perspMat, curW, curH);
 }
 if (PumpMessages()) break;
 const auto t0 = std::chrono::steady_clock::now();
 const int mode = static_cast<int>(framesRendered % 3u);
 if (g_resetYaw) { g_resetYaw = false; SetIdentity(curMat); }
 else if (mode == 0) SetIdentity(curMat);
 else if (mode == 1) MakeYaw(0.01745329f * static_cast<float>(1 + framesRendered % 4), curMat);
 else MakeYaw(0.1745329f, curMat);
 if (opts.useStack) {
 params.setPtr("WarpPulse.WorldToViewMatrix", curMat);
 params.setI32("WarpPulse.IsRenderedFrame", mode == 0 ? 1 : 0);
 if (stack.fnPredictPredict) {
 stack.fnPredictPredict(framesRendered + 1u, curMat, perspMat, prevMat, predMat);
 std::memcpy(prevMat, curMat, sizeof(float) * 16);
 params.setPtr("WarpPulse.WorldToViewMatrix", predMat);
 }
 }
 uint32_t imgIdx = 0;
 if (vkAcquireNextImageKHR(dev, swapchain, UINT64_MAX, imgAvail, VK_NULL_HANDLE, &imgIdx) != VK_SUCCESS) {
 allFramesOk = false; break;
 }
 if (vkResetCommandBuffer(cmd, 0) != VK_SUCCESS || vkBeginCommandBuffer(cmd, &bi) != VK_SUCCESS) {
 allFramesOk = false; break;
 }
 if (opts.useStack && stack.fnLwEval(cmd, framesRendered + 1u) != 0) { allFramesOk = false; break; }
 barrier(scImages[imgIdx], VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
 0, VK_ACCESS_TRANSFER_WRITE_BIT,
 VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);
 const float pulse = 0.35f + 0.25f * std::sin(static_cast<float>(framesRendered) * 0.35f);
 VkClearColorValue cc{{pulse, 0.25f, 0.65f - pulse, 1.0f}};
 VkImageSubresourceRange rng{VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
 vkCmdClearColorImage(cmd, scImages[imgIdx], VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &cc, 1, &rng);
 barrier(scImages[imgIdx], VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR,
 VK_ACCESS_TRANSFER_WRITE_BIT, 0,
 VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT);
 if (vkEndCommandBuffer(cmd) != VK_SUCCESS) { allFramesOk = false; break; }
 vkResetFences(dev, 1, &fence);
 VkPipelineStageFlags waitRelease = VK_PIPELINE_STAGE_TRANSFER_BIT;
 VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO, nullptr, 1, &imgAvail, &waitRelease, 1, &cmd, 1, &renderDone};
 if (vkQueueSubmit(queue, 1, &si, fence) != VK_SUCCESS || vkWaitForFences(dev, 1, &fence, VK_TRUE, 5000000000ULL) != VK_SUCCESS) {
 allFramesOk = false; break;
 }
 VkPresentInfoKHR pi{VK_STRUCTURE_TYPE_PRESENT_INFO_KHR, nullptr, 1, &renderDone, 1, &swapchain, &imgIdx, nullptr};
 if (vkQueuePresentKHR(queue, &pi) != VK_SUCCESS) { allFramesOk = false; break; }
 vkDeviceWaitIdle(dev);
 const double frameMs = std::chrono::duration<double, std::milli>(
 std::chrono::steady_clock::now() - t0).count();
 g_frameMs.push_back(frameMs);
 if (!headless) UpdateHud(hwnd, "Vulkan 1.3", frameMs, ExtractYawDeg(curMat), WarpPassForMode(mode, ExtractYawDeg(curMat)), curW, curH, opts.useStack);
 ++framesRendered;
 }
 if (opts.useStack) {
 StackStats st{};
 stack.fnLwStats(&st.pclMarkers, &st.fenceWaits, &st.wpEvals, &st.hasPredict);
 CHECK(st.wpEvals == static_cast<int32_t>(framesRendered), "present loop Vulkan: wpEvals == frames rendered");
 CHECK(st.hasPredict == 1u, "present loop Vulkan: Predict handshake active");
 CHECK(stack.fnNgxRelease(handle) == 1u, "present loop Vulkan: ReleaseFeature succeeded");
 stack.fnLwShut(); stack.fnPredictShut(); stack.fnWpShut();
 }
 vkDeviceWaitIdle(dev);
 UnloadStack(stack);
 for (auto v : scViews) vkDestroyImageView(dev, v, nullptr);
 for (auto& t : tex) {
 if (t.view) vkDestroyImageView(dev, t.view, nullptr);
 if (t.img) vkDestroyImage(dev, t.img, nullptr);
 if (t.mem) vkFreeMemory(dev, t.mem, nullptr);
 if (t.stg) vkDestroyBuffer(dev, t.stg, nullptr);
 if (t.stgMem) vkFreeMemory(dev, t.stgMem, nullptr);
 }
 if (outTex.view) vkDestroyImageView(dev, outTex.view, nullptr);
 if (outTex.img) vkDestroyImage(dev, outTex.img, nullptr);
 if (outTex.mem) vkFreeMemory(dev, outTex.mem, nullptr);
 if (swapchain) vkDestroySwapchainKHR(dev, swapchain, nullptr);
 if (imgAvail) vkDestroySemaphore(dev, imgAvail, nullptr);
 if (renderDone) vkDestroySemaphore(dev, renderDone, nullptr);
 if (fence) vkDestroyFence(dev, fence, nullptr);
 if (pool) vkDestroyCommandPool(dev, pool, nullptr);
 vkDestroyDevice(dev, nullptr);
 vkDestroySurfaceKHR(instance, surface, nullptr);
 vkDestroyInstance(instance, nullptr);
 DestroyWindow(hwnd);
 CHECK(allFramesOk && framesRendered > 0u, "All Vulkan present-loop frames presented cleanly");
 std::printf(" Rendered %u Vulkan present-loop frames (final %ux%u)\n", framesRendered, curW, curH);
 return g_failures == 0 ? 0 : 1;
}
void PrintPresentUsage(const char* prog) {
 std::printf("Usage: %s [options]\n", prog);
 std::printf(" --help, -h Show this help and exit (no GPU init)\n");
 std::printf(" --dist-dir <path> dist\\ bundle directory (default: build-time dist)\n");
 std::printf(" --headless-frames N Run N frames with a mid-run resize, then exit\n");
 std::printf(" --frames N Alias for --headless-frames\n");
 std::printf(" --width W Initial client width (default 640)\n");
 std::printf(" --height H Initial client height (default 360)\n");
 std::printf(" --vulkan Use Vulkan 1.3 WSI swapchain\n");
 std::printf(" --d3d11 Use D3D11-on-12 integration + DXGI swapchain\n");
 std::printf(" --no-stack Present only (skip the 3-DLL stack evaluate)\n");
}
}
int main(int argc, char** argv) {
 std::setvbuf(stdout, nullptr, _IONBF, 0);
 PresentOptions opts;
 opts.distDir = WARPPULSE_DEFAULT_DIST_DIR;
 for (int i = 1; i < argc; ++i) {
 if (std::strcmp(argv[i], "--help") == 0 || std::strcmp(argv[i], "-h") == 0) {
 PrintPresentUsage(argv[0]);
 return 0;
 } else if (std::strcmp(argv[i], "--dist-dir") == 0 || std::strcmp(argv[i], "--headless-frames") == 0 ||
 std::strcmp(argv[i], "--frames") == 0 || std::strcmp(argv[i], "--width") == 0 ||
 std::strcmp(argv[i], "--height") == 0) {
 if (i + 1 >= argc) {
 std::fprintf(stderr, "error: %s requires a value\n", argv[i]);
 PrintPresentUsage(argv[0]);
 return 2;
 }
 if (std::strcmp(argv[i], "--dist-dir") == 0) opts.distDir = argv[++i];
 else if (std::strcmp(argv[i], "--headless-frames") == 0 || std::strcmp(argv[i], "--frames") == 0)
 opts.headlessFrames = std::max(1, std::atoi(argv[++i]));
 else if (std::strcmp(argv[i], "--width") == 0) opts.initW = static_cast<uint32_t>(std::atoi(argv[++i]));
 else opts.initH = static_cast<uint32_t>(std::atoi(argv[++i]));
 if (opts.initW < 64u || opts.initW > 7680u || opts.initH < 64u || opts.initH > 7680u) {
 std::fprintf(stderr, "error: --width/--height must be 64..7680\n");
 return 2;
 }
 } else if (std::strcmp(argv[i], "--vulkan") == 0) {
 opts.useVulkan = true; opts.useD3D11 = false;
 } else if (std::strcmp(argv[i], "--d3d11") == 0) {
 opts.useD3D11 = true; opts.useVulkan = false;
 } else if (std::strcmp(argv[i], "--no-stack") == 0) {
 } else if (std::strcmp(argv[i], "--telemetry") == 0) { opts.telemetry = true;
 opts.useStack = false;
 } else {
 std::fprintf(stderr, "error: unknown argument '%s'\n", argv[i]);
 PrintPresentUsage(argv[0]);
 return 2;
 }
 }
 if (opts.useStack) {
 for (const char* d : {"warppulse.dll", "warppulse_warp_plugin.dll", "warppulse_predict_plugin.dll"}) {
 if (!fs::is_regular_file(opts.distDir / d)) {
 std::fprintf(stderr, "error: required DLL '%s' not found in dist dir '%s'\n", d, opts.distDir.string().c_str());
 return 1;
 }
 }
 }
 std::printf("================================================================\n");
 std::printf("present_loop — windowed flip-model present loop (dist\\ only)\n");
 std::printf("backend: %s | dist_dir: %s | stack: %s | frames: %s\n",
 opts.useVulkan ? "Vulkan 1.3" : (opts.useD3D11 ? "D3D11-on-12" : "D3D12"),
 opts.distDir.string().c_str(), opts.useStack ? "on" : "off",
 opts.headlessFrames > 0 ? "headless" : "interactive");
 std::printf("================================================================\n");
 if (opts.telemetry) { const fs::path mf = opts.distDir / "shaders" / "arch_manifest.json"; std::printf(" manifest: %s | variants: gfx9=%d gfx10=%d gfx11=%d gfx12=%d\n", fs::is_regular_file(mf) ? "present" : "MISSING", (int)fs::is_directory(opts.distDir / "shaders" / "gfx9"), (int)fs::is_directory(opts.distDir / "shaders" / "gfx10"), (int)fs::is_directory(opts.distDir / "shaders" / "gfx11"), (int)fs::is_directory(opts.distDir / "shaders" / "gfx12")); }
 const int rc = opts.useVulkan ? RunVulkanPresent(opts)
 : (opts.useD3D11 ? RunD3D11Present(opts) : RunD3D12Present(opts));
 if (opts.telemetry && !g_frameMs.empty()) {
  std::vector<double> s = g_frameMs; std::sort(s.begin(), s.end());
  const double med = (s.size() % 2) ? s[s.size() / 2] : 0.5 * (s[s.size() / 2 - 1] + s[s.size() / 2]);
  std::printf(" telemetry: %zu frames median=%.3f ms min=%.3f max=%.3f\n", s.size(), med, s.front(), s.back());
 }
 std::printf("\n================================================================\n");
 std::printf("%d checks, %d failures\n", g_checks, g_failures);
 std::printf("%s\n", g_failures == 0 ? "ALL TESTS PASSED" : "FAILURES PRESENT");
 std::printf("================================================================\n");
 return rc;
}
