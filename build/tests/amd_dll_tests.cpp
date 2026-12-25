#include <windows.h>
#include <cstdint>
#include <cstdio>
#include <cstring>
static int failures = 0;
#define CHECK(c) do { if (!(c)) { ++failures; std::printf("FAIL %d %s\n", __LINE__, #c); } } while (0)
int main() {
    HMODULE mod = LoadLibraryA(WARPPULSE_AMD_DLL_PATH);
    CHECK(mod != nullptr);
    if (!mod) return 1;
    auto init = reinterpret_cast<int32_t (*)(const char*)>(GetProcAddress(mod, "WarpPulseAmd_Init"));
    auto arch = reinterpret_cast<const char* (*)()>(GetProcAddress(mod, "WarpPulseAmd_GetArchName"));
    auto wave = reinterpret_cast<uint32_t (*)()>(GetProcAddress(mod, "WarpPulseAmd_GetWaveSize"));
    auto shut = reinterpret_cast<void (*)()>(GetProcAddress(mod, "WarpPulseAmd_Shutdown"));
    CHECK(init && arch && wave && shut);
    CHECK(init(WARPPULSE_SHADER_DIR) == 1);
    std::printf("  AMD arch=%s wave=%u\n", arch(), wave());
    CHECK(std::strcmp(arch(), "Rdna4_Gfx12") == 0);
    CHECK(wave() == 64u);
    shut();
    FreeLibrary(mod);
    std::printf("%d checks, %d failures\n", 7, failures);
    std::printf("%s\n", failures ? "FAILURES PRESENT" : "ALL TESTS PASSED");
    return failures ? 1 : 0;
}
