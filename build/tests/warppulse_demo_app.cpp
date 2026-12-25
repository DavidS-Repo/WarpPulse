#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#include "warppulse_backend.h"
#include "warppulse_interfaces.h"
#include "warppulse_params.h"
#include "warppulse_warp_ref.h"
namespace {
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
using FnInitWithGpu     = uint32_t (*)(uint32_t, const char*);
using FnCreateFeature   = uint32_t (*)(uint32_t, void*, void**);
using FnEvaluateFeature = uint32_t (*)(void*, const void*, void*, const void*);
using FnReleaseFeature  = uint32_t (*)(const void*);
using FnShutdown        = void (*)(void);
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
bool WritePpm(const std::string& path, const warppulse::warp_ref::Image2D<warppulse::warp_ref::Float4>& img) {
    FILE* f = nullptr;
    if (fopen_s(&f, path.c_str(), "wb") != 0 || !f) return false;
    std::fprintf(f, "P6\n%u %u\n255\n", img.width(), img.height());
    for (uint32_t y = 0; y < img.height(); ++y) {
        for (uint32_t x = 0; x < img.width(); ++x) {
            const auto& p = img.at(x, y);
            const uint8_t rgb[3] = {
                static_cast<uint8_t>(std::clamp(p.r, 0.0f, 1.0f) * 255.0f),
                static_cast<uint8_t>(std::clamp(p.g, 0.0f, 1.0f) * 255.0f),
                static_cast<uint8_t>(std::clamp(p.b, 0.0f, 1.0f) * 255.0f),
            };
            std::fwrite(rgb, 1, 3, f);
        }
    }
    std::fclose(f);
    return true;
}
struct DemoParamEntry {
    std::string key;
    int32_t i32 = 0;
    void* ptr = nullptr;
    int kind = 0;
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
}
int main() {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    std::printf("================================================================\n");
    std::printf("warppulse_demo_app — Release-9 headless visual verification sample\n");
    std::printf("================================================================\n");
    HMODULE mod = LoadLibraryA(WARPPULSE_CLEANROOM_DLL_PATH);
    CHECK(mod != nullptr, "LoadLibraryA(warppulse.dll) succeeded");
    if (!mod) return 1;
    auto fnInitGpu = reinterpret_cast<FnInitWithGpu>(GetProcAddress(mod, "WarpPulse_InitWithGpu"));
    auto fnCreate  = reinterpret_cast<FnCreateFeature>(GetProcAddress(mod, "WarpPulse_CreateFeature"));
    auto fnEval    = reinterpret_cast<FnEvaluateFeature>(GetProcAddress(mod, "WarpPulse_EvaluateFeature"));
    auto fnRelease = reinterpret_cast<FnReleaseFeature>(GetProcAddress(mod, "WarpPulse_ReleaseFeature"));
    auto fnShutdown = reinterpret_cast<FnShutdown>(GetProcAddress(mod, "WarpPulse_Shutdown"));
    CHECK(fnInitGpu && fnCreate && fnEval && fnRelease && fnShutdown, "Resolved C-ABI exports");
    using namespace warppulse::warp_ref;
    using namespace warppulse::wrapper;
    constexpr uint32_t W = 256u, H = 144u;
    Image2D<Float4> hudless(W, H), ui(W, H, Float4{0.0f, 0.0f, 0.0f, 0.0f});
    Image2D<float> depth(W, H, 0.2f);
    Image2D<uint8_t> mask(W, H, 0u);
    for (uint32_t y = 0; y < H; ++y) {
        for (uint32_t x = 0; x < W; ++x) {
            const bool chk = (((x / 16u) + (y / 16u)) & 1u) != 0u;
            hudless.at(x, y) = chk ? Float4{0.2f, 0.25f, 0.35f, 1.0f} : Float4{0.65f, 0.7f, 0.78f, 1.0f};
            if (x >= 96 && x < 160 && y >= 40 && y < 104) {
                hudless.at(x, y) = Float4{0.9f, 0.3f, 0.15f, 1.0f};
                depth.at(x, y) = 0.85f;
            }
            if (x < 48 && y < 24) {
                ui.at(x, y) = Float4{0.1f, 0.9f, 0.2f, 0.5f};
                mask.at(x, y) = 1u;
            }
        }
    }
    CreateDirectoryA(WARPPULSE_DEMO_OUT_DIR, nullptr);
    const std::string demoDir = WARPPULSE_DEMO_OUT_DIR;
    CHECK(WritePpm(demoDir + "/before_hudless.ppm", hudless), "Wrote before_hudless.ppm");
    uint64_t dummyHud = 1u, dummyDepth = 2u, dummyOut = 3u, dummyUi = 4u, dummyMask = 5u;
    float idMat[16]{}, perspMat[16]{}, yaw1[16]{}, yaw6[16]{};
    SetIdentity(idMat);
    MakePerspective(perspMat);
    MakeYaw(0.01745329f, yaw1);
    MakeYaw(0.10471975f, yaw6);
    DemoParams params;
    params.setI32("WarpPulse.Output.Width", static_cast<int32_t>(W));
    params.setI32("WarpPulse.Output.Height", static_cast<int32_t>(H));
    params.setPtr("HudlessColor", &dummyHud);
    params.setPtr("Depth", &dummyDepth);
    params.setPtr("Output", &dummyOut);
    params.setPtr("UIColorAlpha", &dummyUi);
    params.setPtr("NoWarpMask", &dummyMask);
    params.setPtr("WarpPulse.ViewToClipMatrix", perspMat);
    params.setPtr("WarpPulse.PrevRenderedViewToClipMatrix", perspMat);
    params.setPtr("WarpPulse.PrevRenderedWorldToViewMatrix", idMat);
    params.setI32("WarpPulse.DepthInverted", 1);
    Image2D<Float4> outD3d01(W, H), outVk01(W, H), outD3d3(W, H);
    auto runBackend = [&](uint32_t devType, Image2D<Float4>& out01, Image2D<Float4>* out3) {
        CHECK(fnInitGpu(devType, WARPPULSE_SHADER_DIR) == 1u,
              devType == 0u ? "Demo InitWithGpu(D3D12) == 1" : "Demo InitWithGpu(Vulkan) == 1");
        void* handle = nullptr;
        CHECK(fnCreate(15u, &params, &handle) == 1u && handle != nullptr, "Demo CreateFeature == 1");
        WarpPulseResourceBindings r01{nullptr, &hudless, &ui, &depth, &mask, nullptr, &out01};
        params.setPtr("WarpPulse.WorldToViewMatrix", yaw6);
        params.setI32("WarpPulse.IsRenderedFrame", 0);
        CHECK(fnEval(nullptr, handle, &params, &r01) == 1u, "Demo Pass 0+1 (6 deg) == 1");
        if (out3) {
            WarpPulseResourceBindings r3{nullptr, &hudless, &ui, &depth, &mask, nullptr, out3};
            params.setPtr("WarpPulse.WorldToViewMatrix", yaw1);
            CHECK(fnEval(nullptr, handle, &params, &r3) == 1u, "Demo Pass 3 (1 deg) == 1");
        }
        CHECK(fnRelease(handle) == 1u, "Demo ReleaseFeature == 1");
        fnShutdown();
    };
    runBackend(0u, outD3d01, &outD3d3);
    runBackend(2u, outVk01, nullptr);
    bool parityOk = true;
    for (uint32_t y = 0; y < H && parityOk; ++y) {
        for (uint32_t x = 0; x < W; ++x) {
            const auto& a = outD3d01.at(x, y);
            const auto& b = outVk01.at(x, y);
            if (!std::isfinite(a.r) || !std::isfinite(b.r) ||
                std::fabs(a.r - b.r) > 1e-4f || std::fabs(a.g - b.g) > 1e-4f ||
                std::fabs(a.b - b.b) > 1e-4f || std::fabs(a.a - b.a) > 1e-4f) {
                parityOk = false;
                break;
            }
        }
    }
    CHECK(parityOk, "Demo D3D12 == Vulkan 1.3 (eps=1e-4) on 256x144 Pass 0+1");
    CHECK(WritePpm(demoDir + "/after_d3d12_pass01.ppm", outD3d01), "Wrote after_d3d12_pass01.ppm");
    CHECK(WritePpm(demoDir + "/after_vulkan_pass01.ppm", outVk01), "Wrote after_vulkan_pass01.ppm");
    CHECK(WritePpm(demoDir + "/after_d3d12_pass3.ppm", outD3d3), "Wrote after_d3d12_pass3.ppm");
    Image2D<Float2> mv(W, H, Float2{0.0f, 0.0f});
    for (uint32_t y = 40; y < 104; ++y) {
        for (uint32_t x = 96; x < 160; ++x) {
            mv.at(x, y) = Float2{8.0f, -4.0f};
        }
    }
    Image2D<Float4> outD3dMv(W, H), outVkMv(W, H);
    auto runMv = [&](uint32_t devType, Image2D<Float4>& outMv) {
        CHECK(fnInitGpu(devType, WARPPULSE_SHADER_DIR) == 1u,
              devType == 0u ? "Demo MV InitWithGpu(D3D12) == 1" : "Demo MV InitWithGpu(Vulkan) == 1");
        void* handle = nullptr;
        CHECK(fnCreate(15u, &params, &handle) == 1u && handle != nullptr, "Demo MV CreateFeature == 1");
        WarpPulseResourceBindings rMv{nullptr, &hudless, &ui, &depth, &mask, nullptr, &outMv, &mv, nullptr};
        params.setPtr("WarpPulse.WorldToViewMatrix", yaw6);
        params.setI32("WarpPulse.IsRenderedFrame", 0);
        CHECK(fnEval(nullptr, handle, &params, &rMv) == 1u, "Demo MV Pass 0+1 (6 deg) == 1");
        if (devType == 0u) {
            const float sweepDeg[4] = {2.0f, 4.0f, 6.0f, 8.0f};
            for (int f = 0; f < 4; ++f) {
                float ym[16]{};
                MakeYaw(sweepDeg[f] * 0.01745329f, ym);
                params.setPtr("WarpPulse.WorldToViewMatrix", ym);
                Image2D<Float4> outSw(W, H);
                WarpPulseResourceBindings rSw{nullptr, &hudless, &ui, &depth, &mask, nullptr, &outSw, &mv, nullptr};
                CHECK(fnEval(nullptr, handle, &params, &rSw) == 1u, "Demo yaw sweep eval == 1");
                char name[64]{};
                std::snprintf(name, sizeof(name), "/sweep_f%d.ppm", f);
                CHECK(WritePpm(demoDir + name, outSw), "Wrote sweep frame PPM");
            }
        }
        CHECK(fnRelease(handle) == 1u, "Demo MV ReleaseFeature == 1");
        fnShutdown();
    };
    runMv(0u, outD3dMv);
    runMv(2u, outVkMv);
    bool mvParityOk = true, mvChanged = false;
    for (uint32_t y = 0; y < H && mvParityOk; ++y) {
        for (uint32_t x = 0; x < W; ++x) {
            const auto& a = outD3dMv.at(x, y);
            const auto& b = outVkMv.at(x, y);
            const auto& s = outD3d01.at(x, y);
            if (std::fabs(a.r - s.r) > 1e-4f || std::fabs(a.g - s.g) > 1e-4f) mvChanged = true;
            if (!std::isfinite(a.r) || !std::isfinite(b.r) ||
                std::fabs(a.r - b.r) > 1e-4f || std::fabs(a.g - b.g) > 1e-4f ||
                std::fabs(a.b - b.b) > 1e-4f || std::fabs(a.a - b.a) > 1e-4f) {
                mvParityOk = false;
                break;
            }
        }
    }
    CHECK(mvChanged, "Demo MotionVectors visibly alter Pass 0+1 output");
    CHECK(mvParityOk, "Demo MV D3D12 == Vulkan 1.3 (eps=1e-4)");
    CHECK(WritePpm(demoDir + "/after_d3d12_mv_pass01.ppm", outD3dMv), "Wrote after_d3d12_mv_pass01.ppm");
    CHECK(WritePpm(demoDir + "/after_vulkan_mv_pass01.ppm", outVkMv), "Wrote after_vulkan_mv_pass01.ppm");
    CHECK(FreeLibrary(mod) != 0, "FreeLibrary succeeded");
    std::printf("\n================================================================\n");
    std::printf("%d checks, %d failures\n", g_checks, g_failures);
    std::printf("%s\n", g_failures == 0 ? "ALL TESTS PASSED" : "FAILURES PRESENT");
    std::printf("================================================================\n");
    return g_failures == 0 ? 0 : 1;
}
