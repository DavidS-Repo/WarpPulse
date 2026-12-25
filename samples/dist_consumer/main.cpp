#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <d3d11.h>
#include <d3d11on12.h>
#include <d3d12.h>
#include <d3d12sdklayers.h>
#include <dxgi1_4.h>
#include <vulkan/vulkan.h>
#include <wrl/client.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>
#include "warppulse_backend_d3d11.h"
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
bool g_stackMode = false;
bool g_telemetry = false;
bool g_resizeStress = false;
std::string g_telemetryFile;
std::ofstream g_telemetryOut;
bool g_telemetryHeader = false;
using FnPredictPredict = int32_t (*)(uint32_t, const float*, const float*, const float*, float*);
#define CHECK(cond, msg) \
 do { \
 ++g_checks; \
 if (!(cond)) { \
 ++g_failures; \
 std::printf(" FAIL %s:%d: %s\n", __FILE__, __LINE__, (msg)); \
 } \
 } while (0)
struct ParamEntry {
 std::string key;
 int32_t i32 = 0;
 void* ptr = nullptr;
 int kind = 0;
};
struct ConsumerWPParameter {
 virtual ~ConsumerWPParameter() = default;
 virtual int GetByName(const char* name, void* out) = 0;
};
struct DemoParams final : ConsumerWPParameter {
 std::vector<ParamEntry> entries;
 ParamEntry* find(const char* name) {
 for (auto& e : entries) {
 if (e.key == name) return &e;
 }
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
struct ConsumerResizeStep { uint32_t insetX; uint32_t insetY; };
constexpr ConsumerResizeStep kConsumerResizeSteps[] = {
 {0u, 0u}, {4u, 2u}, {8u, 4u}, {16u, 8u}, {1u, 1u}, {32u, 18u},
};
void ApplyConsumerResizeParams(DemoParams& params, int frameIdx, uint32_t sceneW = 256u, uint32_t sceneH = 144u) {
 if (!g_resizeStress) return;
 const auto& s = kConsumerResizeSteps[(frameIdx / 3) % 6];
 const uint32_t ox = std::min(s.insetX, sceneW / 4u);
 const uint32_t oy = std::min(s.insetY, sceneH / 4u);
 params.setI32("WarpPulse.Output.Width", static_cast<int32_t>(sceneW));
 params.setI32("WarpPulse.Output.Height", static_cast<int32_t>(sceneH));
 params.setI32("WarpPulse.Output.Subrect.Base.X", static_cast<int32_t>(ox));
 params.setI32("WarpPulse.Output.Subrect.Base.Y", static_cast<int32_t>(oy));
 params.setI32("WarpPulse.Output.Subrect.Width", static_cast<int32_t>(sceneW - 2u * ox));
 params.setI32("WarpPulse.Output.Subrect.Height", static_cast<int32_t>(sceneH - 2u * oy));
}
const char* WarpPassForMode(int mode) {
 return mode == 0 ? "Pass 2" : (mode == 1 ? "Pass 3" : "Pass 0+1");
}
float YawDegForMode(int mode) {
 return mode == 1 ? 1.0f : (mode == 2 ? 10.0f : 0.0f);
}
void RecordConsumerTelemetry(int frame, const char* backend, uint32_t w, uint32_t h,
 int mode, double frameMs) {
 if (!g_telemetry && g_telemetryFile.empty()) return;
 static const char* kHeader =
 "frame,backend,stack,width,height,is_rendered,input_yaw_deg,warp_pass,frame_ms";
 if (!g_telemetryHeader) {
 std::printf("TELEMETRY_CSV: %s\n", kHeader);
 if (g_telemetryOut.is_open()) g_telemetryOut << kHeader << "\n";
 g_telemetryHeader = true;
 }
 char line[256]{};
 std::snprintf(line, sizeof(line), "%d,%s,%d,%u,%u,%d,%.3f,%s,%.3f",
 frame, backend, g_stackMode ? 1 : 0, w, h,
 mode == 0 ? 1 : 0, YawDegForMode(mode), WarpPassForMode(mode), frameMs);
 std::printf("TELEMETRY_CSV: %s\n", line);
 if (g_telemetryOut.is_open()) g_telemetryOut << line << "\n";
}
bool PredictConsumerCamera(FnPredictPredict fn, uint32_t frameId, float curMat[16],
 const float perspMat[16], float prevMat[16], float predMat[16],
 DemoParams& params) {
 if (!g_stackMode || !fn) return false;
 fn(frameId, curMat, perspMat, prevMat, predMat);
 std::memcpy(prevMat, curMat, sizeof(float) * 16);
 params.setPtr("WarpPulse.WorldToViewMatrix", predMat);
 return true;
}
using FnPredictInit = decltype(&WarpPulse_Predict_InitContext);
using FnPredictGetShared = decltype(&WarpPulse_Predict_GetInternalSharedData);
using FnPredictShutdown = decltype(&WarpPulse_Predict_ShutdownContext);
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
int32_t EvalCallbackTrampoline(void* cmdList, const void* handle, uint32_t ) {
 if (!g_fnWpEvalNative || !g_evalParams || !g_evalBindings) return -1;
 return (g_fnWpEvalNative(cmdList, handle, g_evalParams, g_evalBindings) == 1u) ? 0 : -1;
}
void SetIdentity(float m[16]) {
 for (int i = 0; i < 16; ++i) m[i] = (i % 5 == 0) ? 1.0f : 0.0f;
}
void MakeYaw(float rad, float m[16]) {
 SetIdentity(m);
 const float c = std::cos(rad), s = std::sin(rad);
 m[0] = c; m[2] = s; m[8] = -s; m[10] = c;
}
void MakePerspective(float m[16]) {
 std::memset(m, 0, sizeof(float) * 16);
 m[0] = 1.0f; m[5] = 1.0f; m[10] = 100.0f / 99.9f; m[11] = 1.0f; m[14] = -10.0f / 99.9f;
}
uint32_t AlignUp(uint32_t v, uint32_t a) {
 return (v + a - 1u) & ~(a - 1u);
}
uint32_t CountDebugErrors(ID3D12Device* dev) {
 ComPtr<ID3D12InfoQueue> iq;
 if (FAILED(dev->QueryInterface(IID_PPV_ARGS(&iq))) || !iq) return 0u;
 const UINT64 n = iq->GetNumStoredMessagesAllowedByRetrievalFilter();
 uint32_t errors = 0u;
 for (UINT64 i = 0; i < n; ++i) {
 SIZE_T len = 0;
 if (FAILED(iq->GetMessage(i, nullptr, &len)) || len == 0) continue;
 std::vector<uint8_t> buf(len);
 auto* msg = reinterpret_cast<D3D12_MESSAGE*>(buf.data());
 if (SUCCEEDED(iq->GetMessage(i, msg, &len))) {
 if (msg->Severity == D3D12_MESSAGE_SEVERITY_ERROR ||
 msg->Severity == D3D12_MESSAGE_SEVERITY_CORRUPTION) {
 ++errors;
 std::printf(" [D3D12 ERROR] %s\n", msg->pDescription ? msg->pDescription : "(null)");
 }
 }
 }
 return errors;
}
struct StackStats {
 int32_t pclMarkers = 0;
 int32_t fenceWaits = 0;
 int32_t wpEvals = 0;
 uint32_t hasPredict = 0u;
};
struct GpuScene {
 uint32_t w = 256u, h = 144u;
 ComPtr<ID3D12Resource> hudless, ui, depth, mv, mask, output;
 ComPtr<ID3D12Resource> stgHud, stgUi, stgDep, stgMv, stgMask, readback;
 uint32_t pitchHud = 0, pitchUi = 0, pitchDep = 0, pitchMv = 0, pitchMask = 0, pitchOut = 0;
 bool Create(ID3D12Device* dev) {
 auto makeTex = [&](DXGI_FORMAT fmt, D3D12_RESOURCE_FLAGS flags, D3D12_RESOURCE_STATES state,
 ComPtr<ID3D12Resource>& out) {
 D3D12_HEAP_PROPERTIES hp{}; hp.Type = D3D12_HEAP_TYPE_DEFAULT;
 D3D12_RESOURCE_DESC rd{}; rd.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
 rd.Width = w; rd.Height = h; rd.DepthOrArraySize = 1; rd.MipLevels = 1;
 rd.Format = fmt; rd.SampleDesc.Count = 1; rd.Flags = flags;
 return SUCCEEDED(dev->CreateCommittedResource(
 &hp, D3D12_HEAP_FLAG_NONE, &rd, state, nullptr, IID_PPV_ARGS(&out)));
 };
 auto makeBuf = [&](D3D12_HEAP_TYPE heapType, D3D12_RESOURCE_STATES state,
 uint32_t bpp, uint32_t& pitch, ComPtr<ID3D12Resource>& out) {
 pitch = AlignUp(w * bpp, D3D12_TEXTURE_DATA_PITCH_ALIGNMENT);
 D3D12_HEAP_PROPERTIES hp{}; hp.Type = heapType;
 D3D12_RESOURCE_DESC rd{}; rd.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
 rd.Width = static_cast<UINT64>(pitch) * h; rd.Height = 1;
 rd.DepthOrArraySize = 1; rd.MipLevels = 1;
 rd.SampleDesc.Count = 1; rd.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
 return SUCCEEDED(dev->CreateCommittedResource(
 &hp, D3D12_HEAP_FLAG_NONE, &rd, state, nullptr, IID_PPV_ARGS(&out)));
 };
 return makeTex(DXGI_FORMAT_R32G32B32A32_FLOAT, D3D12_RESOURCE_FLAG_NONE, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE, hudless) &&
 makeTex(DXGI_FORMAT_R32G32B32A32_FLOAT, D3D12_RESOURCE_FLAG_NONE, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE, ui) &&
 makeTex(DXGI_FORMAT_R32_FLOAT, D3D12_RESOURCE_FLAG_NONE, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE, depth) &&
 makeTex(DXGI_FORMAT_R32G32_FLOAT, D3D12_RESOURCE_FLAG_NONE, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE, mv) &&
 makeTex(DXGI_FORMAT_R8_UINT, D3D12_RESOURCE_FLAG_NONE, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE, mask) &&
 makeTex(DXGI_FORMAT_R32G32B32A32_FLOAT, D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS, D3D12_RESOURCE_STATE_UNORDERED_ACCESS, output) &&
 makeBuf(D3D12_HEAP_TYPE_UPLOAD, D3D12_RESOURCE_STATE_GENERIC_READ, 16u, pitchHud, stgHud) &&
 makeBuf(D3D12_HEAP_TYPE_UPLOAD, D3D12_RESOURCE_STATE_GENERIC_READ, 16u, pitchUi, stgUi) &&
 makeBuf(D3D12_HEAP_TYPE_UPLOAD, D3D12_RESOURCE_STATE_GENERIC_READ, 4u, pitchDep, stgDep) &&
 makeBuf(D3D12_HEAP_TYPE_UPLOAD, D3D12_RESOURCE_STATE_GENERIC_READ, 8u, pitchMv, stgMv) &&
 makeBuf(D3D12_HEAP_TYPE_UPLOAD, D3D12_RESOURCE_STATE_GENERIC_READ, 1u, pitchMask, stgMask) &&
 makeBuf(D3D12_HEAP_TYPE_READBACK, D3D12_RESOURCE_STATE_COPY_DEST, 16u, pitchOut, readback);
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
 rHud[x * 4 + 0] = fg ? 0.90f : 0.20f;
 rHud[x * 4 + 1] = fg ? 0.45f : 0.35f;
 rHud[x * 4 + 2] = fg ? 0.15f : 0.55f;
 rHud[x * 4 + 3] = 1.0f;
 rDep[x] = fg ? 0.85f : 0.25f;
 rMv[x * 2 + 0] = fg ? 4.0f : 0.0f;
 rMv[x * 2 + 1] = 0.0f;
 if (y < 16u && x < 64u) {
 rUi[x * 4 + 0] = 0.1f; rUi[x * 4 + 1] = 0.9f; rUi[x * 4 + 2] = 0.4f; rUi[x * 4 + 3] = 0.5f;
 rMask[x] = 1u;
 } else {
 rUi[x * 4 + 0] = 0.0f; rUi[x * 4 + 1] = 0.0f; rUi[x * 4 + 2] = 0.0f; rUi[x * 4 + 3] = 0.0f;
 rMask[x] = 0u;
 }
 }
 }
 stgHud->Unmap(0, nullptr);
 stgUi->Unmap(0, nullptr);
 stgDep->Unmap(0, nullptr);
 stgMv->Unmap(0, nullptr);
 stgMask->Unmap(0, nullptr);
 ID3D12Resource* texs[5] = {hudless.Get(), ui.Get(), depth.Get(), mv.Get(), mask.Get()};
 ID3D12Resource* stgs[5] = {stgHud.Get(), stgUi.Get(), stgDep.Get(), stgMv.Get(), stgMask.Get()};
 DXGI_FORMAT fmts[5] = {DXGI_FORMAT_R32G32B32A32_FLOAT, DXGI_FORMAT_R32G32B32A32_FLOAT,
 DXGI_FORMAT_R32_FLOAT, DXGI_FORMAT_R32G32_FLOAT, DXGI_FORMAT_R8_UINT};
 uint32_t pitches[5] = {pitchHud, pitchUi, pitchDep, pitchMv, pitchMask};
 D3D12_RESOURCE_BARRIER bToDst[5]{};
 for (int i = 0; i < 5; ++i) {
 bToDst[i].Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
 bToDst[i].Transition = {texs[i], D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES,
 D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_COPY_DEST};
 }
 cmd->ResourceBarrier(5, bToDst);
 for (int i = 0; i < 5; ++i) {
 D3D12_TEXTURE_COPY_LOCATION dst{};
 dst.pResource = texs[i];
 dst.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
 D3D12_TEXTURE_COPY_LOCATION src{};
 src.pResource = stgs[i];
 src.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
 src.PlacedFootprint.Footprint.Format = fmts[i];
 src.PlacedFootprint.Footprint.Width = w;
 src.PlacedFootprint.Footprint.Height = h;
 src.PlacedFootprint.Footprint.Depth = 1u;
 src.PlacedFootprint.Footprint.RowPitch = pitches[i];
 cmd->CopyTextureRegion(&dst, 0, 0, 0, &src, nullptr);
 }
 D3D12_RESOURCE_BARRIER bToSrv[5]{};
 for (int i = 0; i < 5; ++i) {
 bToSrv[i].Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
 bToSrv[i].Transition = {texs[i], D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES,
 D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE};
 }
 cmd->ResourceBarrier(5, bToSrv);
 }
 void Reset() {
 readback.Reset();
 stgMask.Reset(); stgMv.Reset(); stgDep.Reset(); stgUi.Reset(); stgHud.Reset();
 output.Reset(); mask.Reset(); mv.Reset(); depth.Reset(); ui.Reset(); hudless.Reset();
 }
};
}
static int RunD3D12Consumer(const fs::path& distDir, int numFrames) {
 char dbgEnv[16]{};
 const bool wantDebug = (GetEnvironmentVariableA("WARPPULSE_D3D12_DEBUG", dbgEnv, sizeof(dbgEnv)) > 0 && dbgEnv[0] == '1');
 if (wantDebug) {
 ComPtr<ID3D12Debug> dbg;
 if (SUCCEEDED(D3D12GetDebugInterface(IID_PPV_ARGS(&dbg))) && dbg) {
 dbg->EnableDebugLayer();
 }
 }
 const DWORD flags = LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32;
 HMODULE hPredict = LoadLibraryExA((distDir / "warppulse_predict_plugin.dll").string().c_str(), nullptr, flags);
 HMODULE hLw = LoadLibraryExA((distDir / "warppulse_warp_plugin.dll").string().c_str(), nullptr, flags);
 HMODULE hWp = LoadLibraryExA((distDir / "warppulse.dll").string().c_str(), nullptr, flags);
 CHECK(hPredict && hLw && hWp, "Loaded all 3 DLLs from dist dir");
 if (!hPredict || !hLw || !hWp) return 1;
 auto fnPredictInit = reinterpret_cast<FnPredictInit>(GetProcAddress(hPredict, "WarpPulse_Predict_InitContext"));
 auto fnPredictShared = reinterpret_cast<FnPredictGetShared>(GetProcAddress(hPredict, "WarpPulse_Predict_GetInternalSharedData"));
 auto fnPredictShut = reinterpret_cast<FnPredictShutdown>(GetProcAddress(hPredict, "WarpPulse_Predict_ShutdownContext"));
 auto fnPredictPredict = reinterpret_cast<FnPredictPredict>(GetProcAddress(hPredict, "WarpPulse_Predict_PushCameraAndPredict"));
 if (g_stackMode) {
 CHECK(fnPredictPredict != nullptr, "Resolved WarpPulse_Predict_PushCameraAndPredict for --stack");
 }
 auto fnLwInit = reinterpret_cast<FnLwInit>(GetProcAddress(hLw, "WarpPulse_Warp_InitContext"));
 auto fnLwEval = reinterpret_cast<FnLwEvaluate>(GetProcAddress(hLw, "WarpPulse_Warp_Evaluate"));
 auto fnLwStats = reinterpret_cast<FnLwGetStats>(GetProcAddress(hLw, "WarpPulse_Warp_GetStats"));
 auto fnLwShut = reinterpret_cast<FnLwShutdown>(GetProcAddress(hLw, "WarpPulse_Warp_ShutdownContext"));
 auto fnWpInitExt = reinterpret_cast<FnWpInitExtD3D12>(GetProcAddress(hWp, "WarpPulse_InitExternalD3D12"));
 auto fnNgxCreate = reinterpret_cast<FnWpCreate>(GetProcAddress(hWp, "WarpPulse_CreateFeature"));
 auto fnWpEvalNat = reinterpret_cast<FnWpEvalNative>(GetProcAddress(hWp, "WarpPulse_EvaluateFeatureNative"));
 auto fnNgxRelease = reinterpret_cast<FnWpRelease>(GetProcAddress(hWp, "WarpPulse_ReleaseFeature"));
 auto fnWpShut = reinterpret_cast<FnWpShutdown>(GetProcAddress(hWp, "WarpPulse_Shutdown"));
 CHECK(fnPredictInit && fnPredictShared && fnPredictShut &&
 fnLwInit && fnLwEval && fnLwStats && fnLwShut &&
 fnWpInitExt && fnNgxCreate && fnWpEvalNat && fnNgxRelease && fnWpShut,
 "Resolved all required C-ABI exports");
 g_fnWpEvalNative = fnWpEvalNat;
 ComPtr<IDXGIFactory4> factory;
 ComPtr<ID3D12Device> device;
 ComPtr<ID3D12CommandQueue> queue;
 ComPtr<ID3D12CommandAllocator> alloc;
 ComPtr<ID3D12GraphicsCommandList> cmd;
 ComPtr<ID3D12Fence> fence;
 HANDLE fenceEvent = CreateEventW(nullptr, FALSE, FALSE, nullptr);
 UINT64 fenceVal = 0;
 const UINT factoryFlags = wantDebug ? DXGI_CREATE_FACTORY_DEBUG : 0u;
 CHECK(SUCCEEDED(CreateDXGIFactory2(factoryFlags, IID_PPV_ARGS(&factory))), "Created DXGI factory");
 ComPtr<IDXGIAdapter1> adapter;
 bool devOk = false;
 for (UINT i = 0; factory && factory->EnumAdapters1(i, &adapter) != DXGI_ERROR_NOT_FOUND; ++i) {
 DXGI_ADAPTER_DESC1 desc{};
 adapter->GetDesc1(&desc);
 if ((desc.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) != 0) { adapter.Reset(); continue; }
 if (SUCCEEDED(D3D12CreateDevice(adapter.Get(), D3D_FEATURE_LEVEL_12_0, IID_PPV_ARGS(&device)))) {
 devOk = true;
 break;
 }
 adapter.Reset();
 }
 CHECK(devOk, "Created caller-owned D3D12 hardware device");
 D3D12_COMMAND_QUEUE_DESC qd{};
 qd.Type = D3D12_COMMAND_LIST_TYPE_DIRECT;
 CHECK(SUCCEEDED(device->CreateCommandQueue(&qd, IID_PPV_ARGS(&queue))) &&
 SUCCEEDED(device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&alloc))) &&
 SUCCEEDED(device->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, alloc.Get(), nullptr, IID_PPV_ARGS(&cmd))) &&
 SUCCEEDED(cmd->Close()) &&
 SUCCEEDED(device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&fence))) &&
 fenceEvent != nullptr,
 "Created caller-owned D3D12 queue, command list, and fence");
 auto waitFence = [&]() -> bool {
 ++fenceVal;
 if (FAILED(queue->Signal(fence.Get(), fenceVal))) return false;
 if (fence->GetCompletedValue() < fenceVal) {
 if (FAILED(fence->SetEventOnCompletion(fenceVal, fenceEvent))) return false;
 return WaitForSingleObject(fenceEvent, 5000u) == WAIT_OBJECT_0;
 }
 return true;
 };
 const std::string shaderDir = (distDir / "shaders").string();
 CHECK(fnPredictInit() == 1u, "WarpPulse_Predict_InitContext succeeded");
 CHECK(fnWpInitExt(device.Get(), queue.Get(), shaderDir.c_str()) == 1u,
 "WarpPulse_InitExternalD3D12 succeeded");
 GpuScene scene;
 CHECK(scene.Create(device.Get()), "Created GPU-resident scene textures");
 uint64_t dummyHud = 1u, dummyDep = 2u, dummyOut = 3u, dummyUi = 4u, dummyMask = 5u;
 float idMat[16]{}, perspMat[16]{}, curMat[16]{};
 SetIdentity(idMat);
 MakePerspective(perspMat);
 SetIdentity(curMat);
 DemoParams params;
 params.setI32("WarpPulse.Output.Width", static_cast<int32_t>(scene.w));
 params.setI32("WarpPulse.Output.Height", static_cast<int32_t>(scene.h));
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
 void* handle = nullptr;
 CHECK(fnNgxCreate(15u, &params, &handle) == 1u && handle != nullptr, "CreateFeature(15) succeeded");
 CHECK(fnLwInit(reinterpret_cast<void*>(fnPredictShared),
 reinterpret_cast<void*>(&EvalCallbackTrampoline),
 handle) == 1u,
 "WarpPulse_Warp_InitContext succeeded");
 warppulse::wrapper::D3D12NativeResourceBindings nr{};
 nr.hudless = scene.hudless.Get();
 nr.ui = scene.ui.Get();
 nr.depth = scene.depth.Get();
 nr.motionVecs = scene.mv.Get();
 nr.noWarpMask = scene.mask.Get();
 nr.output = scene.output.Get();
 nr.scatterW = scene.w;
 nr.scatterH = scene.h;
 g_evalParams = &params;
 g_evalBindings = &nr;
 bool allFramesOk = true;
 for (int f = 0; f < numFrames; ++f) {
 const int mode = f % 3;
 if (mode == 0) {
 SetIdentity(curMat);
 params.setI32("WarpPulse.IsRenderedFrame", 1);
 } else if (mode == 1) {
 MakeYaw(0.01745329f, curMat);
 params.setI32("WarpPulse.IsRenderedFrame", 0);
 } else {
 MakeYaw(0.1745329f, curMat);
 params.setI32("WarpPulse.IsRenderedFrame", 0);
 }
 params.setPtr("WarpPulse.WorldToViewMatrix", curMat);
 float prevMat[16]{}; float predMat[16]{};
 const auto telemT0 = std::chrono::steady_clock::now();
 PredictConsumerCamera(fnPredictPredict, static_cast<uint32_t>(f + 1),
 curMat, perspMat, prevMat, predMat, params);
 ApplyConsumerResizeParams(params, f);
 if (FAILED(alloc->Reset()) || FAILED(cmd->Reset(alloc.Get(), nullptr))) {
 allFramesOk = false;
 break;
 }
 if (f == 0) {
 scene.FillAndUpload(cmd.Get());
 }
 const int32_t evalRc = fnLwEval(cmd.Get(), static_cast<uint32_t>(f + 1));
 if (f == numFrames - 1) {
 D3D12_RESOURCE_BARRIER toCopy{};
 toCopy.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
 toCopy.Transition = {scene.output.Get(), D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES,
 D3D12_RESOURCE_STATE_UNORDERED_ACCESS, D3D12_RESOURCE_STATE_COPY_SOURCE};
 cmd->ResourceBarrier(1, &toCopy);
 D3D12_TEXTURE_COPY_LOCATION dst{};
 dst.pResource = scene.readback.Get();
 dst.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
 dst.PlacedFootprint.Footprint.Format = DXGI_FORMAT_R32G32B32A32_FLOAT;
 dst.PlacedFootprint.Footprint.Width = scene.w;
 dst.PlacedFootprint.Footprint.Height = scene.h;
 dst.PlacedFootprint.Footprint.Depth = 1u;
 dst.PlacedFootprint.Footprint.RowPitch = scene.pitchOut;
 D3D12_TEXTURE_COPY_LOCATION src{};
 src.pResource = scene.output.Get();
 src.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
 cmd->CopyTextureRegion(&dst, 0, 0, 0, &src, nullptr);
 D3D12_RESOURCE_BARRIER toUav{};
 toUav.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
 toUav.Transition = {scene.output.Get(), D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES,
 D3D12_RESOURCE_STATE_COPY_SOURCE, D3D12_RESOURCE_STATE_UNORDERED_ACCESS};
 cmd->ResourceBarrier(1, &toUav);
 }
 if (evalRc != 0 || FAILED(cmd->Close())) {
 allFramesOk = false;
 break;
 }
 ID3D12CommandList* lists[1] = {cmd.Get()};
 queue->ExecuteCommandLists(1, lists);
 if (!waitFence()) {
 allFramesOk = false;
 break;
 }
 RecordConsumerTelemetry(f, "D3D12", scene.w, scene.h, mode,
 std::chrono::duration<double, std::milli>(
 std::chrono::steady_clock::now() - telemT0).count());
 }
 CHECK(allFramesOk, "All frames executed cleanly on caller-owned D3D12 queue");
 uint8_t* pOut = nullptr;
 uint32_t nonZeroPixels = 0u;
 if (SUCCEEDED(scene.readback->Map(0, nullptr, reinterpret_cast<void**>(&pOut))) && pOut) {
 for (uint32_t y = 0; y < scene.h; ++y) {
 const auto* row = reinterpret_cast<const float*>(pOut + static_cast<size_t>(y) * scene.pitchOut);
 for (uint32_t x = 0; x < scene.w; ++x) {
 if (row[x * 4 + 0] > 0.0f || row[x * 4 + 1] > 0.0f || row[x * 4 + 2] > 0.0f) {
 ++nonZeroPixels;
 }
 }
 }
 scene.readback->Unmap(0, nullptr);
 }
 CHECK(nonZeroPixels == scene.w * scene.h, "Readback output contains all non-zero pixels");
 StackStats stats{};
 fnLwStats(&stats.pclMarkers, &stats.fenceWaits, &stats.wpEvals, &stats.hasPredict);
 CHECK(stats.wpEvals == numFrames, "GetStats reported exact wpEvals count");
 CHECK(stats.hasPredict == 1u, "GetStats reported active Predict handshake");
 CHECK(fnNgxRelease(handle) == 1u, "ReleaseFeature succeeded");
 fnLwShut();
 fnPredictShut();
 fnWpShut();
 if (wantDebug) {
 CHECK(CountDebugErrors(device.Get()) == 0u, "D3D12 debug layer reported 0 errors");
 }
 scene.Reset();
 cmd.Reset();
 alloc.Reset();
 queue.Reset();
 fence.Reset();
 if (fenceEvent) CloseHandle(fenceEvent);
 device.Reset();
 adapter.Reset();
 factory.Reset();
 CHECK(FreeLibrary(hWp) != 0, "FreeLibrary(warppulse.dll) succeeded");
 CHECK(FreeLibrary(hLw) != 0, "FreeLibrary(warppulse_warp_plugin.dll) succeeded");
 CHECK(FreeLibrary(hPredict) != 0, "FreeLibrary(warppulse_predict_plugin.dll) succeeded");
 return g_failures == 0 ? 0 : 1;
}
static int RunD3D11Consumer(const fs::path& distDir, int numFrames) {
 constexpr uint32_t W = 256u;
 constexpr uint32_t H = 144u;
 char dbgEnv[16]{};
 const bool wantDebug = (GetEnvironmentVariableA("WARPPULSE_D3D12_DEBUG", dbgEnv, sizeof(dbgEnv)) > 0 && dbgEnv[0] == '1');
 if (wantDebug) {
 ComPtr<ID3D12Debug> dbg;
 if (SUCCEEDED(D3D12GetDebugInterface(IID_PPV_ARGS(&dbg))) && dbg) {
 dbg->EnableDebugLayer();
 }
 }
 const DWORD flags = LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32;
 HMODULE hPredict = LoadLibraryExA((distDir / "warppulse_predict_plugin.dll").string().c_str(), nullptr, flags);
 HMODULE hLw = LoadLibraryExA((distDir / "warppulse_warp_plugin.dll").string().c_str(), nullptr, flags);
 HMODULE hWp = LoadLibraryExA((distDir / "warppulse.dll").string().c_str(), nullptr, flags);
 CHECK(hPredict && hLw && hWp, "Loaded all 3 DLLs from dist dir");
 if (!hPredict || !hLw || !hWp) return 1;
 auto fnPredictInit = reinterpret_cast<FnPredictInit>(GetProcAddress(hPredict, "WarpPulse_Predict_InitContext"));
 auto fnPredictShared = reinterpret_cast<FnPredictGetShared>(GetProcAddress(hPredict, "WarpPulse_Predict_GetInternalSharedData"));
 auto fnPredictShut = reinterpret_cast<FnPredictShutdown>(GetProcAddress(hPredict, "WarpPulse_Predict_ShutdownContext"));
 auto fnPredictPredict = reinterpret_cast<FnPredictPredict>(GetProcAddress(hPredict, "WarpPulse_Predict_PushCameraAndPredict"));
 if (g_stackMode) {
 CHECK(fnPredictPredict != nullptr, "Resolved WarpPulse_Predict_PushCameraAndPredict for --stack");
 }
 auto fnLwInit = reinterpret_cast<FnLwInit>(GetProcAddress(hLw, "WarpPulse_Warp_InitContext"));
 auto fnLwEval = reinterpret_cast<FnLwEvaluate>(GetProcAddress(hLw, "WarpPulse_Warp_Evaluate"));
 auto fnLwStats = reinterpret_cast<FnLwGetStats>(GetProcAddress(hLw, "WarpPulse_Warp_GetStats"));
 auto fnLwShut = reinterpret_cast<FnLwShutdown>(GetProcAddress(hLw, "WarpPulse_Warp_ShutdownContext"));
 auto fnWpInitExt11 = reinterpret_cast<FnWpInitExtD3D11>(GetProcAddress(hWp, "WarpPulse_InitExternalD3D11"));
 auto fnNgxCreate = reinterpret_cast<FnWpCreate>(GetProcAddress(hWp, "WarpPulse_CreateFeature"));
 auto fnWpEvalNat = reinterpret_cast<FnWpEvalNative>(GetProcAddress(hWp, "WarpPulse_EvaluateFeatureNative"));
 auto fnNgxRelease = reinterpret_cast<FnWpRelease>(GetProcAddress(hWp, "WarpPulse_ReleaseFeature"));
 auto fnWpShut = reinterpret_cast<FnWpShutdown>(GetProcAddress(hWp, "WarpPulse_Shutdown"));
 CHECK(fnPredictInit && fnPredictShared && fnPredictShut &&
 fnLwInit && fnLwEval && fnLwStats && fnLwShut &&
 fnWpInitExt11 && fnNgxCreate && fnWpEvalNat && fnNgxRelease && fnWpShut,
 "Resolved all required D3D11-on-12 C-ABI exports");
 g_fnWpEvalNative = fnWpEvalNat;
 ComPtr<IDXGIFactory4> factory;
 ComPtr<ID3D12Device> device;
 ComPtr<ID3D12CommandQueue> queue;
 ComPtr<ID3D12CommandAllocator> alloc;
 ComPtr<ID3D12GraphicsCommandList> cmd;
 ComPtr<ID3D12Fence> fence;
 HANDLE fenceEvent = CreateEventW(nullptr, FALSE, FALSE, nullptr);
 UINT64 fenceVal = 0;
 CHECK(SUCCEEDED(CreateDXGIFactory2(wantDebug ? DXGI_CREATE_FACTORY_DEBUG : 0u, IID_PPV_ARGS(&factory))),
 "Created DXGI factory");
 ComPtr<IDXGIAdapter1> adapter;
 bool devOk = false;
 for (UINT i = 0; factory && factory->EnumAdapters1(i, &adapter) != DXGI_ERROR_NOT_FOUND; ++i) {
 DXGI_ADAPTER_DESC1 desc{};
 adapter->GetDesc1(&desc);
 if ((desc.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) != 0) { adapter.Reset(); continue; }
 if (SUCCEEDED(D3D12CreateDevice(adapter.Get(), D3D_FEATURE_LEVEL_12_0, IID_PPV_ARGS(&device)))) {
 devOk = true;
 break;
 }
 adapter.Reset();
 }
 CHECK(devOk, "Created caller-owned D3D12 hardware device");
 if (wantDebug && device) {
 ComPtr<ID3D12InfoQueue> iq;
 if (SUCCEEDED(device->QueryInterface(IID_PPV_ARGS(&iq))) && iq) {
 D3D12_MESSAGE_ID denyIds[] = { D3D12_MESSAGE_ID_REFLECTSHAREDPROPERTIES_INVALIDOBJECT };
 D3D12_INFO_QUEUE_FILTER filter{};
 filter.DenyList.NumIDs = 1u;
 filter.DenyList.pIDList = denyIds;
 iq->AddStorageFilterEntries(&filter);
 }
 }
 D3D12_COMMAND_QUEUE_DESC qd{};
 qd.Type = D3D12_COMMAND_LIST_TYPE_DIRECT;
 CHECK(SUCCEEDED(device->CreateCommandQueue(&qd, IID_PPV_ARGS(&queue))) &&
 SUCCEEDED(device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&alloc))) &&
 SUCCEEDED(device->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, alloc.Get(), nullptr, IID_PPV_ARGS(&cmd))) &&
 SUCCEEDED(cmd->Close()) &&
 SUCCEEDED(device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&fence))) &&
 fenceEvent != nullptr,
 "Created caller-owned D3D12 queue, command list, and fence");
 ComPtr<ID3D11Device> d3d11Dev;
 ComPtr<ID3D11DeviceContext> d3d11Ctx;
 ComPtr<ID3D11On12Device> d3d11On12;
 IUnknown* queues[1] = {queue.Get()};
 const D3D_FEATURE_LEVEL levels[] = {D3D_FEATURE_LEVEL_11_1, D3D_FEATURE_LEVEL_11_0};
 D3D_FEATURE_LEVEL chosen = D3D_FEATURE_LEVEL_11_0;
 CHECK(SUCCEEDED(D3D11On12CreateDevice(device.Get(), 0u, levels, 2u, queues, 1u, 0u,
 &d3d11Dev, &d3d11Ctx, &chosen)) &&
 SUCCEEDED(d3d11Dev.As(&d3d11On12)),
 "Created caller-owned D3D11-on-12 device and context");
 auto waitFence = [&]() -> bool {
 ++fenceVal;
 if (FAILED(queue->Signal(fence.Get(), fenceVal))) return false;
 if (fence->GetCompletedValue() < fenceVal) {
 if (FAILED(fence->SetEventOnCompletion(fenceVal, fenceEvent))) return false;
 return WaitForSingleObject(fenceEvent, 5000u) == WAIT_OBJECT_0;
 }
 return true;
 };
 const std::string shaderDir = (distDir / "shaders").string();
 CHECK(fnPredictInit() == 1u, "WarpPulse_Predict_InitContext succeeded");
 CHECK(fnWpInitExt11(device.Get(), queue.Get(), d3d11Dev.Get(), d3d11Ctx.Get(), shaderDir.c_str()) == 1u,
 "WarpPulse_InitExternalD3D11 succeeded");
 auto makeTex = [&](DXGI_FORMAT fmt, D3D12_RESOURCE_FLAGS fl, D3D12_RESOURCE_STATES st,
 ComPtr<ID3D12Resource>& out) {
 D3D12_HEAP_PROPERTIES hp{}; hp.Type = D3D12_HEAP_TYPE_DEFAULT;
 D3D12_RESOURCE_DESC rd{}; rd.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
 rd.Width = W; rd.Height = H; rd.DepthOrArraySize = 1; rd.MipLevels = 1;
 rd.Format = fmt; rd.SampleDesc.Count = 1; rd.Flags = fl;
 return SUCCEEDED(device->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &rd, st, nullptr, IID_PPV_ARGS(&out)));
 };
 ComPtr<ID3D12Resource> d12Hud, d12Ui, d12Dep, d12Mv, d12Mask, d12Out;
 CHECK(makeTex(DXGI_FORMAT_R32G32B32A32_FLOAT, D3D12_RESOURCE_FLAG_NONE, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE, d12Hud) &&
 makeTex(DXGI_FORMAT_R32G32B32A32_FLOAT, D3D12_RESOURCE_FLAG_NONE, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE, d12Ui) &&
 makeTex(DXGI_FORMAT_R32_FLOAT, D3D12_RESOURCE_FLAG_NONE, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE, d12Dep) &&
 makeTex(DXGI_FORMAT_R32G32_FLOAT, D3D12_RESOURCE_FLAG_NONE, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE, d12Mv) &&
 makeTex(DXGI_FORMAT_R8_UINT, D3D12_RESOURCE_FLAG_NONE, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE, d12Mask) &&
 makeTex(DXGI_FORMAT_R32G32B32A32_FLOAT, D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS, D3D12_RESOURCE_STATE_UNORDERED_ACCESS, d12Out),
 "Created D3D12 textures for D3D11-on-12 wrapping");
 D3D11_RESOURCE_FLAGS fSrv{}; fSrv.BindFlags = D3D11_BIND_SHADER_RESOURCE;
 D3D11_RESOURCE_FLAGS fUav{}; fUav.BindFlags = D3D11_BIND_UNORDERED_ACCESS;
 ComPtr<ID3D11Resource> wHud, wUi, wDep, wMv, wMask, wOut;
 CHECK(SUCCEEDED(d3d11On12->CreateWrappedResource(d12Hud.Get(), &fSrv, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE, IID_PPV_ARGS(&wHud))) &&
 SUCCEEDED(d3d11On12->CreateWrappedResource(d12Ui.Get(), &fSrv, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE, IID_PPV_ARGS(&wUi))) &&
 SUCCEEDED(d3d11On12->CreateWrappedResource(d12Dep.Get(), &fSrv, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE, IID_PPV_ARGS(&wDep))) &&
 SUCCEEDED(d3d11On12->CreateWrappedResource(d12Mv.Get(), &fSrv, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE, IID_PPV_ARGS(&wMv))) &&
 SUCCEEDED(d3d11On12->CreateWrappedResource(d12Mask.Get(), &fSrv, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE, IID_PPV_ARGS(&wMask))) &&
 SUCCEEDED(d3d11On12->CreateWrappedResource(d12Out.Get(), &fUav, D3D12_RESOURCE_STATE_UNORDERED_ACCESS, D3D12_RESOURCE_STATE_UNORDERED_ACCESS, IID_PPV_ARGS(&wOut))),
 "Wrapped all 6 D3D12 textures for D3D11-on-12 integration");
 std::vector<float> hudData(static_cast<size_t>(W) * H * 4u);
 std::vector<float> uiData(static_cast<size_t>(W) * H * 4u, 0.0f);
 std::vector<float> depData(static_cast<size_t>(W) * H, 0.0f);
 std::vector<float> mvData(static_cast<size_t>(W) * H * 2u, 0.0f);
 std::vector<uint8_t> maskData(static_cast<size_t>(W) * H, 0u);
 for (uint32_t y = 0; y < H; ++y) {
 for (uint32_t x = 0; x < W; ++x) {
 const bool fg = (x >= W / 3u && x < (2u * W) / 3u && y >= H / 3u && y < (2u * H) / 3u);
 const size_t idx = static_cast<size_t>(y) * W + x;
 hudData[idx * 4 + 0] = fg ? 0.90f : 0.20f;
 hudData[idx * 4 + 1] = fg ? 0.45f : 0.35f;
 hudData[idx * 4 + 2] = fg ? 0.15f : 0.55f;
 hudData[idx * 4 + 3] = 1.0f;
 depData[idx] = fg ? 0.85f : 0.25f;
 mvData[idx * 2 + 0] = fg ? 4.0f : 0.0f;
 mvData[idx * 2 + 1] = 0.0f;
 if (y < 16u && x < 64u) {
 uiData[idx * 4 + 0] = 0.1f; uiData[idx * 4 + 1] = 0.9f;
 uiData[idx * 4 + 2] = 0.4f; uiData[idx * 4 + 3] = 0.5f;
 maskData[idx] = 1u;
 }
 }
 }
 d3d11Ctx->UpdateSubresource(wHud.Get(), 0u, nullptr, hudData.data(), W * 16u, 0u);
 d3d11Ctx->UpdateSubresource(wUi.Get(), 0u, nullptr, uiData.data(), W * 16u, 0u);
 d3d11Ctx->UpdateSubresource(wDep.Get(), 0u, nullptr, depData.data(), W * 4u, 0u);
 d3d11Ctx->UpdateSubresource(wMv.Get(), 0u, nullptr, mvData.data(), W * 8u, 0u);
 d3d11Ctx->UpdateSubresource(wMask.Get(), 0u, nullptr, maskData.data(), W, 0u);
 ID3D11Resource* allWrapped[6] = {wHud.Get(), wUi.Get(), wDep.Get(), wMv.Get(), wMask.Get(), wOut.Get()};
 d3d11On12->ReleaseWrappedResources(allWrapped, 6u);
 d3d11Ctx->Flush();
 uint64_t dummyHud = 1u, dummyDep = 2u, dummyOut = 3u, dummyUi = 4u, dummyMask = 5u;
 float idMat[16]{}, perspMat[16]{}, curMat[16]{};
 SetIdentity(idMat); MakePerspective(perspMat); SetIdentity(curMat);
 DemoParams params;
 params.setI32("WarpPulse.Output.Width", static_cast<int32_t>(W));
 params.setI32("WarpPulse.Output.Height", static_cast<int32_t>(H));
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
 void* handle = nullptr;
 CHECK(fnNgxCreate(15u, &params, &handle) == 1u && handle != nullptr, "CreateFeature(15) succeeded");
 CHECK(fnLwInit(reinterpret_cast<void*>(fnPredictShared),
 reinterpret_cast<void*>(&EvalCallbackTrampoline),
 handle) == 1u,
 "WarpPulse_Warp_InitContext succeeded");
 warppulse::wrapper::D3D12NativeResourceBindings nr{};
 nr.hudless = d12Hud.Get();
 nr.ui = d12Ui.Get();
 nr.depth = d12Dep.Get();
 nr.motionVecs = d12Mv.Get();
 nr.noWarpMask = d12Mask.Get();
 nr.output = d12Out.Get();
 nr.scatterW = W;
 nr.scatterH = H;
 g_evalParams = &params;
 g_evalBindings = &nr;
 bool allFramesOk = true;
 for (int f = 0; f < numFrames; ++f) {
 const int mode = f % 3;
 if (mode == 0) {
 SetIdentity(curMat);
 params.setI32("WarpPulse.IsRenderedFrame", 1);
 } else if (mode == 1) {
 MakeYaw(0.01745329f, curMat);
 params.setI32("WarpPulse.IsRenderedFrame", 0);
 } else {
 MakeYaw(0.1745329f, curMat);
 params.setI32("WarpPulse.IsRenderedFrame", 0);
 }
 params.setPtr("WarpPulse.WorldToViewMatrix", curMat);
 float prevMat[16]{}; float predMat[16]{};
 const auto telemT0 = std::chrono::steady_clock::now();
 PredictConsumerCamera(fnPredictPredict, static_cast<uint32_t>(f + 1),
 curMat, perspMat, prevMat, predMat, params);
 ApplyConsumerResizeParams(params, f);
 if (FAILED(alloc->Reset()) || FAILED(cmd->Reset(alloc.Get(), nullptr))) {
 allFramesOk = false;
 break;
 }
 const int32_t evalRc = fnLwEval(cmd.Get(), static_cast<uint32_t>(f + 1));
 if (evalRc != 0 || FAILED(cmd->Close())) {
 allFramesOk = false;
 break;
 }
 ID3D12CommandList* lists[1] = {cmd.Get()};
 queue->ExecuteCommandLists(1, lists);
 if (!waitFence()) {
 allFramesOk = false;
 break;
 }
 RecordConsumerTelemetry(f, "D3D11On12", W, H, mode,
 std::chrono::duration<double, std::milli>(
 std::chrono::steady_clock::now() - telemT0).count());
 }
 CHECK(allFramesOk, "All frames executed cleanly via D3D11-on-12 integration");
 D3D11_TEXTURE2D_DESC sd{};
 sd.Width = W; sd.Height = H; sd.MipLevels = 1u; sd.ArraySize = 1u;
 sd.Format = DXGI_FORMAT_R32G32B32A32_FLOAT; sd.SampleDesc.Count = 1u;
 sd.Usage = D3D11_USAGE_STAGING; sd.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
 ComPtr<ID3D11Texture2D> staging;
 uint32_t nonZeroPixels = 0u;
 bool allFinite = true;
 if (SUCCEEDED(d3d11Dev->CreateTexture2D(&sd, nullptr, &staging))) {
 ID3D11Resource* outArr[1] = {wOut.Get()};
 d3d11On12->AcquireWrappedResources(outArr, 1u);
 d3d11Ctx->CopyResource(staging.Get(), wOut.Get());
 D3D11_MAPPED_SUBRESOURCE mapped{};
 if (SUCCEEDED(d3d11Ctx->Map(staging.Get(), 0u, D3D11_MAP_READ, 0u, &mapped))) {
 for (uint32_t y = 0; y < H; ++y) {
 const auto* row = reinterpret_cast<const float*>(
 static_cast<const uint8_t*>(mapped.pData) + static_cast<size_t>(y) * mapped.RowPitch);
 for (uint32_t x = 0; x < W; ++x) {
 const float r = row[x * 4 + 0], g = row[x * 4 + 1], b = row[x * 4 + 2], a = row[x * 4 + 3];
 if (!std::isfinite(r) || !std::isfinite(g) || !std::isfinite(b) || !std::isfinite(a)) allFinite = false;
 if (r > 0.0f || g > 0.0f || b > 0.0f) ++nonZeroPixels;
 }
 }
 d3d11Ctx->Unmap(staging.Get(), 0u);
 }
 d3d11On12->ReleaseWrappedResources(outArr, 1u);
 d3d11Ctx->Flush();
 }
 CHECK(allFinite && nonZeroPixels == W * H, "D3D11-on-12 readback output is finite and all non-zero pixels");
 StackStats stats{};
 fnLwStats(&stats.pclMarkers, &stats.fenceWaits, &stats.wpEvals, &stats.hasPredict);
 CHECK(stats.wpEvals == numFrames, "GetStats reported exact wpEvals count");
 CHECK(stats.hasPredict == 1u, "GetStats reported active Predict handshake");
 CHECK(fnNgxRelease(handle) == 1u, "ReleaseFeature succeeded");
 fnLwShut();
 fnPredictShut();
 fnWpShut();
 if (wantDebug) {
 CHECK(CountDebugErrors(device.Get()) == 0u, "D3D12 debug layer reported 0 errors");
 }
 staging.Reset();
 wOut.Reset(); wMask.Reset(); wMv.Reset(); wDep.Reset(); wUi.Reset(); wHud.Reset();
 d12Out.Reset(); d12Mask.Reset(); d12Mv.Reset(); d12Dep.Reset(); d12Ui.Reset(); d12Hud.Reset();
 if (d3d11Ctx) { d3d11Ctx->ClearState(); d3d11Ctx->Flush(); }
 waitFence();
 d3d11On12.Reset(); d3d11Ctx.Reset(); d3d11Dev.Reset();
 cmd.Reset(); alloc.Reset(); queue.Reset(); fence.Reset();
 if (fenceEvent) CloseHandle(fenceEvent);
 device.Reset(); adapter.Reset(); factory.Reset();
 CHECK(FreeLibrary(hWp) != 0, "FreeLibrary(warppulse.dll) succeeded");
 CHECK(FreeLibrary(hLw) != 0, "FreeLibrary(warppulse_warp_plugin.dll) succeeded");
 CHECK(FreeLibrary(hPredict) != 0, "FreeLibrary(warppulse_predict_plugin.dll) succeeded");
 return g_failures == 0 ? 0 : 1;
}
static int RunVulkanConsumer(const fs::path& distDir, int numFrames) {
 constexpr uint32_t W = 256u;
 constexpr uint32_t H = 144u;
 const DWORD flags = LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32;
 HMODULE hPredict = LoadLibraryExA((distDir / "warppulse_predict_plugin.dll").string().c_str(), nullptr, flags);
 HMODULE hLw = LoadLibraryExA((distDir / "warppulse_warp_plugin.dll").string().c_str(), nullptr, flags);
 HMODULE hWp = LoadLibraryExA((distDir / "warppulse.dll").string().c_str(), nullptr, flags);
 CHECK(hPredict && hLw && hWp, "Loaded all 3 DLLs from dist dir");
 if (!hPredict || !hLw || !hWp) return 1;
 auto fnPredictInit = reinterpret_cast<FnPredictInit>(GetProcAddress(hPredict, "WarpPulse_Predict_InitContext"));
 auto fnPredictShared = reinterpret_cast<FnPredictGetShared>(GetProcAddress(hPredict, "WarpPulse_Predict_GetInternalSharedData"));
 auto fnPredictShut = reinterpret_cast<FnPredictShutdown>(GetProcAddress(hPredict, "WarpPulse_Predict_ShutdownContext"));
 auto fnPredictPredict = reinterpret_cast<FnPredictPredict>(GetProcAddress(hPredict, "WarpPulse_Predict_PushCameraAndPredict"));
 if (g_stackMode) {
 CHECK(fnPredictPredict != nullptr, "Resolved WarpPulse_Predict_PushCameraAndPredict for --stack");
 }
 auto fnLwInit = reinterpret_cast<FnLwInit>(GetProcAddress(hLw, "WarpPulse_Warp_InitContext"));
 auto fnLwEval = reinterpret_cast<FnLwEvaluate>(GetProcAddress(hLw, "WarpPulse_Warp_Evaluate"));
 auto fnLwStats = reinterpret_cast<FnLwGetStats>(GetProcAddress(hLw, "WarpPulse_Warp_GetStats"));
 auto fnLwShut = reinterpret_cast<FnLwShutdown>(GetProcAddress(hLw, "WarpPulse_Warp_ShutdownContext"));
 auto fnNgxInitExtVk = reinterpret_cast<FnWpInitExtVk>(GetProcAddress(hWp, "WarpPulse_InitExternalVulkan"));
 auto fnNgxCreate = reinterpret_cast<FnWpCreate>(GetProcAddress(hWp, "WarpPulse_CreateFeature"));
 auto fnWpEvalNat = reinterpret_cast<FnWpEvalNative>(GetProcAddress(hWp, "WarpPulse_EvaluateFeatureNative"));
 auto fnNgxRelease = reinterpret_cast<FnWpRelease>(GetProcAddress(hWp, "WarpPulse_ReleaseFeature"));
 auto fnWpShut = reinterpret_cast<FnWpShutdown>(GetProcAddress(hWp, "WarpPulse_Shutdown"));
 CHECK(fnPredictInit && fnPredictShared && fnPredictShut &&
 fnLwInit && fnLwEval && fnLwStats && fnLwShut &&
 fnNgxInitExtVk && fnNgxCreate && fnWpEvalNat && fnNgxRelease && fnWpShut,
 "Resolved all required Vulkan C-ABI exports");
 g_fnWpEvalNative = fnWpEvalNat;
 VkApplicationInfo appInfo{};
 appInfo.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
 appInfo.pApplicationName = "warppulse_dist_consumer";
 appInfo.apiVersion = VK_API_VERSION_1_3;
 VkInstanceCreateInfo ici{};
 ici.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
 ici.pApplicationInfo = &appInfo;
 VkInstance instance = VK_NULL_HANDLE;
 CHECK(vkCreateInstance(&ici, nullptr, &instance) == VK_SUCCESS, "Created caller-owned Vulkan 1.3 instance");
 if (instance == VK_NULL_HANDLE) return 1;
 uint32_t pdCount = 0;
 vkEnumeratePhysicalDevices(instance, &pdCount, nullptr);
 std::vector<VkPhysicalDevice> pds(pdCount);
 if (pdCount > 0) vkEnumeratePhysicalDevices(instance, &pdCount, pds.data());
 VkPhysicalDevice chosenPd = VK_NULL_HANDLE;
 uint32_t chosenQf = 0;
 for (VkPhysicalDevice pd : pds) {
 VkPhysicalDeviceVulkan12Features vk12{};
 vk12.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES;
 VkPhysicalDeviceFeatures2 f2{};
 f2.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2;
 f2.pNext = &vk12;
 vkGetPhysicalDeviceFeatures2(pd, &f2);
 if (!f2.features.shaderInt64 || !vk12.shaderBufferInt64Atomics) continue;
 uint32_t qc = 0;
 vkGetPhysicalDeviceQueueFamilyProperties(pd, &qc, nullptr);
 std::vector<VkQueueFamilyProperties> qps(qc);
 vkGetPhysicalDeviceQueueFamilyProperties(pd, &qc, qps.data());
 for (uint32_t qi = 0; qi < qc; ++qi) {
 if (qps[qi].queueFlags & VK_QUEUE_COMPUTE_BIT) {
 chosenPd = pd;
 chosenQf = qi;
 break;
 }
 }
 if (chosenPd != VK_NULL_HANDLE) break;
 }
 CHECK(chosenPd != VK_NULL_HANDLE, "Found Vulkan 1.3 physical device with shaderBufferInt64Atomics");
 if (chosenPd == VK_NULL_HANDLE) {
 vkDestroyInstance(instance, nullptr);
 return 1;
 }
 float qPrio = 1.0f;
 VkDeviceQueueCreateInfo qci{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO, nullptr, 0, chosenQf, 1, &qPrio};
 VkPhysicalDeviceVulkan12Features en12{};
 en12.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES;
 en12.shaderBufferInt64Atomics = VK_TRUE;
 VkPhysicalDeviceFeatures2 en2{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2, &en12, {}};
 en2.features.shaderInt64 = VK_TRUE;
 VkDeviceCreateInfo dci{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO, &en2, 0, 1, &qci, 0, nullptr, 0, nullptr, nullptr};
 VkDevice dev = VK_NULL_HANDLE;
 CHECK(vkCreateDevice(chosenPd, &dci, nullptr, &dev) == VK_SUCCESS, "Created caller-owned Vulkan 1.3 device");
 if (dev == VK_NULL_HANDLE) {
 vkDestroyInstance(instance, nullptr);
 return 1;
 }
 VkQueue queue = VK_NULL_HANDLE;
 vkGetDeviceQueue(dev, chosenQf, 0, &queue);
 VkCommandPool pool = VK_NULL_HANDLE;
 VkCommandPoolCreateInfo cpci{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO, nullptr,
 VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT, chosenQf};
 VkCommandBuffer cmd = VK_NULL_HANDLE;
 VkFence fence = VK_NULL_HANDLE;
 VkFenceCreateInfo fci{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO, nullptr, 0};
 bool infraOk = (vkCreateCommandPool(dev, &cpci, nullptr, &pool) == VK_SUCCESS);
 if (infraOk) {
 VkCommandBufferAllocateInfo cbai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, nullptr,
 pool, VK_COMMAND_BUFFER_LEVEL_PRIMARY, 1};
 infraOk = (vkAllocateCommandBuffers(dev, &cbai, &cmd) == VK_SUCCESS) &&
 (vkCreateFence(dev, &fci, nullptr, &fence) == VK_SUCCESS);
 }
 CHECK(infraOk, "Created caller-owned Vulkan queue, command pool, buffer, and fence");
 const std::string shaderDir = (distDir / "shaders").string();
 CHECK(fnPredictInit() == 1u, "WarpPulse_Predict_InitContext succeeded");
 CHECK(fnNgxInitExtVk(chosenPd, dev, queue, chosenQf, shaderDir.c_str()) == 1u,
 "WarpPulse_InitExternalVulkan succeeded");
 auto findMem = [&](uint32_t filter, VkMemoryPropertyFlags props) -> uint32_t {
 VkPhysicalDeviceMemoryProperties mp{};
 vkGetPhysicalDeviceMemoryProperties(chosenPd, &mp);
 for (uint32_t i = 0; i < mp.memoryTypeCount; ++i) {
 if ((filter & (1u << i)) != 0u && (mp.memoryTypes[i].propertyFlags & props) == props) return i;
 }
 return UINT32_MAX;
 };
 auto makeBuf = [&](VkDeviceSize bytes, VkBufferUsageFlags usage, VkMemoryPropertyFlags props,
 VkBuffer& outBuf, VkDeviceMemory& outMem) -> bool {
 VkBufferCreateInfo bi{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, nullptr, 0, bytes, usage,
 VK_SHARING_MODE_EXCLUSIVE, 0, nullptr};
 if (vkCreateBuffer(dev, &bi, nullptr, &outBuf) != VK_SUCCESS) return false;
 VkMemoryRequirements mr{};
 vkGetBufferMemoryRequirements(dev, outBuf, &mr);
 const uint32_t mt = findMem(mr.memoryTypeBits, props);
 if (mt == UINT32_MAX) return false;
 VkMemoryAllocateInfo mai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, nullptr, mr.size, mt};
 if (vkAllocateMemory(dev, &mai, nullptr, &outMem) != VK_SUCCESS) return false;
 return vkBindBufferMemory(dev, outBuf, outMem, 0) == VK_SUCCESS;
 };
 struct VkTex {
 VkImage img = VK_NULL_HANDLE;
 VkDeviceMemory mem = VK_NULL_HANDLE;
 VkImageView view = VK_NULL_HANDLE;
 VkBuffer stg = VK_NULL_HANDLE;
 VkDeviceMemory stgMem = VK_NULL_HANDLE;
 };
 auto makeImg = [&](VkFormat fmt, VkImageUsageFlags usage, VkTex& o) -> bool {
 VkImageCreateInfo ii{};
 ii.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
 ii.imageType = VK_IMAGE_TYPE_2D;
 ii.format = fmt;
 ii.extent = {W, H, 1u};
 ii.mipLevels = 1;
 ii.arrayLayers = 1;
 ii.samples = VK_SAMPLE_COUNT_1_BIT;
 ii.tiling = VK_IMAGE_TILING_OPTIMAL;
 ii.usage = usage;
 ii.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
 if (vkCreateImage(dev, &ii, nullptr, &o.img) != VK_SUCCESS) return false;
 VkMemoryRequirements mr{};
 vkGetImageMemoryRequirements(dev, o.img, &mr);
 const uint32_t mt = findMem(mr.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
 if (mt == UINT32_MAX) return false;
 VkMemoryAllocateInfo mai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, nullptr, mr.size, mt};
 if (vkAllocateMemory(dev, &mai, nullptr, &o.mem) != VK_SUCCESS) return false;
 if (vkBindImageMemory(dev, o.img, o.mem, 0) != VK_SUCCESS) return false;
 VkImageViewCreateInfo vi{};
 vi.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
 vi.image = o.img;
 vi.viewType = VK_IMAGE_VIEW_TYPE_2D;
 vi.format = fmt;
 vi.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
 return vkCreateImageView(dev, &vi, nullptr, &o.view) == VK_SUCCESS;
 };
 auto barrier = [&](VkImage img, VkImageLayout ol, VkImageLayout nl,
 VkAccessFlags sa, VkAccessFlags da,
 VkPipelineStageFlags ss, VkPipelineStageFlags ds) {
 VkImageMemoryBarrier b{};
 b.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
 b.oldLayout = ol;
 b.newLayout = nl;
 b.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
 b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
 b.image = img;
 b.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
 b.srcAccessMask = sa;
 b.dstAccessMask = da;
 vkCmdPipelineBarrier(cmd, ss, ds, 0, 0, nullptr, 0, nullptr, 1, &b);
 };
 auto submitAndWait = [&]() -> bool {
 vkResetFences(dev, 1, &fence);
 VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO, nullptr, 0, nullptr, nullptr, 1, &cmd, 0, nullptr};
 if (vkQueueSubmit(queue, 1, &si, fence) != VK_SUCCESS) return false;
 return vkWaitForFences(dev, 1, &fence, VK_TRUE, 5000000000ULL) == VK_SUCCESS;
 };
 std::vector<float> hudData(static_cast<size_t>(W) * H * 4u);
 std::vector<float> uiData(static_cast<size_t>(W) * H * 4u, 0.0f);
 std::vector<float> depData(static_cast<size_t>(W) * H, 0.0f);
 std::vector<float> mvData(static_cast<size_t>(W) * H * 2u, 0.0f);
 std::vector<uint8_t> maskData(static_cast<size_t>(W) * H, 0u);
 for (uint32_t y = 0; y < H; ++y) {
 for (uint32_t x = 0; x < W; ++x) {
 const bool fg = (x >= W / 3u && x < (2u * W) / 3u && y >= H / 3u && y < (2u * H) / 3u);
 const size_t idx = static_cast<size_t>(y) * W + x;
 hudData[idx * 4 + 0] = fg ? 0.90f : 0.20f;
 hudData[idx * 4 + 1] = fg ? 0.45f : 0.35f;
 hudData[idx * 4 + 2] = fg ? 0.15f : 0.55f;
 hudData[idx * 4 + 3] = 1.0f;
 depData[idx] = fg ? 0.85f : 0.25f;
 mvData[idx * 2 + 0] = fg ? 4.0f : 0.0f;
 mvData[idx * 2 + 1] = 0.0f;
 if (y < 16u && x < 64u) {
 uiData[idx * 4 + 0] = 0.1f;
 uiData[idx * 4 + 1] = 0.9f;
 uiData[idx * 4 + 2] = 0.4f;
 uiData[idx * 4 + 3] = 0.5f;
 maskData[idx] = 1u;
 }
 }
 }
 VkTex tex[5]{}, outTex{};
 VkBuffer readback = VK_NULL_HANDLE;
 VkDeviceMemory readbackMem = VK_NULL_HANDLE;
 const VkDeviceSize rbBytes = static_cast<VkDeviceSize>(W) * H * 16u;
 auto uploadTex = [&](int slot, VkFormat fmt, uint32_t bpp, const void* src) -> bool {
 const VkDeviceSize bytes = static_cast<VkDeviceSize>(W) * H * bpp;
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
 r.imageExtent = {W, H, 1u};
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
 VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT, outTex) &&
 makeBuf(rbBytes, VK_BUFFER_USAGE_TRANSFER_DST_BIT,
 VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
 readback, readbackMem);
 if (sceneOk) {
 barrier(outTex.img, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_GENERAL,
 0, VK_ACCESS_SHADER_WRITE_BIT,
 VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
 sceneOk = (vkEndCommandBuffer(cmd) == VK_SUCCESS) && submitAndWait();
 }
 CHECK(sceneOk, "Created and uploaded GPU-resident Vulkan scene textures");
 uint64_t dummyHud = 1u, dummyDep = 2u, dummyOut = 3u, dummyUi = 4u, dummyMask = 5u;
 float idMat[16]{}, perspMat[16]{}, curMat[16]{};
 SetIdentity(idMat);
 MakePerspective(perspMat);
 SetIdentity(curMat);
 DemoParams params;
 params.setI32("WarpPulse.Output.Width", static_cast<int32_t>(W));
 params.setI32("WarpPulse.Output.Height", static_cast<int32_t>(H));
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
 void* handle = nullptr;
 CHECK(fnNgxCreate(15u, &params, &handle) == 1u && handle != nullptr, "CreateFeature(15) succeeded");
 CHECK(fnLwInit(reinterpret_cast<void*>(fnPredictShared),
 reinterpret_cast<void*>(&EvalCallbackTrampoline),
 handle) == 1u,
 "WarpPulse_Warp_InitContext succeeded");
 warppulse::wrapper::VulkanNativeResourceBindings nr{};
 nr.hudlessView = tex[0].view;
 nr.uiView = tex[1].view;
 nr.depthView = tex[2].view;
 nr.motionVecsView = tex[3].view;
 nr.noWarpMaskView = tex[4].view;
 nr.outputView = outTex.view;
 nr.scatterW = W;
 nr.scatterH = H;
 g_evalParams = &params;
 g_evalBindings = &nr;
 bool allFramesOk = true;
 for (int f = 0; f < numFrames; ++f) {
 const int mode = f % 3;
 if (mode == 0) {
 SetIdentity(curMat);
 params.setI32("WarpPulse.IsRenderedFrame", 1);
 } else if (mode == 1) {
 MakeYaw(0.01745329f, curMat);
 params.setI32("WarpPulse.IsRenderedFrame", 0);
 } else {
 MakeYaw(0.1745329f, curMat);
 params.setI32("WarpPulse.IsRenderedFrame", 0);
 }
 params.setPtr("WarpPulse.WorldToViewMatrix", curMat);
 float prevMat[16]{}; float predMat[16]{};
 const auto telemT0 = std::chrono::steady_clock::now();
 PredictConsumerCamera(fnPredictPredict, static_cast<uint32_t>(f + 1),
 curMat, perspMat, prevMat, predMat, params);
 ApplyConsumerResizeParams(params, f);
 if (vkResetCommandBuffer(cmd, 0) != VK_SUCCESS || vkBeginCommandBuffer(cmd, &bi) != VK_SUCCESS) {
 allFramesOk = false;
 break;
 }
 const int32_t evalRc = fnLwEval(cmd, static_cast<uint32_t>(f + 1));
 if (f == numFrames - 1) {
 barrier(outTex.img, VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
 VK_ACCESS_SHADER_WRITE_BIT, VK_ACCESS_TRANSFER_READ_BIT,
 VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);
 VkBufferImageCopy r{};
 r.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
 r.imageExtent = {W, H, 1u};
 vkCmdCopyImageToBuffer(cmd, outTex.img, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, readback, 1, &r);
 barrier(outTex.img, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_LAYOUT_GENERAL,
 VK_ACCESS_TRANSFER_READ_BIT, VK_ACCESS_SHADER_WRITE_BIT,
 VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
 }
 if (evalRc != 0 || vkEndCommandBuffer(cmd) != VK_SUCCESS || !submitAndWait()) {
 allFramesOk = false;
 break;
 }
 RecordConsumerTelemetry(f, "Vulkan", W, H, mode,
 std::chrono::duration<double, std::milli>(
 std::chrono::steady_clock::now() - telemT0).count());
 }
 CHECK(allFramesOk, "All frames executed cleanly on caller-owned Vulkan 1.3 queue");
 uint32_t nonZeroPixels = 0u;
 bool allFinite = true;
 void* pOut = nullptr;
 if (vkMapMemory(dev, readbackMem, 0, rbBytes, 0, &pOut) == VK_SUCCESS && pOut) {
 const auto* px = static_cast<const float*>(pOut);
 for (uint32_t i = 0; i < W * H; ++i) {
 const float r = px[i * 4 + 0];
 const float g = px[i * 4 + 1];
 const float b = px[i * 4 + 2];
 const float a = px[i * 4 + 3];
 if (!std::isfinite(r) || !std::isfinite(g) || !std::isfinite(b) || !std::isfinite(a)) {
 allFinite = false;
 }
 if (r > 0.0f || g > 0.0f || b > 0.0f) ++nonZeroPixels;
 }
 vkUnmapMemory(dev, readbackMem);
 }
 CHECK(allFinite && nonZeroPixels == W * H, "Vulkan readback output is finite and all non-zero pixels");
 StackStats stats{};
 fnLwStats(&stats.pclMarkers, &stats.fenceWaits, &stats.wpEvals, &stats.hasPredict);
 CHECK(stats.wpEvals == numFrames, "GetStats reported exact wpEvals count");
 CHECK(stats.hasPredict == 1u, "GetStats reported active Predict handshake");
 CHECK(fnNgxRelease(handle) == 1u, "ReleaseFeature succeeded");
 fnLwShut();
 fnPredictShut();
 fnWpShut();
 CHECK(vkQueueWaitIdle(queue) == VK_SUCCESS, "Caller-owned Vulkan queue idle after shutdown");
 auto destroyTex = [&](VkTex& o) {
 if (o.view) vkDestroyImageView(dev, o.view, nullptr);
 if (o.img) vkDestroyImage(dev, o.img, nullptr);
 if (o.mem) vkFreeMemory(dev, o.mem, nullptr);
 if (o.stg) vkDestroyBuffer(dev, o.stg, nullptr);
 if (o.stgMem) vkFreeMemory(dev, o.stgMem, nullptr);
 };
 if (readback) vkDestroyBuffer(dev, readback, nullptr);
 if (readbackMem) vkFreeMemory(dev, readbackMem, nullptr);
 destroyTex(outTex);
 for (int i = 0; i < 5; ++i) destroyTex(tex[i]);
 if (fence) vkDestroyFence(dev, fence, nullptr);
 if (pool) vkDestroyCommandPool(dev, pool, nullptr);
 vkDestroyDevice(dev, nullptr);
 vkDestroyInstance(instance, nullptr);
 CHECK(FreeLibrary(hWp) != 0, "FreeLibrary(warppulse.dll) succeeded");
 CHECK(FreeLibrary(hLw) != 0, "FreeLibrary(warppulse_warp_plugin.dll) succeeded");
 CHECK(FreeLibrary(hPredict) != 0, "FreeLibrary(warppulse_predict_plugin.dll) succeeded");
 return g_failures == 0 ? 0 : 1;
}
void PrintConsumerUsage(const char* prog) {
 std::printf("Usage: %s [options]\n", prog);
 std::printf(" --help, -h Show this help and exit (no GPU init)\n");
 std::printf(" --dist-dir <path> dist\\ bundle directory (default: build-time dist)\n");
 std::printf(" --frames N Number of frames (default 6; --resize-stress forces 18)\n");
 std::printf(" --vulkan Use Vulkan 1.3 backend\n");
 std::printf(" --d3d11 Use D3D11-on-12 integration backend\n");
 std::printf(" --stack Live Predict PushCameraAndPredict before each evaluate\n");
 std::printf(" --telemetry Emit deterministic per-frame CSV telemetry to stdout\n");
 std::printf(" --telemetry-file <p> Also write CSV telemetry to <p>\n");
 std::printf(" --resize-stress 18-frame param-level resize/aspect/subrect stress\n");
}
int main(int argc, char** argv) {
 fs::path distDir = WARPPULSE_DEFAULT_DIST_DIR;
 int numFrames = 6;
 bool useVulkan = false;
 bool useD3D11 = false;
 for (int i = 1; i < argc; ++i) {
 if (std::strcmp(argv[i], "--help") == 0 || std::strcmp(argv[i], "-h") == 0) {
 PrintConsumerUsage(argv[0]);
 return 0;
 } else if (std::strcmp(argv[i], "--dist-dir") == 0 || std::strcmp(argv[i], "--frames") == 0 ||
 std::strcmp(argv[i], "--telemetry-file") == 0) {
 if (i + 1 >= argc) {
 std::fprintf(stderr, "error: %s requires a value\n", argv[i]);
 PrintConsumerUsage(argv[0]);
 return 2;
 }
 if (std::strcmp(argv[i], "--dist-dir") == 0) distDir = argv[++i];
 else if (std::strcmp(argv[i], "--frames") == 0) numFrames = std::max(1, std::atoi(argv[++i]));
 else { g_telemetryFile = argv[++i]; g_telemetry = true; }
 } else if (std::strcmp(argv[i], "--vulkan") == 0) {
 useVulkan = true;
 } else if (std::strcmp(argv[i], "--d3d11") == 0) {
 useD3D11 = true;
 } else if (std::strcmp(argv[i], "--stack") == 0) {
 g_stackMode = true;
 } else if (std::strcmp(argv[i], "--telemetry") == 0) {
 g_telemetry = true;
 } else if (std::strcmp(argv[i], "--resize-stress") == 0) {
 g_resizeStress = true;
 } else {
 std::fprintf(stderr, "error: unknown argument '%s'\n", argv[i]);
 PrintConsumerUsage(argv[0]);
 return 2;
 }
 }
 if (g_resizeStress) numFrames = 18;
 for (const char* d : {"warppulse.dll", "warppulse_warp_plugin.dll", "warppulse_predict_plugin.dll"}) {
 if (!fs::is_regular_file(distDir / d)) {
 std::fprintf(stderr, "error: required DLL '%s' not found in dist dir '%s'\n", d, distDir.string().c_str());
 return 1;
 }
 }
 if (!g_telemetryFile.empty()) {
 g_telemetryOut.open(g_telemetryFile, std::ios::out | std::ios::trunc);
 if (!g_telemetryOut.is_open()) {
 std::fprintf(stderr, "error: cannot open telemetry file '%s'\n", g_telemetryFile.c_str());
 return 1;
 }
 }
 std::printf("================================================================\n");
 std::printf("dist_consumer — Standalone out-of-tree dist\\ consumer sample\n");
 std::printf("backend: %s | dist_dir: %s | frames: %d\n",
 useVulkan ? "Vulkan 1.3" : (useD3D11 ? "D3D11-on-12" : "D3D12"),
 distDir.string().c_str(), numFrames);
 std::printf("================================================================\n");
 const int rc = useVulkan ? RunVulkanConsumer(distDir, numFrames)
 : (useD3D11 ? RunD3D11Consumer(distDir, numFrames)
 : RunD3D12Consumer(distDir, numFrames));
 if (g_telemetryOut.is_open()) {
 g_telemetryOut.flush();
 g_telemetryOut.close();
 }
 std::printf("\n================================================================\n");
 std::printf("%d checks, %d failures\n", g_checks, g_failures);
 if (g_failures == 0) std::printf("ALL TESTS PASSED\n");
 else std::printf("FAILURES PRESENT\n");
 std::printf("================================================================\n");
 return rc;
}
