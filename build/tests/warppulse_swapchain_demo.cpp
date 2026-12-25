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
#include <fstream>
#include <string>
#include <vector>
#include "warppulse_backend_d3d11.h"
#include "warppulse_backend_d3d12.h"
#include "warppulse_backend_vulkan.h"
#include "warppulse_interfaces.h"
#include "warppulse_params.h"
using Microsoft::WRL::ComPtr;
namespace {
constexpr float kPi       = 3.14159265358979323846f;
constexpr float kDegToRad = kPi / 180.0f;
constexpr float kRadToDeg = 180.0f / kPi;
int g_checks   = 0;
int g_failures = 0;
#define CHECK(cond, msg)                                                        \
    do {                                                                        \
        ++g_checks;                                                             \
        if (!(cond)) {                                                          \
            ++g_failures;                                                       \
            std::printf("  FAIL %s:%d: %s\n", __FILE__, __LINE__, (msg));       \
        }                                                                       \
    } while (0)
using FnInitExtD3D12    = uint32_t (*)(void*, void*, const char*);
using FnInitExtD3D11    = uint32_t (*)(void*, void*, void*, void*, const char*);
using FnInitExtVulkan   = uint32_t (*)(void*, void*, void*, uint32_t, const char*);
using FnCreateFeature   = uint32_t (*)(uint32_t, void*, void**);
using FnEvaluateNative  = uint32_t (*)(void*, const void*, void*, const void*);
using FnReleaseFeature  = uint32_t (*)(const void*);
using FnWaitForGpu      = uint32_t (*)(void*);
using FnShutdown        = void (*)(void);
using FnPredictInit      = uint32_t (*)(void);
using FnPredictGetShared = int32_t (*)(void*);
using FnPredictPredict   = int32_t (*)(uint32_t, const float*, const float*, const float*, float*);
using FnPredictShutdown  = void (*)(void);
using FnLwInit          = uint32_t (*)(void*, void*, void*);
using FnLwEvaluate      = int32_t (*)(void*, uint32_t);
using FnLwGetStats      = void (*)(int32_t*, int32_t*, int32_t*, uint32_t*);
using FnLwShutdown      = void (*)(void);
struct DemoOptions {
    int         headlessFrames = 0;
    bool        useVulkan      = false;
    bool        useD3D11       = false;
    bool        useStack       = false;
    bool        resizeStress   = false;
    bool        useSubrect     = false;
    bool        telemetry      = false;
    std::string telemetryFile;
    std::string distDir        = WARPPULSE_DIST_DIR;
    uint32_t    initW          = 0u;
    uint32_t    initH          = 0u;
};
struct SubrectSpec {
    uint32_t x = 0u;
    uint32_t y = 0u;
    uint32_t w = 0u;
    uint32_t h = 0u;
};
struct ResizeStep {
    uint32_t w          = 640u;
    uint32_t h          = 360u;
    bool     useSubrect = false;
    const char* label   = "";
};
constexpr ResizeStep kResizeStressSteps[] = {
    {640u, 360u, false, "16:9 640x360"},
    {600u, 450u, false, "4:3 600x450"},
    {840u, 360u, false, "21:9 840x360"},
    {360u, 640u, false, "9:16 360x640"},
    {511u, 289u, false, "odd 511x289"},
    {800u, 450u, true,  "16:9 800x450 subrect"},
};
constexpr uint32_t kStressFramesPerStep = 3u;
constexpr uint32_t kTotalStressFrames   =
    static_cast<uint32_t>(sizeof(kResizeStressSteps) / sizeof(kResizeStressSteps[0])) * kStressFramesPerStep;
SubrectSpec ComputeSubrect(uint32_t fullW, uint32_t fullH, bool nonZero) {
    if (!nonZero || fullW < 96u || fullH < 96u) {
        return SubrectSpec{0u, 0u, fullW, fullH};
    }
    const uint32_t ox = std::min(32u, fullW / 12u);
    const uint32_t oy = std::min(18u, fullH / 12u);
    return SubrectSpec{ox, oy, fullW - 2u * ox, fullH - 2u * oy};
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
    const float safeAspect = std::clamp(aspect, 0.25f, 4.0f);
    m[0]  = 1.0f / safeAspect;
    m[5]  = 1.0f;
    m[10] = 100.0f / 99.9f;
    m[11] = 1.0f;
    m[14] = -10.0f / 99.9f;
}
float ComputeRotationDeltaDeg(const float a[16], const float b[16]) {
    float sim = 0.0f;
    for (int r = 0; r < 3; ++r) {
        for (int c = 0; c < 3; ++c) {
            sim += a[r * 4 + c] * b[r * 4 + c];
        }
    }
    const float cosTheta = std::clamp((sim - 1.0f) * 0.5f, -1.0f, 1.0f);
    return std::acos(cosTheta) * kRadToDeg;
}
float ExtractYawDeg(const float m[16]) {
    return std::atan2(m[2], m[0]) * kRadToDeg;
}
const char* ClassifyWarpPass(int32_t isRenderedFrame, float yawDeltaDeg) {
    if (isRenderedFrame != 0 || yawDeltaDeg < 1e-4f) {
        return "Pass 2";
    }
    if (yawDeltaDeg < 2.0f) {
        return "Pass 3";
    }
    return "Pass 0+1";
}
struct DemoParamEntry {
    std::string key;
    int32_t     i32  = 0;
    void*       ptr  = nullptr;
    int         kind = 0;
};
struct DemoParams final : warppulse::wp::WPParameter {
    std::vector<DemoParamEntry> entries;
    DemoParamEntry* find(const char* name) {
        for (auto& e : entries) if (e.key == name) return &e;
        return nullptr;
    }
    void setI32(const char* name, int32_t v) {
        if (auto* e = find(name)) { e->i32 = v; e->kind = 1; return; }
        entries.push_back(DemoParamEntry{name, v, nullptr, 1});
    }
    void setPtr(const char* name, void* v) {
        if (auto* e = find(name)) { e->ptr = v; e->kind = 4; return; }
        entries.push_back(DemoParamEntry{name, 0, v, 4});
    }
    int GetByName(const char* name, void* out) override {
        auto* e = find(name);
        if (!e) return 0;
        if (e->kind == 1) { *static_cast<int32_t*>(out) = e->i32; return 1; }
        if (e->kind == 4) { *static_cast<void**>(out) = e->ptr; return 1; }
        return 0;
    }
};
void ApplySubrectParams(DemoParams& params, const SubrectSpec& sr, bool explicitSubrect) {
    params.setI32("WarpPulse.Output.Width",  static_cast<int32_t>(sr.w));
    params.setI32("WarpPulse.Output.Height", static_cast<int32_t>(sr.h));
    const int32_t bx = explicitSubrect ? static_cast<int32_t>(sr.x) : 0;
    const int32_t by = explicitSubrect ? static_cast<int32_t>(sr.y) : 0;
    const int32_t sw = explicitSubrect ? static_cast<int32_t>(sr.w) : 0;
    const int32_t sh = explicitSubrect ? static_cast<int32_t>(sr.h) : 0;
    static const char* kPrefixes[6] = {
        "WarpPulse.Output",
        "WarpPulse.HudlessColor",
        "WarpPulse.Depth",
        "WarpPulse.UIColorAlpha",
        "WarpPulse.MV",
        "WarpPulse.NoWarpMask",
    };
    for (const char* p : kPrefixes) {
        const std::string base(p);
        params.setI32((base + ".Subrect.Base.X").c_str(), bx);
        params.setI32((base + ".Subrect.Base.Y").c_str(), by);
        params.setI32((base + ".Subrect.Width").c_str(),  sw);
        params.setI32((base + ".Subrect.Height").c_str(), sh);
    }
}
FnEvaluateNative g_stackEvalNative   = nullptr;
DemoParams*      g_stackEvalParams   = nullptr;
const void*      g_stackEvalBindings = nullptr;
int32_t StackEvalTrampoline(void* cmdList, const void* handle, uint32_t ) {
    if (!g_stackEvalNative || !g_stackEvalParams || !g_stackEvalBindings) return -1;
    return (g_stackEvalNative(cmdList, handle, g_stackEvalParams, g_stackEvalBindings) == 1u) ? 0 : -1;
}
struct CleanRoomStackLoader {
    HMODULE           hNgx            = nullptr;
    HMODULE           hPredict         = nullptr;
    HMODULE           hLw             = nullptr;
    FnInitExtD3D12    fnInitExtD3D12  = nullptr;
    FnInitExtD3D11    fnInitExtD3D11  = nullptr;
    FnInitExtVulkan   fnInitExtVk     = nullptr;
    FnCreateFeature   fnCreate        = nullptr;
    FnEvaluateNative  fnEvalNat       = nullptr;
    FnReleaseFeature  fnRelease       = nullptr;
    FnWaitForGpu      fnWaitGpu       = nullptr;
    FnShutdown        fnShut          = nullptr;
    FnPredictInit      fnPredictInit    = nullptr;
    FnPredictGetShared fnPredictShared  = nullptr;
    FnPredictPredict   fnPredictPredict = nullptr;
    FnPredictShutdown  fnPredictShut    = nullptr;
    FnLwInit          fnLwInit        = nullptr;
    FnLwEvaluate      fnLwEval        = nullptr;
    FnLwGetStats      fnLwStats       = nullptr;
    FnLwShutdown      fnLwShut        = nullptr;
    bool Load(const DemoOptions& opts) {
        const DWORD dllFlags = LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32;
        auto loadOne = [&](const char* name, const char* fallbackPath) -> HMODULE {
            if (opts.useStack) {
                const std::string p = opts.distDir + "\\" + name;
                HMODULE h = LoadLibraryExA(p.c_str(), nullptr, dllFlags);
                if (h) return h;
            }
            return LoadLibraryA(fallbackPath);
        };
        hNgx = loadOne("warppulse.dll", WARPPULSE_CLEANROOM_DLL_PATH);
        CHECK(hNgx != nullptr, "LoadLibraryA(warppulse.dll) succeeded");
        if (!hNgx) return false;
        fnInitExtD3D12 = reinterpret_cast<FnInitExtD3D12>(GetProcAddress(hNgx, "WarpPulse_InitExternalD3D12"));
        fnInitExtD3D11 = reinterpret_cast<FnInitExtD3D11>(GetProcAddress(hNgx, "WarpPulse_InitExternalD3D11"));
        fnInitExtVk    = reinterpret_cast<FnInitExtVulkan>(GetProcAddress(hNgx, "WarpPulse_InitExternalVulkan"));
        fnCreate       = reinterpret_cast<FnCreateFeature>(GetProcAddress(hNgx, "WarpPulse_CreateFeature"));
        fnEvalNat      = reinterpret_cast<FnEvaluateNative>(GetProcAddress(hNgx, "WarpPulse_EvaluateFeatureNative"));
        fnRelease      = reinterpret_cast<FnReleaseFeature>(GetProcAddress(hNgx, "WarpPulse_ReleaseFeature"));
        fnWaitGpu      = reinterpret_cast<FnWaitForGpu>(GetProcAddress(hNgx, "WarpPulse_WaitForGpu"));
        fnShut         = reinterpret_cast<FnShutdown>(GetProcAddress(hNgx, "WarpPulse_Shutdown"));
        bool apiOk = (fnCreate && fnEvalNat && fnRelease && fnWaitGpu && fnShut);
        if (opts.useVulkan) apiOk = apiOk && (fnInitExtVk != nullptr);
        else if (opts.useD3D11) apiOk = apiOk && (fnInitExtD3D11 != nullptr);
        else apiOk = apiOk && (fnInitExtD3D12 != nullptr);
        CHECK(apiOk, "Resolved all required WP  C-ABI exports");
        if (!apiOk) {
            Unload();
            return false;
        }
        if (opts.useStack) {
            hPredict = loadOne("warppulse_predict_plugin.dll", SL_PREDICT_CLEANROOM_DLL_PATH);
            hLw     = loadOne("warppulse_warp_plugin.dll", SL_WARPPULSE_CLEANROOM_DLL_PATH);
            CHECK(hPredict != nullptr && hLw != nullptr,
                  "Loaded warppulse_predict_plugin.dll and warppulse_warp_plugin.dll");
            if (!hPredict || !hLw) {
                Unload();
                return false;
            }
            fnPredictInit    = reinterpret_cast<FnPredictInit>(GetProcAddress(hPredict, "WarpPulse_Predict_InitContext"));
            fnPredictShared  = reinterpret_cast<FnPredictGetShared>(GetProcAddress(hPredict, "WarpPulse_Predict_GetInternalSharedData"));
            fnPredictPredict = reinterpret_cast<FnPredictPredict>(GetProcAddress(hPredict, "WarpPulse_Predict_PushCameraAndPredict"));
            fnPredictShut    = reinterpret_cast<FnPredictShutdown>(GetProcAddress(hPredict, "WarpPulse_Predict_ShutdownContext"));
            fnLwInit        = reinterpret_cast<FnLwInit>(GetProcAddress(hLw, "WarpPulse_Warp_InitContext"));
            fnLwEval        = reinterpret_cast<FnLwEvaluate>(GetProcAddress(hLw, "WarpPulse_Warp_Evaluate"));
            fnLwStats       = reinterpret_cast<FnLwGetStats>(GetProcAddress(hLw, "WarpPulse_Warp_GetStats"));
            fnLwShut        = reinterpret_cast<FnLwShutdown>(GetProcAddress(hLw, "WarpPulse_Warp_ShutdownContext"));
            const bool stackOk = (fnPredictInit && fnPredictShared && fnPredictPredict && fnPredictShut &&
                                  fnLwInit && fnLwEval && fnLwStats && fnLwShut);
            CHECK(stackOk, "Resolved all 3-DLL WarpLink stack C-ABI exports");
            if (!stackOk) {
                Unload();
                return false;
            }
        }
        return true;
    }
    void AccumulateStats(int32_t& totalEvals, uint32_t& sawPredict) const {
        if (!fnLwStats) return;
        struct LocalStackStats {
            int32_t  pclMarkers = 0;
            int32_t  fenceWaits = 0;
            int32_t  wpEvals   = 0;
            uint32_t hasPredict  = 0u;
        } st{};
        fnLwStats(&st.pclMarkers, &st.fenceWaits, &st.wpEvals, &st.hasPredict);
        totalEvals += st.wpEvals;
        if (st.hasPredict == 1u) sawPredict = 1u;
    }
    void Unload() {
        if (hNgx)    { CHECK(FreeLibrary(hNgx) != 0,    "FreeLibrary(warppulse.dll) succeeded"); hNgx = nullptr; }
        if (hLw)     { CHECK(FreeLibrary(hLw) != 0,     "FreeLibrary(warppulse_warp_plugin.dll) succeeded");  hLw = nullptr; }
        if (hPredict) { CHECK(FreeLibrary(hPredict) != 0, "FreeLibrary(warppulse_predict_plugin.dll) succeeded");    hPredict = nullptr; }
    }
};
struct TelemetryTracker {
    bool          enabled      = false;
    std::string   filePath;
    std::ofstream file;
    bool          headerPrinted = false;
    bool          sawPass2     = false;
    bool          sawPass3     = false;
    bool          sawPass01    = false;
    bool          allFinite    = true;
    uint32_t      rowsWritten  = 0u;
    bool Open(const DemoOptions& opts) {
        enabled = opts.telemetry || !opts.telemetryFile.empty();
        filePath = opts.telemetryFile;
        if (!filePath.empty()) {
            file.open(filePath, std::ios::out | std::ios::trunc);
            if (!file.is_open()) return false;
        }
        return true;
    }
    void Record(uint32_t frameIdx, const char* backend, bool stackMode,
                uint32_t w, uint32_t h, const SubrectSpec& sr,
                int32_t isRendered, float inputYawDeg, float predYawDeg,
                float yawDeltaDeg, const char* warpPass, double frameMs) {
        if (!std::isfinite(inputYawDeg) || !std::isfinite(predYawDeg) ||
            !std::isfinite(yawDeltaDeg) || !std::isfinite(frameMs) || frameMs < 0.0) {
            allFinite = false;
        }
        if (std::strcmp(warpPass, "Pass 2") == 0) sawPass2 = true;
        else if (std::strcmp(warpPass, "Pass 3") == 0) sawPass3 = true;
        else sawPass01 = true;
        if (!enabled) return;
        static const char* kHeader =
            "frame,backend,stack,width,height,subrect_x,subrect_y,subrect_w,subrect_h,"
            "is_rendered,input_yaw_deg,pred_yaw_deg,yaw_delta_deg,warp_pass,frame_ms";
        if (!headerPrinted) {
            std::printf("TELEMETRY_CSV: %s\n", kHeader);
            if (file.is_open()) file << kHeader << "\n";
            headerPrinted = true;
        }
        char line[320]{};
        std::snprintf(line, sizeof(line),
                      "%u,%s,%d,%u,%u,%u,%u,%u,%u,%d,%.3f,%.3f,%.3f,%s,%.3f",
                      frameIdx, backend, stackMode ? 1 : 0,
                      w, h, sr.x, sr.y, sr.w, sr.h,
                      isRendered, inputYawDeg, predYawDeg, yawDeltaDeg,
                      warpPass, frameMs);
        std::printf("TELEMETRY_CSV: %s\n", line);
        if (file.is_open()) file << line << "\n";
        ++rowsWritten;
    }
    void CloseAndCheck(uint32_t expectedFrames) {
        if (file.is_open()) {
            file.flush();
            const bool fOk = file.good();
            file.close();
            CHECK(fOk, "Telemetry CSV file flushed and closed cleanly");
        }
        if (enabled) {
            CHECK(rowsWritten == expectedFrames && allFinite,
                  "Telemetry emitted finite CSV rows for every frame");
            if (expectedFrames >= 3u) {
                CHECK(sawPass2 && sawPass3 && sawPass01,
                      "Telemetry observed all 3 WarpPass paths (Pass 2, Pass 3, Pass 0+1)");
            }
        }
    }
};
struct WindowState {
    bool     quit            = false;
    bool     resizePending   = false;
    uint32_t newW            = 0;
    uint32_t newH            = 0;
    bool     warppulseEnabled = true;
    bool     manualYawMode   = false;
    float    manualYawDeg    = 10.0f;
    bool     dragging        = false;
    int      lastMouseX      = 0;
    bool     titleDirty      = true;
};
struct HudSnapshot {
    double      frameMs     = 0.0;
    float       yawDeltaDeg = 0.0f;
    const char* warpPass    = "Pass 2";
    uint32_t    width       = 0u;
    uint32_t    height      = 0u;
};
static void UpdateInteractiveTitle(HWND hwnd, const char* backend,
                                   const WindowState& st, const HudSnapshot& hud) {
    if (!hwnd) return;
    wchar_t buf[320]{};
    swprintf_s(buf,
               L"WarpPulse Demo [%S] | %.2f ms | %S | dYaw: %.2f deg | %ux%u | Warp: %s | Mode: %s | [Space/L] Toggle [A/D/Drag] Yaw [M] Mode [R] Reset",
               backend,
               hud.frameMs,
               hud.warpPass,
               hud.yawDeltaDeg,
               hud.width,
               hud.height,
               st.warppulseEnabled ? L"ON" : L"OFF",
               st.manualYawMode ? L"Manual" : L"Auto");
    SetWindowTextW(hwnd, buf);
}
void ResizeWindowClient(HWND hwnd, uint32_t clientW, uint32_t clientH) {
    if (!hwnd) return;
    RECT rc{0, 0, static_cast<LONG>(clientW), static_cast<LONG>(clientH)};
    AdjustWindowRectEx(&rc, WS_OVERLAPPEDWINDOW, FALSE, 0);
    SetWindowPos(hwnd, nullptr, 0, 0, rc.right - rc.left, rc.bottom - rc.top,
                 SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
}
LRESULT CALLBACK DemoWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    auto* st = reinterpret_cast<WindowState*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (msg == WM_NCCREATE) {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(cs->lpCreateParams));
        return TRUE;
    }
    if (st != nullptr) {
        if (msg == WM_CLOSE || msg == WM_DESTROY) {
            st->quit = true;
            return 0;
        }
        if (msg == WM_KEYDOWN) {
            if (wParam == VK_ESCAPE) { st->quit = true; return 0; }
            if (wParam == VK_SPACE || wParam == 'L') {
                st->warppulseEnabled = !st->warppulseEnabled;
                st->titleDirty = true;
                return 0;
            }
            if (wParam == 'M') {
                st->manualYawMode = !st->manualYawMode;
                st->titleDirty = true;
                return 0;
            }
            if (wParam == 'R') {
                st->warppulseEnabled = true;
                st->manualYawMode = false;
                st->manualYawDeg = 10.0f;
                st->titleDirty = true;
                return 0;
            }
            if (wParam == VK_LEFT || wParam == 'A') {
                st->manualYawMode = true;
                st->manualYawDeg -= 1.5f;
                st->titleDirty = true;
                return 0;
            }
            if (wParam == VK_RIGHT || wParam == 'D') {
                st->manualYawMode = true;
                st->manualYawDeg += 1.5f;
                st->titleDirty = true;
                return 0;
            }
        }
        if (msg == WM_LBUTTONDOWN) {
            st->dragging = true;
            st->lastMouseX = static_cast<short>(LOWORD(lParam));
            SetCapture(hwnd);
            return 0;
        }
        if (msg == WM_LBUTTONUP) {
            st->dragging = false;
            ReleaseCapture();
            return 0;
        }
        if (msg == WM_MOUSEMOVE && st->dragging) {
            const int curX = static_cast<short>(LOWORD(lParam));
            const int dx = curX - st->lastMouseX;
            st->lastMouseX = curX;
            st->manualYawMode = true;
            st->manualYawDeg += static_cast<float>(dx) * 0.15f;
            st->titleDirty = true;
            return 0;
        }
        if (msg == WM_SIZE && wParam != SIZE_MINIMIZED) {
            const uint32_t w = LOWORD(lParam);
            const uint32_t h = HIWORD(lParam);
            if (w >= 64u && h >= 64u) {
                st->resizePending = true;
                st->newW = w;
                st->newH = h;
            }
            return 0;
        }
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}
uint32_t AlignUp(uint32_t v, uint32_t a) {
    return (v + a - 1u) & ~(a - 1u);
}
struct FrameCameraChoice {
    int32_t isRenderedFrame = 0;
    float   inputYawDeg     = 0.0f;
    float   predYawDeg      = 0.0f;
    float   yawDeltaDeg     = 0.0f;
    const char* warpPass    = "Pass 2";
};
FrameCameraChoice PrepareFrameCamera(const DemoOptions& opts,
                                     const WindowState& wState,
                                     uint32_t framesRendered,
                                     FnPredictPredict fnPredictPredict,
                                     const float idMat[16],
                                     const float perspMat[16],
                                     float curMat[16],
                                     float prevMat[16],
                                     float predMat[16],
                                     DemoParams& params) {
    FrameCameraChoice out{};
    const bool isInteractive = (opts.headlessFrames == 0 && !opts.resizeStress);
    if (isInteractive && !wState.warppulseEnabled) {
        SetIdentity(curMat);
        out.isRenderedFrame = 1;
        out.inputYawDeg = 0.0f;
    } else if (isInteractive && wState.manualYawMode) {
        MakeYaw(wState.manualYawDeg * kDegToRad, curMat);
        out.isRenderedFrame = 0;
        out.inputYawDeg = wState.manualYawDeg;
    } else {
        const uint32_t mode = framesRendered % 3u;
        if (mode == 0u) {
            SetIdentity(curMat);
            SetIdentity(prevMat);
            out.isRenderedFrame = 1;
            out.inputYawDeg = 0.0f;
        } else if (mode == 1u) {
            out.inputYawDeg = 0.75f;
            MakeYaw(out.inputYawDeg * kDegToRad, curMat);
            out.isRenderedFrame = 0;
        } else {
            out.inputYawDeg = 10.0f;
            MakeYaw(out.inputYawDeg * kDegToRad, curMat);
            out.isRenderedFrame = 0;
        }
    }
    params.setI32("WarpPulse.IsRenderedFrame", out.isRenderedFrame);
    const float* activeMat = curMat;
    if (opts.useStack && fnPredictPredict != nullptr) {
        fnPredictPredict(framesRendered + 1u, curMat, perspMat, prevMat, predMat);
        std::memcpy(prevMat, curMat, sizeof(float) * 16);
        activeMat = predMat;
    }
    params.setPtr("WarpPulse.WorldToViewMatrix", const_cast<float*>(activeMat));
    out.predYawDeg  = ExtractYawDeg(activeMat);
    out.yawDeltaDeg = ComputeRotationDeltaDeg(activeMat, idMat);
    out.warpPass    = ClassifyWarpPass(out.isRenderedFrame, out.yawDeltaDeg);
    return out;
}
void FillSceneBuffers(uint32_t w, uint32_t h, uint32_t frameIdx,
                      float* pHud, uint32_t strideHudFloats,
                      float* pUi,  uint32_t strideUiFloats,
                      float* pDep, uint32_t strideDepFloats,
                      float* pMv,  uint32_t strideMvFloats,
                      uint8_t* pMask, uint32_t strideMaskBytes) {
    const uint32_t boxW = std::max(16u, w / 5u);
    const uint32_t boxH = std::max(16u, h / 4u);
    const int32_t boxX  = static_cast<int32_t>((frameIdx * 12u) % std::max(1u, w - boxW));
    const int32_t boxY  = static_cast<int32_t>((h - boxH) / 2u);
    const int32_t hudH  = static_cast<int32_t>(std::max(12u, h / 8u));
    for (uint32_t y = 0; y < h; ++y) {
        float*   rHud  = pHud  + static_cast<size_t>(y) * strideHudFloats;
        float*   rUi   = pUi   + static_cast<size_t>(y) * strideUiFloats;
        float*   rDep  = pDep  + static_cast<size_t>(y) * strideDepFloats;
        float*   rMv   = pMv   + static_cast<size_t>(y) * strideMvFloats;
        uint8_t* rMask = pMask + static_cast<size_t>(y) * strideMaskBytes;
        const bool inHud = (static_cast<int32_t>(y) < hudH);
        for (uint32_t x = 0; x < w; ++x) {
            const bool chk = (((x >> 4) + (y >> 4)) & 1u) != 0u;
            const bool inBox =
                (static_cast<int32_t>(x) >= boxX && static_cast<int32_t>(x) < boxX + static_cast<int32_t>(boxW) &&
                 static_cast<int32_t>(y) >= boxY && static_cast<int32_t>(y) < boxY + static_cast<int32_t>(boxH));
            if (inBox) {
                rHud[x * 4 + 0] = 0.95f;
                rHud[x * 4 + 1] = 0.45f;
                rHud[x * 4 + 2] = 0.10f;
                rHud[x * 4 + 3] = 1.0f;
                rDep[x] = 0.85f;
                rMv[x * 2 + 0] = 12.0f;
                rMv[x * 2 + 1] = 0.0f;
            } else {
                rHud[x * 4 + 0] = chk ? 0.18f : 0.08f;
                rHud[x * 4 + 1] = chk ? 0.28f : 0.12f;
                rHud[x * 4 + 2] = chk ? 0.42f : 0.18f;
                rHud[x * 4 + 3] = 1.0f;
                rDep[x] = 0.25f;
                rMv[x * 2 + 0] = 0.0f;
                rMv[x * 2 + 1] = 0.0f;
            }
            if (inHud && x < w / 3u) {
                rUi[x * 4 + 0] = 0.10f;
                rUi[x * 4 + 1] = 0.90f;
                rUi[x * 4 + 2] = 0.40f;
                rUi[x * 4 + 3] = 0.50f;
                rMask[x] = 1u;
            } else {
                rUi[x * 4 + 0] = 0.0f;
                rUi[x * 4 + 1] = 0.0f;
                rUi[x * 4 + 2] = 0.0f;
                rUi[x * 4 + 3] = 0.0f;
                rMask[x] = 0u;
            }
        }
    }
}
struct SceneGpuResources {
    uint32_t w = 0, h = 0;
    ComPtr<ID3D12Resource> hudless, ui, depth, mv, mask, uavOut;
    ComPtr<ID3D12Resource> stgHud, stgUi, stgDep, stgMv, stgMask;
    uint32_t pitchHud = 0, pitchUi = 0, pitchDep = 0, pitchMv = 0, pitchMask = 0;
    void Reset() {
        stgMask.Reset(); stgMv.Reset(); stgDep.Reset(); stgUi.Reset(); stgHud.Reset();
        uavOut.Reset(); mask.Reset(); mv.Reset(); depth.Reset(); ui.Reset(); hudless.Reset();
        w = 0; h = 0;
    }
    bool Create(ID3D12Device* dev, uint32_t width, uint32_t height) {
        w = width; h = height;
        auto makeTex = [&](DXGI_FORMAT fmt, D3D12_RESOURCE_FLAGS flags, D3D12_RESOURCE_STATES state,
                           ComPtr<ID3D12Resource>& out) {
            D3D12_HEAP_PROPERTIES hp{}; hp.Type = D3D12_HEAP_TYPE_DEFAULT;
            D3D12_RESOURCE_DESC rd{}; rd.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
            rd.Width = w; rd.Height = h; rd.DepthOrArraySize = 1; rd.MipLevels = 1;
            rd.Format = fmt; rd.SampleDesc.Count = 1; rd.Flags = flags;
            return SUCCEEDED(dev->CreateCommittedResource(
                &hp, D3D12_HEAP_FLAG_NONE, &rd, state, nullptr, IID_PPV_ARGS(&out)));
        };
        auto makeStg = [&](uint32_t bpp, uint32_t& pitch, ComPtr<ID3D12Resource>& out) {
            pitch = AlignUp(w * bpp, D3D12_TEXTURE_DATA_PITCH_ALIGNMENT);
            D3D12_HEAP_PROPERTIES hp{}; hp.Type = D3D12_HEAP_TYPE_UPLOAD;
            D3D12_RESOURCE_DESC rd{}; rd.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
            rd.Width = static_cast<UINT64>(pitch) * h; rd.Height = 1;
            rd.DepthOrArraySize = 1; rd.MipLevels = 1;
            rd.SampleDesc.Count = 1; rd.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
            return SUCCEEDED(dev->CreateCommittedResource(
                &hp, D3D12_HEAP_FLAG_NONE, &rd,
                D3D12_RESOURCE_STATE_GENERIC_READ, nullptr, IID_PPV_ARGS(&out)));
        };
        return makeTex(DXGI_FORMAT_R32G32B32A32_FLOAT, D3D12_RESOURCE_FLAG_NONE, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE, hudless) &&
               makeTex(DXGI_FORMAT_R32G32B32A32_FLOAT, D3D12_RESOURCE_FLAG_NONE, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE, ui) &&
               makeTex(DXGI_FORMAT_R32_FLOAT, D3D12_RESOURCE_FLAG_NONE, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE, depth) &&
               makeTex(DXGI_FORMAT_R32G32_FLOAT, D3D12_RESOURCE_FLAG_NONE, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE, mv) &&
               makeTex(DXGI_FORMAT_R8_UINT, D3D12_RESOURCE_FLAG_NONE, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE, mask) &&
               makeTex(DXGI_FORMAT_R8G8B8A8_UNORM, D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS, D3D12_RESOURCE_STATE_UNORDERED_ACCESS, uavOut) &&
               makeStg(16u, pitchHud, stgHud) &&
               makeStg(16u, pitchUi, stgUi) &&
               makeStg(4u, pitchDep, stgDep) &&
               makeStg(8u, pitchMv, stgMv) &&
               makeStg(1u, pitchMask, stgMask);
    }
    void FillAndRecordUpload(ID3D12GraphicsCommandList* cmd, uint32_t frameIdx) {
        uint8_t *pHud = nullptr, *pUi = nullptr, *pDep = nullptr, *pMv = nullptr, *pMask = nullptr;
        stgHud->Map(0, nullptr, reinterpret_cast<void**>(&pHud));
        stgUi->Map(0, nullptr, reinterpret_cast<void**>(&pUi));
        stgDep->Map(0, nullptr, reinterpret_cast<void**>(&pDep));
        stgMv->Map(0, nullptr, reinterpret_cast<void**>(&pMv));
        stgMask->Map(0, nullptr, reinterpret_cast<void**>(&pMask));
        FillSceneBuffers(w, h, frameIdx,
                         reinterpret_cast<float*>(pHud), pitchHud / 4u,
                         reinterpret_cast<float*>(pUi),  pitchUi / 4u,
                         reinterpret_cast<float*>(pDep), pitchDep / 4u,
                         reinterpret_cast<float*>(pMv),  pitchMv / 4u,
                         pMask, pitchMask);
        stgHud->Unmap(0, nullptr);
        stgUi->Unmap(0, nullptr);
        stgDep->Unmap(0, nullptr);
        stgMv->Unmap(0, nullptr);
        stgMask->Unmap(0, nullptr);
        D3D12_RESOURCE_BARRIER toCopy[5]{};
        ID3D12Resource* texs[5] = {hudless.Get(), ui.Get(), depth.Get(), mv.Get(), mask.Get()};
        for (int i = 0; i < 5; ++i) {
            toCopy[i].Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
            toCopy[i].Transition = {texs[i], D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES,
                                    D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE,
                                    D3D12_RESOURCE_STATE_COPY_DEST};
        }
        cmd->ResourceBarrier(5, toCopy);
        auto copyOne = [&](ID3D12Resource* dst, ID3D12Resource* src, DXGI_FORMAT fmt, uint32_t pitch) {
            D3D12_TEXTURE_COPY_LOCATION dLoc{}; dLoc.pResource = dst; dLoc.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
            D3D12_TEXTURE_COPY_LOCATION sLoc{}; sLoc.pResource = src; sLoc.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
            sLoc.PlacedFootprint.Footprint = {fmt, w, h, 1, pitch};
            cmd->CopyTextureRegion(&dLoc, 0, 0, 0, &sLoc, nullptr);
        };
        copyOne(hudless.Get(), stgHud.Get(), DXGI_FORMAT_R32G32B32A32_FLOAT, pitchHud);
        copyOne(ui.Get(), stgUi.Get(), DXGI_FORMAT_R32G32B32A32_FLOAT, pitchUi);
        copyOne(depth.Get(), stgDep.Get(), DXGI_FORMAT_R32_FLOAT, pitchDep);
        copyOne(mv.Get(), stgMv.Get(), DXGI_FORMAT_R32G32_FLOAT, pitchMv);
        copyOne(mask.Get(), stgMask.Get(), DXGI_FORMAT_R8_UINT, pitchMask);
        D3D12_RESOURCE_BARRIER toSrv[5]{};
        for (int i = 0; i < 5; ++i) {
            toSrv[i].Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
            toSrv[i].Transition = {texs[i], D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES,
                                   D3D12_RESOURCE_STATE_COPY_DEST,
                                   D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE};
        }
        cmd->ResourceBarrier(5, toSrv);
    }
};
struct D3D11SceneResources {
    uint32_t w = 0, h = 0;
    bool     wrappedAcquired = false;
    ComPtr<ID3D12Resource> d12Hud, d12Ui, d12Dep, d12Mv, d12Mask, d12Out;
    ComPtr<ID3D11Resource> wHud, wUi, wDep, wMv, wMask, wOut;
    std::vector<float>     cpuHud, cpuUi, cpuDep, cpuMv;
    std::vector<uint8_t>   cpuMask;
    void Reset(ID3D11On12Device* d3d11On12, ID3D11DeviceContext* d3d11Ctx) {
        if (wrappedAcquired && d3d11On12 && d3d11Ctx && wHud) {
            ID3D11Resource* arr[6] = {wHud.Get(), wUi.Get(), wDep.Get(), wMv.Get(), wMask.Get(), wOut.Get()};
            d3d11On12->ReleaseWrappedResources(arr, 6u);
            d3d11Ctx->Flush();
            wrappedAcquired = false;
        }
        wOut.Reset(); wMask.Reset(); wMv.Reset(); wDep.Reset(); wUi.Reset(); wHud.Reset();
        if (d3d11Ctx) {
            d3d11Ctx->ClearState();
            d3d11Ctx->Flush();
        }
        d12Out.Reset(); d12Mask.Reset(); d12Mv.Reset(); d12Dep.Reset(); d12Ui.Reset(); d12Hud.Reset();
        cpuHud.clear(); cpuUi.clear(); cpuDep.clear(); cpuMv.clear(); cpuMask.clear();
        w = 0; h = 0;
    }
    bool Create(ID3D12Device* dev12, ID3D11On12Device* d3d11On12, uint32_t width, uint32_t height) {
        w = width; h = height;
        auto makeTex = [&](DXGI_FORMAT fmt, D3D12_RESOURCE_FLAGS flags, D3D12_RESOURCE_STATES state,
                           ComPtr<ID3D12Resource>& out) {
            D3D12_HEAP_PROPERTIES hp{}; hp.Type = D3D12_HEAP_TYPE_DEFAULT;
            D3D12_RESOURCE_DESC rd{}; rd.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
            rd.Width = w; rd.Height = h; rd.DepthOrArraySize = 1; rd.MipLevels = 1;
            rd.Format = fmt; rd.SampleDesc.Count = 1; rd.Flags = flags;
            return SUCCEEDED(dev12->CreateCommittedResource(
                &hp, D3D12_HEAP_FLAG_NONE, &rd, state, nullptr, IID_PPV_ARGS(&out)));
        };
        if (!makeTex(DXGI_FORMAT_R32G32B32A32_FLOAT, D3D12_RESOURCE_FLAG_NONE, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE, d12Hud) ||
            !makeTex(DXGI_FORMAT_R32G32B32A32_FLOAT, D3D12_RESOURCE_FLAG_NONE, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE, d12Ui) ||
            !makeTex(DXGI_FORMAT_R32_FLOAT, D3D12_RESOURCE_FLAG_NONE, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE, d12Dep) ||
            !makeTex(DXGI_FORMAT_R32G32_FLOAT, D3D12_RESOURCE_FLAG_NONE, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE, d12Mv) ||
            !makeTex(DXGI_FORMAT_R8_UINT, D3D12_RESOURCE_FLAG_NONE, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE, d12Mask) ||
            !makeTex(DXGI_FORMAT_R8G8B8A8_UNORM, D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS, D3D12_RESOURCE_STATE_UNORDERED_ACCESS, d12Out)) {
            return false;
        }
        D3D11_RESOURCE_FLAGS fSrv{}; fSrv.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        D3D11_RESOURCE_FLAGS fUav{}; fUav.BindFlags = D3D11_BIND_UNORDERED_ACCESS;
        if (FAILED(d3d11On12->CreateWrappedResource(d12Hud.Get(),  &fSrv, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE, IID_PPV_ARGS(&wHud))) ||
            FAILED(d3d11On12->CreateWrappedResource(d12Ui.Get(),   &fSrv, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE, IID_PPV_ARGS(&wUi))) ||
            FAILED(d3d11On12->CreateWrappedResource(d12Dep.Get(),  &fSrv, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE, IID_PPV_ARGS(&wDep))) ||
            FAILED(d3d11On12->CreateWrappedResource(d12Mv.Get(),   &fSrv, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE, IID_PPV_ARGS(&wMv))) ||
            FAILED(d3d11On12->CreateWrappedResource(d12Mask.Get(), &fSrv, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE, IID_PPV_ARGS(&wMask))) ||
            FAILED(d3d11On12->CreateWrappedResource(d12Out.Get(),  &fUav, D3D12_RESOURCE_STATE_UNORDERED_ACCESS, D3D12_RESOURCE_STATE_UNORDERED_ACCESS, IID_PPV_ARGS(&wOut)))) {
            return false;
        }
        wrappedAcquired = true;
        cpuHud.resize(static_cast<size_t>(w) * h * 4u);
        cpuUi.resize(static_cast<size_t>(w) * h * 4u);
        cpuDep.resize(static_cast<size_t>(w) * h);
        cpuMv.resize(static_cast<size_t>(w) * h * 2u);
        cpuMask.resize(static_cast<size_t>(w) * h);
        return true;
    }
    void FillAndUploadViaD3D11(ID3D11On12Device* d3d11On12, ID3D11DeviceContext* d3d11Ctx, uint32_t frameIdx) {
        FillSceneBuffers(w, h, frameIdx,
                         cpuHud.data(), w * 4u,
                         cpuUi.data(),  w * 4u,
                         cpuDep.data(), w,
                         cpuMv.data(),  w * 2u,
                         cpuMask.data(), w);
        ID3D11Resource* inArr[5] = {wHud.Get(), wUi.Get(), wDep.Get(), wMv.Get(), wMask.Get()};
        if (!wrappedAcquired) {
            d3d11On12->AcquireWrappedResources(inArr, 5u);
        }
        d3d11Ctx->UpdateSubresource(wHud.Get(),  0u, nullptr, cpuHud.data(),  w * 16u, 0u);
        d3d11Ctx->UpdateSubresource(wUi.Get(),   0u, nullptr, cpuUi.data(),   w * 16u, 0u);
        d3d11Ctx->UpdateSubresource(wDep.Get(),  0u, nullptr, cpuDep.data(),  w * 4u,  0u);
        d3d11Ctx->UpdateSubresource(wMv.Get(),   0u, nullptr, cpuMv.data(),   w * 8u,  0u);
        d3d11Ctx->UpdateSubresource(wMask.Get(), 0u, nullptr, cpuMask.data(), w,       0u);
        if (wrappedAcquired) {
            ID3D11Resource* allArr[6] = {wHud.Get(), wUi.Get(), wDep.Get(), wMv.Get(), wMask.Get(), wOut.Get()};
            d3d11On12->ReleaseWrappedResources(allArr, 6u);
            wrappedAcquired = false;
        } else {
            d3d11On12->ReleaseWrappedResources(inArr, 5u);
        }
        d3d11Ctx->Flush();
    }
};
uint32_t CountDebugErrors(ID3D12Device* dev) {
    ComPtr<ID3D12InfoQueue> iq;
    if (FAILED(dev->QueryInterface(IID_PPV_ARGS(&iq))) || !iq) return 0u;
    const UINT64 count = iq->GetNumStoredMessagesAllowedByRetrievalFilter();
    uint32_t errs = 0u;
    for (UINT64 i = 0; i < count; ++i) {
        SIZE_T len = 0;
        iq->GetMessage(i, nullptr, &len);
        if (len == 0) continue;
        std::vector<uint8_t> buf(len);
        auto* msg = reinterpret_cast<D3D12_MESSAGE*>(buf.data());
        if (SUCCEEDED(iq->GetMessage(i, msg, &len))) {
            if (msg->Severity == D3D12_MESSAGE_SEVERITY_ERROR ||
                msg->Severity == D3D12_MESSAGE_SEVERITY_CORRUPTION) {
                ++errs;
                std::printf("  D3D12 ERROR: %s\n", msg->pDescription ? msg->pDescription : "(null)");
            }
        }
    }
    return errs;
}
int RunVulkanSwapchainDemo(const DemoOptions& opts) {
    const int targetFrames = opts.resizeStress ? static_cast<int>(kTotalStressFrames) : opts.headlessFrames;
    const bool isHeadless  = (targetFrames > 0);
    const char* modeLabel  = opts.useStack ? "Vulkan 1.3+Stack" : "Vulkan 1.3";
    std::printf("================================================================\n");
    std::printf("warppulse_swapchain_demo — Release-21 Vulkan WSI swapchain (%s%s%s)\n",
                isHeadless ? "headless" : "interactive",
                opts.useStack ? ", 3-DLL stack" : "",
                opts.resizeStress ? ", resize-stress" : "");
    std::printf("================================================================\n");
    TelemetryTracker telemetry;
    CHECK(telemetry.Open(opts), "Telemetry initialized");
    CleanRoomStackLoader dlls;
    if (!dlls.Load(opts)) return 1;
    const char* instExts[2] = { VK_KHR_SURFACE_EXTENSION_NAME, VK_KHR_WIN32_SURFACE_EXTENSION_NAME };
    VkApplicationInfo ai{VK_STRUCTURE_TYPE_APPLICATION_INFO, nullptr, "warppulse_vk_swapchain_demo", 1, nullptr, 0, VK_API_VERSION_1_3};
    VkInstanceCreateInfo ici{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO, nullptr, 0, &ai, 0, nullptr, 2, instExts};
    VkInstance inst = VK_NULL_HANDLE;
    CHECK(vkCreateInstance(&ici, nullptr, &inst) == VK_SUCCESS, "vkCreateInstance (API 1.3 + Win32 surface) succeeded");
    if (inst == VK_NULL_HANDLE) { dlls.Unload(); return 1; }
    uint32_t curW = opts.initW ? opts.initW : (isHeadless ? 640u : 1280u);
    uint32_t curH = opts.initH ? opts.initH : (isHeadless ? 360u : 720u);
    bool curSubrectActive = opts.useSubrect;
    WindowState wState{};
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = DemoWndProc;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpszClassName = L"WarpPulseVkSwapchainDemoClass";
    RegisterClassExW(&wc);
    RECT initRc{0, 0, static_cast<LONG>(curW), static_cast<LONG>(curH)};
    AdjustWindowRectEx(&initRc, WS_OVERLAPPEDWINDOW, FALSE, 0);
    HWND hwnd = CreateWindowExW(
        0, wc.lpszClassName, L"WarpPulse Clean-Room Vulkan Swapchain Demo",
        WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT,
        initRc.right - initRc.left, initRc.bottom - initRc.top,
        nullptr, nullptr, wc.hInstance, &wState);
    CHECK(hwnd != nullptr, "Created Win32 window for Vulkan WSI");
    if (!isHeadless && hwnd) ShowWindow(hwnd, SW_SHOW);
    VkWin32SurfaceCreateInfoKHR sci{VK_STRUCTURE_TYPE_WIN32_SURFACE_CREATE_INFO_KHR, nullptr, 0, wc.hInstance, hwnd};
    VkSurfaceKHR surface = VK_NULL_HANDLE;
    CHECK(vkCreateWin32SurfaceKHR(inst, &sci, nullptr, &surface) == VK_SUCCESS, "vkCreateWin32SurfaceKHR succeeded");
    if (surface == VK_NULL_HANDLE) {
        if (hwnd) { SetWindowLongPtrW(hwnd, GWLP_USERDATA, 0); DestroyWindow(hwnd); }
        UnregisterClassW(wc.lpszClassName, wc.hInstance);
        vkDestroyInstance(inst, nullptr);
        dlls.Unload();
        return 1;
    }
    uint32_t pdCount = 0;
    vkEnumeratePhysicalDevices(inst, &pdCount, nullptr);
    std::vector<VkPhysicalDevice> pds(pdCount);
    if (pdCount > 0) vkEnumeratePhysicalDevices(inst, &pdCount, pds.data());
    VkPhysicalDevice physDev = VK_NULL_HANDLE;
    uint32_t qFam = UINT32_MAX;
    for (VkPhysicalDevice pd : pds) {
        VkPhysicalDeviceVulkan12Features vk12{};
        vk12.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES;
        VkPhysicalDeviceFeatures2 f2{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2, &vk12, {}};
        vkGetPhysicalDeviceFeatures2(pd, &f2);
        if (!f2.features.shaderInt64 || !vk12.shaderBufferInt64Atomics) continue;
        uint32_t qc = 0;
        vkGetPhysicalDeviceQueueFamilyProperties(pd, &qc, nullptr);
        std::vector<VkQueueFamilyProperties> qps(qc);
        vkGetPhysicalDeviceQueueFamilyProperties(pd, &qc, qps.data());
        for (uint32_t qi = 0; qi < qc; ++qi) {
            VkBool32 presentOk = VK_FALSE;
            vkGetPhysicalDeviceSurfaceSupportKHR(pd, qi, surface, &presentOk);
            if ((qps[qi].queueFlags & (VK_QUEUE_GRAPHICS_BIT | VK_QUEUE_COMPUTE_BIT)) ==
                    (VK_QUEUE_GRAPHICS_BIT | VK_QUEUE_COMPUTE_BIT) &&
                presentOk == VK_TRUE) {
                physDev = pd;
                qFam = qi;
                break;
            }
        }
        if (physDev != VK_NULL_HANDLE) break;
    }
    CHECK(physDev != VK_NULL_HANDLE, "Selected Vulkan 1.3 physical device with Int64Atomics + WSI present");
    if (physDev == VK_NULL_HANDLE) {
        vkDestroySurfaceKHR(inst, surface, nullptr);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, 0);
        DestroyWindow(hwnd);
        UnregisterClassW(wc.lpszClassName, wc.hInstance);
        vkDestroyInstance(inst, nullptr);
        dlls.Unload();
        return 1;
    }
    float prio = 1.0f;
    VkDeviceQueueCreateInfo qci{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO, nullptr, 0, qFam, 1, &prio};
    const char* devExts[1] = { VK_KHR_SWAPCHAIN_EXTENSION_NAME };
    VkPhysicalDeviceVulkan12Features en12{};
    en12.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES;
    en12.shaderBufferInt64Atomics = VK_TRUE;
    VkPhysicalDeviceFeatures2 en2{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2, &en12, {}};
    en2.features.shaderInt64 = VK_TRUE;
    VkDeviceCreateInfo dci{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO, &en2, 0, 1, &qci, 0, nullptr, 1, devExts, nullptr};
    VkDevice device = VK_NULL_HANDLE;
    CHECK(vkCreateDevice(physDev, &dci, nullptr, &device) == VK_SUCCESS, "Created Vulkan 1.3 logical device");
    VkQueue queue = VK_NULL_HANDLE;
    vkGetDeviceQueue(device, qFam, 0, &queue);
    VkCommandPool cmdPool = VK_NULL_HANDLE;
    VkCommandPoolCreateInfo cpci{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO, nullptr,
                                 VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT, qFam};
    VkCommandBuffer cmd = VK_NULL_HANDLE;
    VkSemaphore imgAvail = VK_NULL_HANDLE;
    std::vector<VkSemaphore> rendDone;
    VkFence inFlight = VK_NULL_HANDLE;
    VkSemaphoreCreateInfo smci{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO, nullptr, 0};
    VkFenceCreateInfo fci{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO, nullptr, 0};
    bool syncOk = (vkCreateCommandPool(device, &cpci, nullptr, &cmdPool) == VK_SUCCESS);
    if (syncOk) {
        VkCommandBufferAllocateInfo cbai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, nullptr, cmdPool,
                                         VK_COMMAND_BUFFER_LEVEL_PRIMARY, 1};
        syncOk = (vkAllocateCommandBuffers(device, &cbai, &cmd) == VK_SUCCESS) &&
                 (vkCreateSemaphore(device, &smci, nullptr, &imgAvail) == VK_SUCCESS) &&
                 (vkCreateFence(device, &fci, nullptr, &inFlight) == VK_SUCCESS);
    }
    CHECK(syncOk, "Created Vulkan command pool, command buffer, semaphores, and fence");
    auto findMem = [&](uint32_t filter, VkMemoryPropertyFlags props) -> uint32_t {
        VkPhysicalDeviceMemoryProperties mp{};
        vkGetPhysicalDeviceMemoryProperties(physDev, &mp);
        for (uint32_t i = 0; i < mp.memoryTypeCount; ++i) {
            if ((filter & (1u << i)) != 0u && (mp.memoryTypes[i].propertyFlags & props) == props) return i;
        }
        return UINT32_MAX;
    };
    auto vkBarrier = [&](VkCommandBuffer cb, VkImage img, VkImageLayout ol, VkImageLayout nl,
                         VkAccessFlags sa, VkAccessFlags da, VkPipelineStageFlags ss, VkPipelineStageFlags ds) {
        VkImageMemoryBarrier b{}; b.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
        b.oldLayout = ol; b.newLayout = nl; b.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED; b.image = img;
        b.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        b.srcAccessMask = sa; b.dstAccessMask = da;
        vkCmdPipelineBarrier(cb, ss, ds, 0, 0, nullptr, 0, nullptr, 1, &b);
    };
    struct VkTex {
        VkImage img = VK_NULL_HANDLE;
        VkDeviceMemory mem = VK_NULL_HANDLE;
        VkImageView view = VK_NULL_HANDLE;
        VkBuffer stg = VK_NULL_HANDLE;
        VkDeviceMemory stgMem = VK_NULL_HANDLE;
        void* mapped = nullptr;
    };
    struct VkScene {
        uint32_t w = 0, h = 0;
        VkTex hud, ui, dep, mv, mask, out;
        void Destroy(VkDevice dev) {
            VkTex* all[6] = {&hud, &ui, &dep, &mv, &mask, &out};
            for (VkTex* t : all) {
                if (t->mapped && t->stgMem) { vkUnmapMemory(dev, t->stgMem); t->mapped = nullptr; }
                if (t->view) { vkDestroyImageView(dev, t->view, nullptr); t->view = VK_NULL_HANDLE; }
                if (t->img) { vkDestroyImage(dev, t->img, nullptr); t->img = VK_NULL_HANDLE; }
                if (t->mem) { vkFreeMemory(dev, t->mem, nullptr); t->mem = VK_NULL_HANDLE; }
                if (t->stg) { vkDestroyBuffer(dev, t->stg, nullptr); t->stg = VK_NULL_HANDLE; }
                if (t->stgMem) { vkFreeMemory(dev, t->stgMem, nullptr); t->stgMem = VK_NULL_HANDLE; }
            }
            w = 0; h = 0;
        }
    } vkScene;
    auto createVkTex = [&](VkFormat fmt, VkImageUsageFlags usage, uint32_t bpp, uint32_t w, uint32_t h, VkTex& o) -> bool {
        VkImageCreateInfo ii{}; ii.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
        ii.imageType = VK_IMAGE_TYPE_2D; ii.format = fmt; ii.extent = {w, h, 1u};
        ii.mipLevels = 1; ii.arrayLayers = 1; ii.samples = VK_SAMPLE_COUNT_1_BIT;
        ii.tiling = VK_IMAGE_TILING_OPTIMAL; ii.usage = usage; ii.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
        if (vkCreateImage(device, &ii, nullptr, &o.img) != VK_SUCCESS) return false;
        VkMemoryRequirements mr{}; vkGetImageMemoryRequirements(device, o.img, &mr);
        uint32_t mt = findMem(mr.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
        if (mt == UINT32_MAX) return false;
        VkMemoryAllocateInfo mai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, nullptr, mr.size, mt};
        if (vkAllocateMemory(device, &mai, nullptr, &o.mem) != VK_SUCCESS) return false;
        vkBindImageMemory(device, o.img, o.mem, 0);
        VkImageViewCreateInfo vi{}; vi.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
        vi.image = o.img; vi.viewType = VK_IMAGE_VIEW_TYPE_2D; vi.format = fmt;
        vi.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        if (vkCreateImageView(device, &vi, nullptr, &o.view) != VK_SUCCESS) return false;
        if (bpp > 0u) {
            const VkDeviceSize bytes = static_cast<VkDeviceSize>(w) * h * bpp;
            VkBufferCreateInfo bi{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, nullptr, 0, bytes,
                                  VK_BUFFER_USAGE_TRANSFER_SRC_BIT, VK_SHARING_MODE_EXCLUSIVE, 0, nullptr};
            if (vkCreateBuffer(device, &bi, nullptr, &o.stg) != VK_SUCCESS) return false;
            VkMemoryRequirements bmr{}; vkGetBufferMemoryRequirements(device, o.stg, &bmr);
            uint32_t bmt = findMem(bmr.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
            if (bmt == UINT32_MAX) return false;
            VkMemoryAllocateInfo bmai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, nullptr, bmr.size, bmt};
            if (vkAllocateMemory(device, &bmai, nullptr, &o.stgMem) != VK_SUCCESS) return false;
            vkBindBufferMemory(device, o.stg, o.stgMem, 0);
            if (vkMapMemory(device, o.stgMem, 0, bytes, 0, &o.mapped) != VK_SUCCESS) return false;
        }
        return true;
    };
    auto createVkScene = [&](uint32_t w, uint32_t h) -> bool {
        vkScene.Destroy(device);
        vkScene.w = w; vkScene.h = h;
        const VkImageUsageFlags inUsage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
        return createVkTex(VK_FORMAT_R32G32B32A32_SFLOAT, inUsage, 16u, w, h, vkScene.hud) &&
               createVkTex(VK_FORMAT_R32G32B32A32_SFLOAT, inUsage, 16u, w, h, vkScene.ui) &&
               createVkTex(VK_FORMAT_R32_SFLOAT, inUsage, 4u, w, h, vkScene.dep) &&
               createVkTex(VK_FORMAT_R32G32_SFLOAT, inUsage, 8u, w, h, vkScene.mv) &&
               createVkTex(VK_FORMAT_R8_UINT, inUsage, 1u, w, h, vkScene.mask) &&
               createVkTex(VK_FORMAT_R32G32B32A32_SFLOAT, VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT, 0u, w, h, vkScene.out);
    };
    VkSwapchainKHR swapchain = VK_NULL_HANDLE;
    std::vector<VkImage> scImages;
    VkExtent2D scExtent{curW, curH};
    auto createSwapchain = [&](uint32_t reqW, uint32_t reqH) -> bool {
        if (swapchain != VK_NULL_HANDLE) {
            vkDestroySwapchainKHR(device, swapchain, nullptr);
            swapchain = VK_NULL_HANDLE;
        }
        VkSurfaceCapabilitiesKHR caps{};
        if (vkGetPhysicalDeviceSurfaceCapabilitiesKHR(physDev, surface, &caps) != VK_SUCCESS) return false;
        uint32_t fmCount = 0;
        vkGetPhysicalDeviceSurfaceFormatsKHR(physDev, surface, &fmCount, nullptr);
        std::vector<VkSurfaceFormatKHR> fmts(fmCount);
        vkGetPhysicalDeviceSurfaceFormatsKHR(physDev, surface, &fmCount, fmts.data());
        VkSurfaceFormatKHR chosen = fmts.empty() ? VkSurfaceFormatKHR{VK_FORMAT_B8G8R8A8_UNORM, VK_COLOR_SPACE_SRGB_NONLINEAR_KHR} : fmts[0];
        for (const auto& f : fmts) {
            if (f.format == VK_FORMAT_B8G8R8A8_UNORM || f.format == VK_FORMAT_R8G8B8A8_UNORM) { chosen = f; break; }
        }
        const uint32_t minW = std::max(1u, caps.minImageExtent.width);
        const uint32_t minH = std::max(1u, caps.minImageExtent.height);
        const uint32_t maxW = std::max(minW, caps.maxImageExtent.width);
        const uint32_t maxH = std::max(minH, caps.maxImageExtent.height);
        scExtent.width  = std::clamp(reqW, minW, maxW);
        scExtent.height = std::clamp(reqH, minH, maxH);
        uint32_t imgCount = std::max(2u, caps.minImageCount);
        if (caps.maxImageCount > 0u && imgCount > caps.maxImageCount) imgCount = caps.maxImageCount;
        VkSwapchainCreateInfoKHR spci{};
        spci.sType = VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR;
        spci.surface = surface;
        spci.minImageCount = imgCount;
        spci.imageFormat = chosen.format;
        spci.imageColorSpace = chosen.colorSpace;
        spci.imageExtent = scExtent;
        spci.imageArrayLayers = 1u;
        spci.imageUsage = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
        spci.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE;
        spci.preTransform = caps.currentTransform;
        spci.compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
        spci.presentMode = VK_PRESENT_MODE_FIFO_KHR;
        spci.clipped = VK_TRUE;
        if (vkCreateSwapchainKHR(device, &spci, nullptr, &swapchain) != VK_SUCCESS) return false;
        uint32_t scCount = 0;
        vkGetSwapchainImagesKHR(device, swapchain, &scCount, nullptr);
        scImages.resize(scCount);
        vkGetSwapchainImagesKHR(device, swapchain, &scCount, scImages.data());
        for (VkSemaphore s : rendDone) if (s) vkDestroySemaphore(device, s, nullptr);
        rendDone.assign(scCount, VK_NULL_HANDLE);
        for (uint32_t i = 0; i < scCount; ++i) {
            if (vkCreateSemaphore(device, &smci, nullptr, &rendDone[i]) != VK_SUCCESS) return false;
        }
        return true;
    };
    CHECK(createSwapchain(curW, curH), "Created Vulkan WSI VkSwapchainKHR");
    CHECK(dlls.fnInitExtVk(physDev, device, queue, qFam, WARPPULSE_SHADER_DIR) == 1u,
          "WarpPulse_InitExternalVulkan succeeded");
    if (opts.useStack) {
        CHECK(dlls.fnPredictInit() == 1u, "WarpPulse_Predict_InitContext succeeded (Vulkan)");
        g_stackEvalNative = dlls.fnEvalNat;
    }
    uint64_t dummyHud = 1u, dummyDep = 2u, dummyOut = 3u, dummyUi = 4u, dummyMask = 5u;
    float idMat[16]{}, perspMat[16]{}, prevPerspMat[16]{}, curMat[16]{}, prevMat[16]{}, predMat[16]{};
    SetIdentity(idMat);
    MakePerspective(perspMat, curW, curH);
    std::memcpy(prevPerspMat, perspMat, sizeof(prevPerspMat));
    SetIdentity(curMat);
    SetIdentity(prevMat);
    SetIdentity(predMat);
    SubrectSpec curSr = ComputeSubrect(curW, curH, curSubrectActive);
    DemoParams params;
    ApplySubrectParams(params, curSr, curSubrectActive);
    params.setPtr("HudlessColor", &dummyHud);
    params.setPtr("Depth", &dummyDep);
    params.setPtr("Output", &dummyOut);
    params.setPtr("UIColorAlpha", &dummyUi);
    params.setPtr("NoWarpMask", &dummyMask);
    params.setPtr("WarpPulse.WorldToViewMatrix", curMat);
    params.setPtr("WarpPulse.ViewToClipMatrix", perspMat);
    params.setPtr("WarpPulse.PrevRenderedViewToClipMatrix", prevPerspMat);
    params.setPtr("WarpPulse.PrevRenderedWorldToViewMatrix", idMat);
    params.setI32("WarpPulse.DepthInverted", 1);
    void* handle = nullptr;
    CHECK(dlls.fnCreate(15u, &params, &handle) == 1u && handle != nullptr, "Vulkan CreateFeature succeeded");
    if (opts.useStack && handle != nullptr) {
        CHECK(dlls.fnLwInit(reinterpret_cast<void*>(dlls.fnPredictShared),
                            reinterpret_cast<void*>(&StackEvalTrampoline),
                            handle) == 1u,
              "WarpPulse_Warp_InitContext succeeded (Vulkan)");
    }
    CHECK(createVkScene(curW, curH), "Created Vulkan GPU-resident scene textures");
    int32_t  totalStackEvals = 0;
    uint32_t sawPredictHandshake = 0u;
    uint32_t sceneFrameIdx = 0u;
    auto doVkResize = [&](uint32_t nw, uint32_t nh, bool subrectOn, bool resizeWindow) -> bool {
        vkDeviceWaitIdle(device);
        if (opts.useStack) {
            dlls.AccumulateStats(totalStackEvals, sawPredictHandshake);
            dlls.fnLwShut();
        }
        if (handle) { dlls.fnRelease(handle); handle = nullptr; }
        if (resizeWindow) {
            ResizeWindowClient(hwnd, nw, nh);
        }
        curW = nw;
        curH = nh;
        curSubrectActive = subrectOn;
        curSr = ComputeSubrect(curW, curH, curSubrectActive);
        std::memcpy(prevPerspMat, perspMat, sizeof(prevPerspMat));
        MakePerspective(perspMat, curSr.w, curSr.h);
        ApplySubrectParams(params, curSr, curSubrectActive);
        if (!createSwapchain(curW, curH) || !createVkScene(curW, curH)) return false;
        const bool ok = (dlls.fnCreate(15u, &params, &handle) == 1u && handle != nullptr);
        sceneFrameIdx = 0u;
        if (ok && opts.useStack) {
            return dlls.fnLwInit(reinterpret_cast<void*>(dlls.fnPredictShared),
                                 reinterpret_cast<void*>(&StackEvalTrampoline),
                                 handle) == 1u;
        }
        return ok;
    };
    auto fillAndRecordVk = [&](VkCommandBuffer cb, uint32_t frameIdx) {
        const uint32_t w = vkScene.w, h = vkScene.h;
        FillSceneBuffers(w, h, frameIdx,
                         static_cast<float*>(vkScene.hud.mapped), w * 4u,
                         static_cast<float*>(vkScene.ui.mapped),  w * 4u,
                         static_cast<float*>(vkScene.dep.mapped), w,
                         static_cast<float*>(vkScene.mv.mapped),  w * 2u,
                         static_cast<uint8_t*>(vkScene.mask.mapped), w);
        VkTex* ins[5] = {&vkScene.hud, &vkScene.ui, &vkScene.dep, &vkScene.mv, &vkScene.mask};
        for (VkTex* t : ins) {
            vkBarrier(cb, t->img, frameIdx == 0u ? VK_IMAGE_LAYOUT_UNDEFINED : VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                      VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                      frameIdx == 0u ? 0u : VK_ACCESS_SHADER_READ_BIT, VK_ACCESS_TRANSFER_WRITE_BIT,
                      frameIdx == 0u ? VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT : VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                      VK_PIPELINE_STAGE_TRANSFER_BIT);
            VkBufferImageCopy r{}; r.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}; r.imageExtent = {w, h, 1u};
            vkCmdCopyBufferToImage(cb, t->stg, t->img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &r);
            vkBarrier(cb, t->img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                      VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT,
                      VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
        }
        vkBarrier(cb, vkScene.out.img, frameIdx == 0u ? VK_IMAGE_LAYOUT_UNDEFINED : VK_IMAGE_LAYOUT_GENERAL,
                  VK_IMAGE_LAYOUT_GENERAL,
                  frameIdx == 0u ? 0u : VK_ACCESS_SHADER_WRITE_BIT, VK_ACCESS_SHADER_WRITE_BIT,
                  frameIdx == 0u ? VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT : VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                  VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
    };
    const auto tStart = std::chrono::steady_clock::now();
    auto lastHudUpdate = tStart;
    uint32_t framesRendered = 0u;
    bool allFramesOk = true;
    const int resizeAt = (!opts.resizeStress && targetFrames > 1) ? (targetFrames / 2) : -1;
    while (!wState.quit) {
        MSG msg{};
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        if (wState.quit) break;
        if (opts.resizeStress && framesRendered > 0u && (framesRendered % kStressFramesPerStep) == 0u) {
            const uint32_t stepIdx = framesRendered / kStressFramesPerStep;
            const auto& step = kResizeStressSteps[stepIdx];
            const bool rOk = doVkResize(step.w, step.h, step.useSubrect || opts.useSubrect, true);
            CHECK(rOk, (std::string("Vulkan resize-stress step -> ") + step.label).c_str());
            if (!rOk) { allFramesOk = false; break; }
            wState.resizePending = false;
        } else if (!opts.resizeStress && isHeadless && static_cast<int>(framesRendered) == resizeAt) {
            const bool rOk = doVkResize(800u, 450u, opts.useSubrect, true);
            CHECK(rOk, "Vulkan headless mid-run swapchain resize (640x360 -> 800x450) succeeded");
            if (!rOk) { allFramesOk = false; break; }
            wState.resizePending = false;
        } else if (!isHeadless && wState.resizePending) {
            wState.resizePending = false;
            if (!doVkResize(wState.newW, wState.newH, opts.useSubrect, false)) {
                allFramesOk = false;
                break;
            }
        }
        const auto tFrameStart = std::chrono::steady_clock::now();
        const FrameCameraChoice cam = PrepareFrameCamera(
            opts, wState, framesRendered, dlls.fnPredictPredict,
            idMat, perspMat, curMat, prevMat, predMat, params);
        if (cam.isRenderedFrame != 0) {
            std::memcpy(prevPerspMat, perspMat, sizeof(prevPerspMat));
        }
        uint32_t imgIdx = 0u;
        VkResult acqRes = vkAcquireNextImageKHR(device, swapchain, 5000000000ULL, imgAvail, VK_NULL_HANDLE, &imgIdx);
        if (acqRes == VK_ERROR_OUT_OF_DATE_KHR) {
            if (!doVkResize(curW, curH, curSubrectActive, false)) { allFramesOk = false; break; }
            acqRes = vkAcquireNextImageKHR(device, swapchain, 5000000000ULL, imgAvail, VK_NULL_HANDLE, &imgIdx);
        }
        if (acqRes != VK_SUCCESS && acqRes != VK_SUBOPTIMAL_KHR) {
            allFramesOk = false;
            break;
        }
        vkResetCommandBuffer(cmd, 0);
        VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO, nullptr,
                                    VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT, nullptr};
        vkBeginCommandBuffer(cmd, &bi);
        fillAndRecordVk(cmd, sceneFrameIdx++);
        warppulse::wrapper::VulkanNativeResourceBindings nr{};
        nr.hudlessView    = vkScene.hud.view;
        nr.uiView         = vkScene.ui.view;
        nr.depthView      = vkScene.dep.view;
        nr.motionVecsView = vkScene.mv.view;
        nr.noWarpMaskView = vkScene.mask.view;
        nr.outputView     = vkScene.out.view;
        nr.scatterW       = curW;
        nr.scatterH       = curH;
        uint32_t rc = 0u;
        if (opts.useStack && dlls.fnLwEval != nullptr) {
            g_stackEvalParams   = &params;
            g_stackEvalBindings = &nr;
            rc = (dlls.fnLwEval(cmd, framesRendered + 1u) == 0) ? 1u : 0u;
        } else {
            rc = dlls.fnEvalNat(cmd, handle, &params, &nr);
        }
        vkBarrier(cmd, vkScene.out.img, VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                  VK_ACCESS_SHADER_WRITE_BIT, VK_ACCESS_TRANSFER_READ_BIT,
                  VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);
        vkBarrier(cmd, scImages[imgIdx], VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                  0, VK_ACCESS_TRANSFER_WRITE_BIT,
                  VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);
        VkImageBlit blit{};
        blit.srcSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        blit.srcOffsets[0]  = {static_cast<int32_t>(curSr.x), static_cast<int32_t>(curSr.y), 0};
        blit.srcOffsets[1]  = {static_cast<int32_t>(curSr.x + curSr.w), static_cast<int32_t>(curSr.y + curSr.h), 1};
        blit.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        blit.dstOffsets[1]  = {static_cast<int32_t>(scExtent.width), static_cast<int32_t>(scExtent.height), 1};
        vkCmdBlitImage(cmd, vkScene.out.img, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                       scImages[imgIdx], VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &blit, VK_FILTER_NEAREST);
        vkBarrier(cmd, vkScene.out.img, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_LAYOUT_GENERAL,
                  VK_ACCESS_TRANSFER_READ_BIT, VK_ACCESS_SHADER_WRITE_BIT,
                  VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
        vkBarrier(cmd, scImages[imgIdx], VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR,
                  VK_ACCESS_TRANSFER_WRITE_BIT, 0,
                  VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT);
        vkEndCommandBuffer(cmd);
        VkPipelineStageFlags waitRelease = VK_PIPELINE_STAGE_TRANSFER_BIT;
        VkSemaphore sigSem = rendDone[imgIdx];
        VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO, nullptr, 1, &imgAvail, &waitRelease, 1, &cmd, 1, &sigSem};
        if (rc != 1u || vkQueueSubmit(queue, 1, &si, inFlight) != VK_SUCCESS) { allFramesOk = false; break; }
        VkPresentInfoKHR pi{VK_STRUCTURE_TYPE_PRESENT_INFO_KHR, nullptr, 1, &sigSem, 1, &swapchain, &imgIdx, nullptr};
        const VkResult presRes = vkQueuePresentKHR(queue, &pi);
        if (presRes != VK_SUCCESS && presRes != VK_SUBOPTIMAL_KHR && presRes != VK_ERROR_OUT_OF_DATE_KHR) {
            allFramesOk = false;
            break;
        }
        if (vkWaitForFences(device, 1, &inFlight, VK_TRUE, 5000000000ULL) != VK_SUCCESS) { allFramesOk = false; break; }
        vkResetFences(device, 1, &inFlight);
        if (presRes == VK_ERROR_OUT_OF_DATE_KHR || presRes == VK_SUBOPTIMAL_KHR) {
            if (!isHeadless) wState.resizePending = true;
        }
        const auto tFrameEnd = std::chrono::steady_clock::now();
        const double frameMs = std::chrono::duration<double, std::milli>(tFrameEnd - tFrameStart).count();
        telemetry.Record(framesRendered, "Vulkan", opts.useStack,
                         curW, curH, curSr, cam.isRenderedFrame,
                         cam.inputYawDeg, cam.predYawDeg, cam.yawDeltaDeg,
                         cam.warpPass, frameMs);
        if (!isHeadless) {
            const double sinceHudMs = std::chrono::duration<double, std::milli>(tFrameEnd - lastHudUpdate).count();
            if (wState.titleDirty || sinceHudMs >= 150.0) {
                UpdateInteractiveTitle(hwnd, modeLabel, wState,
                                       HudSnapshot{frameMs, cam.yawDeltaDeg, cam.warpPass, curW, curH});
                wState.titleDirty = false;
                lastHudUpdate = tFrameEnd;
            }
        }
        ++framesRendered;
        if (isHeadless && static_cast<int>(framesRendered) >= targetFrames) break;
    }
    const double elapsedMs = std::chrono::duration<double, std::milli>(
        std::chrono::steady_clock::now() - tStart).count();
    const double avgMs = (framesRendered > 0u) ? (elapsedMs / framesRendered) : 0.0;
    std::printf("  Rendered %u Vulkan frames in %.2f ms (avg %.3f ms/frame, final %ux%u)\n",
                framesRendered, elapsedMs, avgMs, curW, curH);
    CHECK(allFramesOk && framesRendered > 0u, "All Vulkan swapchain frames rendered & presented cleanly");
    telemetry.CloseAndCheck(framesRendered);
    if (opts.useStack) {
        dlls.AccumulateStats(totalStackEvals, sawPredictHandshake);
        CHECK(totalStackEvals == static_cast<int32_t>(framesRendered) && sawPredictHandshake == 1u,
              "Vulkan 3-DLL stack GetStats reported exact evals and active Predict handshake");
    }
    vkDeviceWaitIdle(device);
    if (handle) CHECK(dlls.fnRelease(handle) == 1u, "Vulkan ReleaseFeature succeeded");
    if (opts.useStack) {
        if (dlls.fnLwShut) dlls.fnLwShut();
        if (dlls.fnPredictShut) dlls.fnPredictShut();
    }
    dlls.fnShut();
    CHECK(vkQueueWaitIdle(queue) == VK_SUCCESS, "Caller-owned Vulkan queue remains valid after DLL Shutdown");
    vkScene.Destroy(device);
    if (swapchain) vkDestroySwapchainKHR(device, swapchain, nullptr);
    if (imgAvail) vkDestroySemaphore(device, imgAvail, nullptr);
    for (VkSemaphore s : rendDone) if (s) vkDestroySemaphore(device, s, nullptr);
    rendDone.clear();
    if (inFlight) vkDestroyFence(device, inFlight, nullptr);
    if (cmdPool) vkDestroyCommandPool(device, cmdPool, nullptr);
    vkDestroyDevice(device, nullptr);
    vkDestroySurfaceKHR(inst, surface, nullptr);
    SetWindowLongPtrW(hwnd, GWLP_USERDATA, 0);
    DestroyWindow(hwnd);
    UnregisterClassW(wc.lpszClassName, wc.hInstance);
    vkDestroyInstance(inst, nullptr);
    dlls.Unload();
    std::printf("\n================================================================\n");
    std::printf("%d checks, %d failures\n", g_checks, g_failures);
    if (g_failures == 0) std::printf("ALL TESTS PASSED\n");
    else std::printf("FAILURES PRESENT\n");
    std::printf("================================================================\n");
    std::fflush(stdout);
    return g_failures == 0 ? 0 : 1;
}
int RunD3D11SwapchainDemo(const DemoOptions& opts) {
    const int targetFrames = opts.resizeStress ? static_cast<int>(kTotalStressFrames) : opts.headlessFrames;
    const bool isHeadless  = (targetFrames > 0);
    const char* modeLabel  = opts.useStack ? "D3D11On12+Stack" : "D3D11On12";
    std::printf("================================================================\n");
    std::printf("warppulse_swapchain_demo — Release-21 D3D11-on-12 DXGI swapchain (%s%s%s)\n",
                isHeadless ? "headless" : "interactive",
                opts.useStack ? ", 3-DLL stack" : "",
                opts.resizeStress ? ", resize-stress" : "");
    std::printf("================================================================\n");
    TelemetryTracker telemetry;
    CHECK(telemetry.Open(opts), "Telemetry initialized");
    char dbgEnv[16]{};
    const bool wantDebug = (GetEnvironmentVariableA("WARPPULSE_D3D12_DEBUG", dbgEnv, sizeof(dbgEnv)) > 0 && dbgEnv[0] == '1');
    if (wantDebug) {
        ComPtr<ID3D12Debug> dbg;
        if (SUCCEEDED(D3D12GetDebugInterface(IID_PPV_ARGS(&dbg))) && dbg) {
            dbg->EnableDebugLayer();
        }
    }
    CleanRoomStackLoader dlls;
    if (!dlls.Load(opts)) return 1;
    ComPtr<IDXGIFactory4> factory;
    CHECK(SUCCEEDED(CreateDXGIFactory2(wantDebug ? DXGI_CREATE_FACTORY_DEBUG : 0u, IID_PPV_ARGS(&factory))),
          "CreateDXGIFactory2 succeeded");
    ComPtr<ID3D12Device> device;
    for (UINT i = 0; factory; ++i) {
        ComPtr<IDXGIAdapter1> adapter;
        if (factory->EnumAdapters1(i, &adapter) == DXGI_ERROR_NOT_FOUND) break;
        DXGI_ADAPTER_DESC1 ad{};
        adapter->GetDesc1(&ad);
        if (ad.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) continue;
        ComPtr<ID3D12Device> cand;
        if (SUCCEEDED(D3D12CreateDevice(adapter.Get(), D3D_FEATURE_LEVEL_12_0, IID_PPV_ARGS(&cand)))) {
            D3D12_FEATURE_DATA_SHADER_MODEL sm{D3D_SHADER_MODEL_6_6};
            D3D12_FEATURE_DATA_D3D12_OPTIONS1 o1{};
            if (SUCCEEDED(cand->CheckFeatureSupport(D3D12_FEATURE_SHADER_MODEL, &sm, sizeof(sm))) &&
                sm.HighestShaderModel >= D3D_SHADER_MODEL_6_6 &&
                SUCCEEDED(cand->CheckFeatureSupport(D3D12_FEATURE_D3D12_OPTIONS1, &o1, sizeof(o1))) &&
                o1.Int64ShaderOps) {
                device = cand;
                break;
            }
        }
    }
    CHECK(device != nullptr, "Created SM 6.6 + Int64ShaderOps D3D12 device for D3D11-on-12");
    if (!device) { dlls.Unload(); return 1; }
    if (wantDebug) {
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
    ComPtr<ID3D12CommandQueue> queue;
    CHECK(SUCCEEDED(device->CreateCommandQueue(&qd, IID_PPV_ARGS(&queue))), "Created DIRECT command queue");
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
    if (!d3d11On12) { dlls.Unload(); return 1; }
    uint32_t curW = opts.initW ? opts.initW : (isHeadless ? 640u : 1280u);
    uint32_t curH = opts.initH ? opts.initH : (isHeadless ? 360u : 720u);
    bool curSubrectActive = opts.useSubrect;
    WindowState wState{};
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = DemoWndProc;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpszClassName = L"WarpPulseD3D11SwapchainDemoClass";
    RegisterClassExW(&wc);
    RECT initRc{0, 0, static_cast<LONG>(curW), static_cast<LONG>(curH)};
    AdjustWindowRectEx(&initRc, WS_OVERLAPPEDWINDOW, FALSE, 0);
    HWND hwnd = CreateWindowExW(
        0, wc.lpszClassName, L"WarpPulse Clean-Room D3D11-on-12 Swapchain Demo",
        WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT,
        initRc.right - initRc.left, initRc.bottom - initRc.top,
        nullptr, nullptr, wc.hInstance, &wState);
    CHECK(hwnd != nullptr, "Created Win32 window for D3D11-on-12 swapchain");
    if (!isHeadless && hwnd) ShowWindow(hwnd, SW_SHOW);
    DXGI_SWAP_CHAIN_DESC1 scd{};
    scd.Width = curW;
    scd.Height = curH;
    scd.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    scd.SampleDesc.Count = 1;
    scd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    scd.BufferCount = 2;
    scd.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
    ComPtr<IDXGISwapChain1> sc1;
    ComPtr<IDXGISwapChain3> swapChain;
    const bool scOk = SUCCEEDED(factory->CreateSwapChainForHwnd(queue.Get(), hwnd, &scd, nullptr, nullptr, &sc1)) &&
                      SUCCEEDED(sc1.As(&swapChain));
    CHECK(scOk, "Created flip-model IDXGISwapChain3 (D3D11-on-12)");
    if (!scOk) {
        DestroyWindow(hwnd);
        UnregisterClassW(wc.lpszClassName, wc.hInstance);
        dlls.Unload();
        return 1;
    }
    ComPtr<ID3D12CommandAllocator> alloc;
    ComPtr<ID3D12GraphicsCommandList> cmd;
    ComPtr<ID3D12Fence> fence;
    UINT64 fenceVal = 0;
    HANDLE fenceEvent = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    CHECK(SUCCEEDED(device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&alloc))) &&
          SUCCEEDED(device->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, alloc.Get(), nullptr, IID_PPV_ARGS(&cmd))) &&
          SUCCEEDED(cmd->Close()) &&
          SUCCEEDED(device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&fence))) &&
          fenceEvent != nullptr,
          "Created D3D12 command allocator, command list, and fence");
    auto waitCallerFence = [&]() -> bool {
        ++fenceVal;
        if (FAILED(queue->Signal(fence.Get(), fenceVal))) return false;
        if (fence->GetCompletedValue() < fenceVal) {
            if (FAILED(fence->SetEventOnCompletion(fenceVal, fenceEvent))) return false;
            return WaitForSingleObject(fenceEvent, 5000u) == WAIT_OBJECT_0;
        }
        return true;
    };
    CHECK(dlls.fnInitExtD3D11(device.Get(), queue.Get(), d3d11Dev.Get(), d3d11Ctx.Get(), WARPPULSE_SHADER_DIR) == 1u,
          "WarpPulse_InitExternalD3D11 succeeded");
    if (opts.useStack) {
        CHECK(dlls.fnPredictInit() == 1u, "WarpPulse_Predict_InitContext succeeded (D3D11-on-12)");
        g_stackEvalNative = dlls.fnEvalNat;
    }
    uint64_t dummyHud = 1u, dummyDep = 2u, dummyOut = 3u, dummyUi = 4u, dummyMask = 5u;
    float idMat[16]{}, perspMat[16]{}, prevPerspMat[16]{}, curMat[16]{}, prevMat[16]{}, predMat[16]{};
    SetIdentity(idMat);
    MakePerspective(perspMat, curW, curH);
    std::memcpy(prevPerspMat, perspMat, sizeof(prevPerspMat));
    SetIdentity(curMat);
    SetIdentity(prevMat);
    SetIdentity(predMat);
    SubrectSpec curSr = ComputeSubrect(curW, curH, curSubrectActive);
    DemoParams params;
    ApplySubrectParams(params, curSr, curSubrectActive);
    params.setPtr("HudlessColor", &dummyHud);
    params.setPtr("Depth", &dummyDep);
    params.setPtr("Output", &dummyOut);
    params.setPtr("UIColorAlpha", &dummyUi);
    params.setPtr("NoWarpMask", &dummyMask);
    params.setPtr("WarpPulse.WorldToViewMatrix", curMat);
    params.setPtr("WarpPulse.ViewToClipMatrix", perspMat);
    params.setPtr("WarpPulse.PrevRenderedViewToClipMatrix", prevPerspMat);
    params.setPtr("WarpPulse.PrevRenderedWorldToViewMatrix", idMat);
    params.setI32("WarpPulse.DepthInverted", 1);
    void* handle = nullptr;
    CHECK(dlls.fnCreate(15u, &params, &handle) == 1u && handle != nullptr, "D3D11-on-12 CreateFeature succeeded");
    if (opts.useStack && handle != nullptr) {
        CHECK(dlls.fnLwInit(reinterpret_cast<void*>(dlls.fnPredictShared),
                            reinterpret_cast<void*>(&StackEvalTrampoline),
                            handle) == 1u,
              "WarpPulse_Warp_InitContext succeeded (D3D11-on-12)");
    }
    D3D11SceneResources scene;
    CHECK(scene.Create(device.Get(), d3d11On12.Get(), curW, curH),
          "Created D3D11-on-12 wrapped scene textures");
    int32_t  totalStackEvals = 0;
    uint32_t sawPredictHandshake = 0u;
    bool     didResize = false;
    auto doD3D11Resize = [&](uint32_t nw, uint32_t nh, bool subrectOn) -> bool {
        if (!waitCallerFence()) return false;
        if (opts.useStack) {
            dlls.AccumulateStats(totalStackEvals, sawPredictHandshake);
            dlls.fnLwShut();
        }
        if (handle) { dlls.fnRelease(handle); handle = nullptr; }
        scene.Reset(d3d11On12.Get(), d3d11Ctx.Get());
        if (!waitCallerFence()) return false;
        if (FAILED(swapChain->ResizeBuffers(2, nw, nh, DXGI_FORMAT_R8G8B8A8_UNORM, 0))) return false;
        didResize = true;
        curW = nw;
        curH = nh;
        curSubrectActive = subrectOn;
        curSr = ComputeSubrect(curW, curH, curSubrectActive);
        std::memcpy(prevPerspMat, perspMat, sizeof(prevPerspMat));
        MakePerspective(perspMat, curSr.w, curSr.h);
        ApplySubrectParams(params, curSr, curSubrectActive);
        if (!scene.Create(device.Get(), d3d11On12.Get(), curW, curH)) return false;
        const bool ok = (dlls.fnCreate(15u, &params, &handle) == 1u && handle != nullptr);
        if (ok && opts.useStack) {
            return dlls.fnLwInit(reinterpret_cast<void*>(dlls.fnPredictShared),
                                 reinterpret_cast<void*>(&StackEvalTrampoline),
                                 handle) == 1u;
        }
        return ok;
    };
    const auto tStart = std::chrono::steady_clock::now();
    auto lastHudUpdate = tStart;
    uint32_t framesRendered = 0u;
    bool allFramesOk = true;
    const int resizeAt = (!opts.resizeStress && targetFrames > 1) ? (targetFrames / 2) : -1;
    while (!wState.quit) {
        MSG msg{};
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        if (wState.quit) break;
        if (opts.resizeStress && framesRendered > 0u && (framesRendered % kStressFramesPerStep) == 0u) {
            const uint32_t stepIdx = framesRendered / kStressFramesPerStep;
            const auto& step = kResizeStressSteps[stepIdx];
            const bool rOk = doD3D11Resize(step.w, step.h, step.useSubrect || opts.useSubrect);
            CHECK(rOk, (std::string("D3D11-on-12 resize-stress step -> ") + step.label).c_str());
            if (!rOk) { allFramesOk = false; break; }
            wState.resizePending = false;
        } else if (!opts.resizeStress && isHeadless && static_cast<int>(framesRendered) == resizeAt) {
            const bool rOk = doD3D11Resize(800u, 450u, opts.useSubrect);
            CHECK(rOk, "D3D11-on-12 headless mid-run swapchain resize (640x360 -> 800x450) succeeded");
            if (!rOk) { allFramesOk = false; break; }
            wState.resizePending = false;
        } else if (!isHeadless && wState.resizePending) {
            wState.resizePending = false;
            if (!doD3D11Resize(wState.newW, wState.newH, opts.useSubrect)) {
                allFramesOk = false;
                break;
            }
        }
        const auto tFrameStart = std::chrono::steady_clock::now();
        const FrameCameraChoice cam = PrepareFrameCamera(
            opts, wState, framesRendered, dlls.fnPredictPredict,
            idMat, perspMat, curMat, prevMat, predMat, params);
        if (cam.isRenderedFrame != 0) {
            std::memcpy(prevPerspMat, perspMat, sizeof(prevPerspMat));
        }
        scene.FillAndUploadViaD3D11(d3d11On12.Get(), d3d11Ctx.Get(), framesRendered);
        ComPtr<ID3D12Resource> backbuffer;
        if (FAILED(swapChain->GetBuffer(swapChain->GetCurrentBackBufferIndex(), IID_PPV_ARGS(&backbuffer)))) {
            allFramesOk = false;
            break;
        }
        if (FAILED(alloc->Reset()) || FAILED(cmd->Reset(alloc.Get(), nullptr))) {
            allFramesOk = false;
            break;
        }
        warppulse::wrapper::D3D12NativeResourceBindings nr{};
        nr.hudless    = scene.d12Hud.Get();
        nr.ui         = scene.d12Ui.Get();
        nr.depth      = scene.d12Dep.Get();
        nr.motionVecs = scene.d12Mv.Get();
        nr.noWarpMask = scene.d12Mask.Get();
        nr.output     = scene.d12Out.Get();
        nr.scatterW   = curW;
        nr.scatterH   = curH;
        uint32_t rc = 0u;
        if (opts.useStack && dlls.fnLwEval != nullptr) {
            g_stackEvalParams   = &params;
            g_stackEvalBindings = &nr;
            rc = (dlls.fnLwEval(cmd.Get(), framesRendered + 1u) == 0) ? 1u : 0u;
        } else {
            rc = dlls.fnEvalNat(cmd.Get(), handle, &params, &nr);
        }
        D3D12_RESOURCE_BARRIER toCopy[2]{};
        toCopy[0].Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
        toCopy[0].Transition = {scene.d12Out.Get(), D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES,
                                D3D12_RESOURCE_STATE_UNORDERED_ACCESS, D3D12_RESOURCE_STATE_COPY_SOURCE};
        toCopy[1].Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
        toCopy[1].Transition = {backbuffer.Get(), D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES,
                                D3D12_RESOURCE_STATE_PRESENT, D3D12_RESOURCE_STATE_COPY_DEST};
        cmd->ResourceBarrier(2, toCopy);
        cmd->CopyResource(backbuffer.Get(), scene.d12Out.Get());
        D3D12_RESOURCE_BARRIER afterCopy[2]{};
        afterCopy[0].Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
        afterCopy[0].Transition = {scene.d12Out.Get(), D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES,
                                   D3D12_RESOURCE_STATE_COPY_SOURCE, D3D12_RESOURCE_STATE_UNORDERED_ACCESS};
        afterCopy[1].Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
        afterCopy[1].Transition = {backbuffer.Get(), D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES,
                                   D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_PRESENT};
        cmd->ResourceBarrier(2, afterCopy);
        if (rc != 1u || FAILED(cmd->Close())) {
            allFramesOk = false;
            break;
        }
        ID3D12CommandList* lists[1] = {cmd.Get()};
        queue->ExecuteCommandLists(1, lists);
        if (FAILED(swapChain->Present(0, 0)) || !waitCallerFence()) {
            allFramesOk = false;
            break;
        }
        const auto tFrameEnd = std::chrono::steady_clock::now();
        const double frameMs = std::chrono::duration<double, std::milli>(tFrameEnd - tFrameStart).count();
        telemetry.Record(framesRendered, "D3D11On12", opts.useStack,
                         curW, curH, curSr, cam.isRenderedFrame,
                         cam.inputYawDeg, cam.predYawDeg, cam.yawDeltaDeg,
                         cam.warpPass, frameMs);
        if (!isHeadless) {
            const double sinceHudMs = std::chrono::duration<double, std::milli>(tFrameEnd - lastHudUpdate).count();
            if (wState.titleDirty || sinceHudMs >= 150.0) {
                UpdateInteractiveTitle(hwnd, modeLabel, wState,
                                       HudSnapshot{frameMs, cam.yawDeltaDeg, cam.warpPass, curW, curH});
                wState.titleDirty = false;
                lastHudUpdate = tFrameEnd;
            }
        }
        ++framesRendered;
        if (isHeadless && static_cast<int>(framesRendered) >= targetFrames) break;
    }
    const double elapsedMs = std::chrono::duration<double, std::milli>(
        std::chrono::steady_clock::now() - tStart).count();
    const double avgMs = (framesRendered > 0u) ? (elapsedMs / framesRendered) : 0.0;
    std::printf("  Rendered %u D3D11-on-12 frames in %.2f ms (avg %.3f ms/frame, final %ux%u)\n",
                framesRendered, elapsedMs, avgMs, curW, curH);
    CHECK(allFramesOk && framesRendered > 0u, "All D3D11-on-12 swapchain frames rendered & presented cleanly");
    telemetry.CloseAndCheck(framesRendered);
    if (opts.useStack) {
        dlls.AccumulateStats(totalStackEvals, sawPredictHandshake);
        CHECK(totalStackEvals == static_cast<int32_t>(framesRendered) && sawPredictHandshake == 1u,
              "D3D11-on-12 3-DLL stack GetStats reported exact evals and active Predict handshake");
    }
    if (handle) CHECK(dlls.fnRelease(handle) == 1u, "D3D11-on-12 ReleaseFeature succeeded");
    CHECK(waitCallerFence(), "Caller-owned D3D12/D3D11 queue remains valid after ReleaseFeature");
    swapChain.Reset();
    sc1.Reset();
    if (opts.useStack) {
        if (dlls.fnLwShut) dlls.fnLwShut();
        if (dlls.fnPredictShut) dlls.fnPredictShut();
    }
    dlls.fnShut();
    scene.Reset(d3d11On12.Get(), d3d11Ctx.Get());
    waitCallerFence();
    d3d11On12.Reset();
    d3d11Ctx.Reset();
    d3d11Dev.Reset();
    if (wantDebug) {
        CHECK(CountDebugErrors(device.Get()) == 0u, "D3D12 debug layer reported 0 errors (D3D11-on-12)");
    }
    cmd.Reset();
    alloc.Reset();
    queue.Reset();
    if (wantDebug && didResize) {
        fence.Detach();
    } else {
        fence.Reset();
    }
    if (fenceEvent) { CloseHandle(fenceEvent); fenceEvent = nullptr; }
    device.Reset();
    factory.Reset();
    if (hwnd) {
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, 0);
        DestroyWindow(hwnd);
        hwnd = nullptr;
    }
    UnregisterClassW(wc.lpszClassName, wc.hInstance);
    dlls.Unload();
    std::printf("\n================================================================\n");
    std::printf("%d checks, %d failures\n", g_checks, g_failures);
    if (g_failures == 0) std::printf("ALL TESTS PASSED\n");
    else std::printf("FAILURES PRESENT\n");
    std::printf("================================================================\n");
    std::fflush(stdout);
    return g_failures == 0 ? 0 : 1;
}
int RunD3D12SwapchainDemo(const DemoOptions& opts) {
    const int targetFrames = opts.resizeStress ? static_cast<int>(kTotalStressFrames) : opts.headlessFrames;
    const bool isHeadless  = (targetFrames > 0);
    const char* modeLabel  = opts.useStack ? "D3D12+Stack" : "D3D12";
    std::printf("================================================================\n");
    std::printf("warppulse_swapchain_demo — Release-21 DXGI swapchain host (%s%s%s)\n",
                isHeadless ? "headless" : "interactive",
                opts.useStack ? ", 3-DLL stack" : "",
                opts.resizeStress ? ", resize-stress" : "");
    std::printf("================================================================\n");
    TelemetryTracker telemetry;
    CHECK(telemetry.Open(opts), "Telemetry initialized");
    char dbgEnv[16]{};
    const bool wantDebug = (GetEnvironmentVariableA("WARPPULSE_D3D12_DEBUG", dbgEnv, sizeof(dbgEnv)) > 0 && dbgEnv[0] == '1');
    if (wantDebug) {
        ComPtr<ID3D12Debug> dbg;
        if (SUCCEEDED(D3D12GetDebugInterface(IID_PPV_ARGS(&dbg))) && dbg) {
            dbg->EnableDebugLayer();
        }
    }
    CleanRoomStackLoader dlls;
    if (!dlls.Load(opts)) return 1;
    ComPtr<IDXGIFactory4> factory;
    CHECK(SUCCEEDED(CreateDXGIFactory2(wantDebug ? DXGI_CREATE_FACTORY_DEBUG : 0u, IID_PPV_ARGS(&factory))),
          "CreateDXGIFactory2 succeeded");
    ComPtr<ID3D12Device> device;
    for (UINT i = 0; factory; ++i) {
        ComPtr<IDXGIAdapter1> adapter;
        if (factory->EnumAdapters1(i, &adapter) == DXGI_ERROR_NOT_FOUND) break;
        DXGI_ADAPTER_DESC1 ad{};
        adapter->GetDesc1(&ad);
        if (ad.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) continue;
        ComPtr<ID3D12Device> cand;
        if (SUCCEEDED(D3D12CreateDevice(adapter.Get(), D3D_FEATURE_LEVEL_12_0, IID_PPV_ARGS(&cand)))) {
            D3D12_FEATURE_DATA_SHADER_MODEL sm{D3D_SHADER_MODEL_6_6};
            D3D12_FEATURE_DATA_D3D12_OPTIONS1 o1{};
            if (SUCCEEDED(cand->CheckFeatureSupport(D3D12_FEATURE_SHADER_MODEL, &sm, sizeof(sm))) &&
                sm.HighestShaderModel >= D3D_SHADER_MODEL_6_6 &&
                SUCCEEDED(cand->CheckFeatureSupport(D3D12_FEATURE_D3D12_OPTIONS1, &o1, sizeof(o1))) &&
                o1.Int64ShaderOps) {
                device = cand;
                break;
            }
        }
    }
    CHECK(device != nullptr, "Created SM 6.6 + Int64ShaderOps D3D12 device");
    if (!device) { dlls.Unload(); return 1; }
    D3D12_COMMAND_QUEUE_DESC qd{};
    qd.Type = D3D12_COMMAND_LIST_TYPE_DIRECT;
    ComPtr<ID3D12CommandQueue> queue;
    CHECK(SUCCEEDED(device->CreateCommandQueue(&qd, IID_PPV_ARGS(&queue))), "Created DIRECT command queue");
    uint32_t curW = opts.initW ? opts.initW : (isHeadless ? 640u : 1280u);
    uint32_t curH = opts.initH ? opts.initH : (isHeadless ? 360u : 720u);
    bool curSubrectActive = opts.useSubrect;
    WindowState wState{};
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = DemoWndProc;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpszClassName = L"WarpPulseSwapchainDemoClass";
    RegisterClassExW(&wc);
    RECT initRc{0, 0, static_cast<LONG>(curW), static_cast<LONG>(curH)};
    AdjustWindowRectEx(&initRc, WS_OVERLAPPEDWINDOW, FALSE, 0);
    HWND hwnd = CreateWindowExW(
        0, wc.lpszClassName, L"WarpPulse Clean-Room DXGI Swapchain Demo",
        WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT,
        initRc.right - initRc.left, initRc.bottom - initRc.top,
        nullptr, nullptr, wc.hInstance, &wState);
    CHECK(hwnd != nullptr, "Created Win32 window");
    if (!isHeadless && hwnd) ShowWindow(hwnd, SW_SHOW);
    DXGI_SWAP_CHAIN_DESC1 scd{};
    scd.Width = curW;
    scd.Height = curH;
    scd.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    scd.SampleDesc.Count = 1;
    scd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    scd.BufferCount = 2;
    scd.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
    ComPtr<IDXGISwapChain1> sc1;
    ComPtr<IDXGISwapChain3> swapChain;
    const bool scOk = SUCCEEDED(factory->CreateSwapChainForHwnd(queue.Get(), hwnd, &scd, nullptr, nullptr, &sc1)) &&
                      SUCCEEDED(sc1.As(&swapChain));
    CHECK(scOk, "Created flip-model IDXGISwapChain3");
    if (!scOk) {
        DestroyWindow(hwnd);
        UnregisterClassW(wc.lpszClassName, wc.hInstance);
        dlls.Unload();
        return 1;
    }
    ComPtr<ID3D12CommandAllocator> alloc;
    ComPtr<ID3D12GraphicsCommandList> cmd;
    ComPtr<ID3D12Fence> fence;
    UINT64 fenceVal = 0;
    HANDLE fenceEvent = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    CHECK(SUCCEEDED(device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&alloc))) &&
          SUCCEEDED(device->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, alloc.Get(), nullptr, IID_PPV_ARGS(&cmd))) &&
          SUCCEEDED(cmd->Close()) &&
          SUCCEEDED(device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&fence))) &&
          fenceEvent != nullptr,
          "Created command allocator, command list, and fence");
    auto waitCallerFence = [&]() -> bool {
        ++fenceVal;
        if (FAILED(queue->Signal(fence.Get(), fenceVal))) return false;
        if (fence->GetCompletedValue() < fenceVal) {
            if (FAILED(fence->SetEventOnCompletion(fenceVal, fenceEvent))) return false;
            return WaitForSingleObject(fenceEvent, 5000u) == WAIT_OBJECT_0;
        }
        return true;
    };
    CHECK(dlls.fnInitExtD3D12(device.Get(), queue.Get(), WARPPULSE_SHADER_DIR) == 1u,
          "WarpPulse_InitExternalD3D12 succeeded");
    if (opts.useStack) {
        CHECK(dlls.fnPredictInit() == 1u, "WarpPulse_Predict_InitContext succeeded");
        g_stackEvalNative = dlls.fnEvalNat;
    }
    uint64_t dummyHud = 1u, dummyDep = 2u, dummyOut = 3u, dummyUi = 4u, dummyMask = 5u;
    float idMat[16]{}, perspMat[16]{}, prevPerspMat[16]{}, curMat[16]{}, prevMat[16]{}, predMat[16]{};
    SetIdentity(idMat);
    MakePerspective(perspMat, curW, curH);
    std::memcpy(prevPerspMat, perspMat, sizeof(prevPerspMat));
    SetIdentity(curMat);
    SetIdentity(prevMat);
    SetIdentity(predMat);
    SubrectSpec curSr = ComputeSubrect(curW, curH, curSubrectActive);
    DemoParams params;
    ApplySubrectParams(params, curSr, curSubrectActive);
    params.setPtr("HudlessColor", &dummyHud);
    params.setPtr("Depth", &dummyDep);
    params.setPtr("Output", &dummyOut);
    params.setPtr("UIColorAlpha", &dummyUi);
    params.setPtr("NoWarpMask", &dummyMask);
    params.setPtr("WarpPulse.WorldToViewMatrix", curMat);
    params.setPtr("WarpPulse.ViewToClipMatrix", perspMat);
    params.setPtr("WarpPulse.PrevRenderedViewToClipMatrix", prevPerspMat);
    params.setPtr("WarpPulse.PrevRenderedWorldToViewMatrix", idMat);
    params.setI32("WarpPulse.DepthInverted", 1);
    void* handle = nullptr;
    CHECK(dlls.fnCreate(15u, &params, &handle) == 1u && handle != nullptr, "CreateFeature succeeded");
    if (opts.useStack && handle != nullptr) {
        CHECK(dlls.fnLwInit(reinterpret_cast<void*>(dlls.fnPredictShared),
                            reinterpret_cast<void*>(&StackEvalTrampoline),
                            handle) == 1u,
              "WarpPulse_Warp_InitContext succeeded");
    }
    SceneGpuResources scene;
    CHECK(scene.Create(device.Get(), curW, curH), "Created GPU-resident scene textures");
    int32_t  totalStackEvals = 0;
    uint32_t sawPredictHandshake = 0u;
    bool     didResize = false;
    auto doResize = [&](uint32_t nw, uint32_t nh, bool subrectOn) -> bool {
        if (!waitCallerFence()) return false;
        if (opts.useStack) {
            dlls.AccumulateStats(totalStackEvals, sawPredictHandshake);
            dlls.fnLwShut();
        }
        if (handle) { dlls.fnRelease(handle); handle = nullptr; }
        scene.Reset();
        if (FAILED(swapChain->ResizeBuffers(2, nw, nh, DXGI_FORMAT_R8G8B8A8_UNORM, 0))) return false;
        didResize = true;
        curW = nw;
        curH = nh;
        curSubrectActive = subrectOn;
        curSr = ComputeSubrect(curW, curH, curSubrectActive);
        std::memcpy(prevPerspMat, perspMat, sizeof(prevPerspMat));
        MakePerspective(perspMat, curSr.w, curSr.h);
        ApplySubrectParams(params, curSr, curSubrectActive);
        if (!scene.Create(device.Get(), curW, curH)) return false;
        const bool ok = (dlls.fnCreate(15u, &params, &handle) == 1u && handle != nullptr);
        if (ok && opts.useStack) {
            return dlls.fnLwInit(reinterpret_cast<void*>(dlls.fnPredictShared),
                                 reinterpret_cast<void*>(&StackEvalTrampoline),
                                 handle) == 1u;
        }
        return ok;
    };
    const auto tStart = std::chrono::steady_clock::now();
    auto lastHudUpdate = tStart;
    uint32_t framesRendered = 0u;
    bool allFramesOk = true;
    const int resizeAt = (!opts.resizeStress && targetFrames > 1) ? (targetFrames / 2) : -1;
    while (!wState.quit) {
        MSG msg{};
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        if (wState.quit) break;
        if (opts.resizeStress && framesRendered > 0u && (framesRendered % kStressFramesPerStep) == 0u) {
            const uint32_t stepIdx = framesRendered / kStressFramesPerStep;
            const auto& step = kResizeStressSteps[stepIdx];
            const bool rOk = doResize(step.w, step.h, step.useSubrect || opts.useSubrect);
            CHECK(rOk, (std::string("D3D12 resize-stress step -> ") + step.label).c_str());
            if (!rOk) { allFramesOk = false; break; }
            wState.resizePending = false;
        } else if (!opts.resizeStress && isHeadless && static_cast<int>(framesRendered) == resizeAt) {
            const bool rOk = doResize(800u, 450u, opts.useSubrect);
            CHECK(rOk, "Headless mid-run swapchain resize (640x360 -> 800x450) succeeded");
            if (!rOk) { allFramesOk = false; break; }
            wState.resizePending = false;
        } else if (!isHeadless && wState.resizePending) {
            wState.resizePending = false;
            if (!doResize(wState.newW, wState.newH, opts.useSubrect)) {
                allFramesOk = false;
                break;
            }
        }
        const auto tFrameStart = std::chrono::steady_clock::now();
        const FrameCameraChoice cam = PrepareFrameCamera(
            opts, wState, framesRendered, dlls.fnPredictPredict,
            idMat, perspMat, curMat, prevMat, predMat, params);
        if (cam.isRenderedFrame != 0) {
            std::memcpy(prevPerspMat, perspMat, sizeof(prevPerspMat));
        }
        ComPtr<ID3D12Resource> backbuffer;
        if (FAILED(swapChain->GetBuffer(swapChain->GetCurrentBackBufferIndex(), IID_PPV_ARGS(&backbuffer)))) {
            allFramesOk = false;
            break;
        }
        if (FAILED(alloc->Reset()) || FAILED(cmd->Reset(alloc.Get(), nullptr))) {
            allFramesOk = false;
            break;
        }
        scene.FillAndRecordUpload(cmd.Get(), framesRendered);
        warppulse::wrapper::D3D12NativeResourceBindings nr{};
        nr.hudless    = scene.hudless.Get();
        nr.ui         = scene.ui.Get();
        nr.depth      = scene.depth.Get();
        nr.motionVecs = scene.mv.Get();
        nr.noWarpMask = scene.mask.Get();
        nr.output     = scene.uavOut.Get();
        nr.scatterW   = curW;
        nr.scatterH   = curH;
        uint32_t rc = 0u;
        if (opts.useStack && dlls.fnLwEval != nullptr) {
            g_stackEvalParams   = &params;
            g_stackEvalBindings = &nr;
            rc = (dlls.fnLwEval(cmd.Get(), framesRendered + 1u) == 0) ? 1u : 0u;
        } else {
            rc = dlls.fnEvalNat(cmd.Get(), handle, &params, &nr);
        }
        D3D12_RESOURCE_BARRIER toCopy[2]{};
        toCopy[0].Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
        toCopy[0].Transition = {scene.uavOut.Get(), D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES,
                                D3D12_RESOURCE_STATE_UNORDERED_ACCESS, D3D12_RESOURCE_STATE_COPY_SOURCE};
        toCopy[1].Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
        toCopy[1].Transition = {backbuffer.Get(), D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES,
                                D3D12_RESOURCE_STATE_PRESENT, D3D12_RESOURCE_STATE_COPY_DEST};
        cmd->ResourceBarrier(2, toCopy);
        cmd->CopyResource(backbuffer.Get(), scene.uavOut.Get());
        D3D12_RESOURCE_BARRIER afterCopy[2]{};
        afterCopy[0].Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
        afterCopy[0].Transition = {scene.uavOut.Get(), D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES,
                                   D3D12_RESOURCE_STATE_COPY_SOURCE, D3D12_RESOURCE_STATE_UNORDERED_ACCESS};
        afterCopy[1].Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
        afterCopy[1].Transition = {backbuffer.Get(), D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES,
                                   D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_PRESENT};
        cmd->ResourceBarrier(2, afterCopy);
        if (rc != 1u || FAILED(cmd->Close())) {
            allFramesOk = false;
            break;
        }
        ID3D12CommandList* lists[1] = {cmd.Get()};
        queue->ExecuteCommandLists(1, lists);
        if (FAILED(swapChain->Present(0, 0)) || !waitCallerFence()) {
            allFramesOk = false;
            break;
        }
        const auto tFrameEnd = std::chrono::steady_clock::now();
        const double frameMs = std::chrono::duration<double, std::milli>(tFrameEnd - tFrameStart).count();
        telemetry.Record(framesRendered, "D3D12", opts.useStack,
                         curW, curH, curSr, cam.isRenderedFrame,
                         cam.inputYawDeg, cam.predYawDeg, cam.yawDeltaDeg,
                         cam.warpPass, frameMs);
        if (!isHeadless) {
            const double sinceHudMs = std::chrono::duration<double, std::milli>(tFrameEnd - lastHudUpdate).count();
            if (wState.titleDirty || sinceHudMs >= 150.0) {
                UpdateInteractiveTitle(hwnd, modeLabel, wState,
                                       HudSnapshot{frameMs, cam.yawDeltaDeg, cam.warpPass, curW, curH});
                wState.titleDirty = false;
                lastHudUpdate = tFrameEnd;
            }
        }
        ++framesRendered;
        if (isHeadless && static_cast<int>(framesRendered) >= targetFrames) break;
    }
    const double elapsedMs = std::chrono::duration<double, std::milli>(
        std::chrono::steady_clock::now() - tStart).count();
    const double avgMs = (framesRendered > 0u) ? (elapsedMs / framesRendered) : 0.0;
    std::printf("  Rendered %u frames in %.2f ms (avg %.3f ms/frame, final %ux%u)\n",
                framesRendered, elapsedMs, avgMs, curW, curH);
    CHECK(allFramesOk && framesRendered > 0u, "All swapchain frames rendered & presented cleanly");
    telemetry.CloseAndCheck(framesRendered);
    if (opts.useStack) {
        dlls.AccumulateStats(totalStackEvals, sawPredictHandshake);
        CHECK(totalStackEvals == static_cast<int32_t>(framesRendered) && sawPredictHandshake == 1u,
              "3-DLL stack GetStats reported exact evals and active Predict handshake");
    }
    if (handle) CHECK(dlls.fnRelease(handle) == 1u, "ReleaseFeature succeeded");
    CHECK(waitCallerFence(), "Caller-owned D3D12 device/queue remain valid after ReleaseFeature");
    swapChain.Reset();
    sc1.Reset();
    if (opts.useStack) {
        if (dlls.fnLwShut) dlls.fnLwShut();
        if (dlls.fnPredictShut) dlls.fnPredictShut();
    }
    dlls.fnShut();
    if (wantDebug) {
        CHECK(CountDebugErrors(device.Get()) == 0u, "D3D12 debug layer reported 0 errors");
    }
    scene.Reset();
    cmd.Reset();
    alloc.Reset();
    queue.Reset();
    if (wantDebug && didResize) {
        fence.Detach();
    } else {
        fence.Reset();
    }
    if (fenceEvent) { CloseHandle(fenceEvent); fenceEvent = nullptr; }
    device.Reset();
    factory.Reset();
    if (hwnd) {
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, 0);
        DestroyWindow(hwnd);
        hwnd = nullptr;
    }
    UnregisterClassW(wc.lpszClassName, wc.hInstance);
    dlls.Unload();
    std::printf("\n================================================================\n");
    std::printf("%d checks, %d failures\n", g_checks, g_failures);
    if (g_failures == 0) std::printf("ALL TESTS PASSED\n");
    else std::printf("FAILURES PRESENT\n");
    std::printf("================================================================\n");
    std::fflush(stdout);
    return g_failures == 0 ? 0 : 1;
}
}
void PrintDemoUsage(const char* prog) {
    std::printf("Usage: %s [options]\n", prog);
    std::printf("  --help, -h            Show this help and exit (no GPU init)\n");
    std::printf("  --vulkan               Use Vulkan 1.3 WSI swapchain (InitExternalVulkan)\n");
    std::printf("  --d3d11               Use D3D11-on-12 interop + DXGI swapchain (InitExternalD3D11)\n");
    std::printf("  --stack               Drive full 3-DLL WarpLink stack with live Predict prediction\n");
    std::printf("  --headless-frames N   Run N deterministic frames with mid-run resize, then exit\n");
    std::printf("  --frames N            Alias for --headless-frames\n");
    std::printf("  --width W             Initial client width (64..7680, default 640 headless / 1280 interactive)\n");
    std::printf("  --height H            Initial client height (64..7680, default 360 headless / 720 interactive)\n");
    std::printf("  --resize-stress       Run 18-frame rapid resize + aspect-ratio + subrect stress test\n");
    std::printf("  --subrect             Apply non-zero subrect offsets on all frames\n");
    std::printf("  --telemetry           Emit deterministic per-frame CSV telemetry to stdout\n");
    std::printf("  --telemetry-file <p>  Also write CSV telemetry to <p>\n");
    std::printf("  --dist-dir <path>     Override dist\\ directory for 3-DLL loading\n");
}
int main(int argc, char** argv) {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    DemoOptions opts;
    auto needValue = [&](int i, const char* name) -> bool {
        if (i + 1 >= argc) {
            std::fprintf(stderr, "error: %s requires a value\n", name);
            PrintDemoUsage(argv[0]);
            return false;
        }
        return true;
    };
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--help") == 0 || std::strcmp(argv[i], "-h") == 0) {
            PrintDemoUsage(argv[0]);
            return 0;
        } else if (std::strcmp(argv[i], "--vulkan") == 0) {
            opts.useVulkan = true;
            opts.useD3D11 = false;
        } else if (std::strcmp(argv[i], "--d3d11") == 0) {
            opts.useD3D11 = true;
            opts.useVulkan = false;
        } else if (std::strcmp(argv[i], "--stack") == 0) {
            opts.useStack = true;
        } else if (std::strcmp(argv[i], "--resize-stress") == 0) {
            opts.resizeStress = true;
        } else if (std::strcmp(argv[i], "--subrect") == 0) {
            opts.useSubrect = true;
        } else if (std::strcmp(argv[i], "--telemetry") == 0) {
            opts.telemetry = true;
        } else if (std::strcmp(argv[i], "--telemetry-file") == 0) {
            if (!needValue(i, "--telemetry-file")) return 2;
            opts.telemetryFile = argv[++i];
            opts.telemetry = true;
        } else if (std::strcmp(argv[i], "--dist-dir") == 0) {
            if (!needValue(i, "--dist-dir")) return 2;
            opts.distDir = argv[++i];
        } else if (std::strcmp(argv[i], "--headless-frames") == 0 || std::strcmp(argv[i], "--frames") == 0) {
            if (!needValue(i, argv[i])) return 2;
            opts.headlessFrames = std::atoi(argv[++i]);
            if (opts.headlessFrames < 1) opts.headlessFrames = 1;
        } else if (std::strcmp(argv[i], "--width") == 0) {
            if (!needValue(i, "--width")) return 2;
            opts.initW = static_cast<uint32_t>(std::atoi(argv[++i]));
            if (opts.initW < 64u || opts.initW > 7680u) {
                std::fprintf(stderr, "error: --width must be 64..7680 (got %u)\n", opts.initW);
                return 2;
            }
        } else if (std::strcmp(argv[i], "--height") == 0) {
            if (!needValue(i, "--height")) return 2;
            opts.initH = static_cast<uint32_t>(std::atoi(argv[++i]));
            if (opts.initH < 64u || opts.initH > 7680u) {
                std::fprintf(stderr, "error: --height must be 64..7680 (got %u)\n", opts.initH);
                return 2;
            }
        } else {
            std::fprintf(stderr, "error: unknown argument '%s'\n", argv[i]);
            PrintDemoUsage(argv[0]);
            return 2;
        }
    }
    if (opts.useStack) {
        const char* kDlls[3] = {"warppulse.dll", "warppulse_warp_plugin.dll", "warppulse_predict_plugin.dll"};
        for (const char* d : kDlls) {
            const std::filesystem::path p = std::filesystem::path(opts.distDir) / d;
            if (!std::filesystem::is_regular_file(p)) {
                std::fprintf(stderr, "error: --stack requires '%s' in dist dir '%s' (not found)\n", d, opts.distDir.c_str());
                return 1;
            }
        }
    }
    if (opts.useVulkan) {
        return RunVulkanSwapchainDemo(opts);
    }
    if (opts.useD3D11) {
        return RunD3D11SwapchainDemo(opts);
    }
    return RunD3D12SwapchainDemo(opts);
}
