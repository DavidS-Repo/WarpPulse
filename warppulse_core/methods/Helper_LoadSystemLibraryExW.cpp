#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <cstdint>
#include <cstring>
namespace warppulse::wp {
extern uint32_t gCachedSysLoadBuild;
uint32_t PreloadSystemCryptoLibraries(int32_t useExplicitSysDir);
LPWSTR BuildSystem32PathAlloc_Opaque(const wchar_t* name);
HMODULE LoadSystemLibraryExW(const wchar_t* libName, uint32_t flags) {
 if (gCachedSysLoadBuild == 0u) {
 ULONGLONG condMask = VerSetConditionMask(0, VER_BUILDNUMBER, VER_GREATER_EQUAL);
 OSVERSIONINFOEXW osvi{};
 osvi.dwBuildNumber = 0x23F0u;
 gCachedSysLoadBuild = VerifyVersionInfoW(&osvi, VER_BUILDNUMBER, condMask)
 ? 0x23F0u
 : 0x1DB0u;
 }
 const int32_t useExplicit = (gCachedSysLoadBuild < 0x23F0u) ? 1 : 0;
 if (PreloadSystemCryptoLibraries(useExplicit) == 0u) {
 return nullptr;
 }
 LPWSTR heapPath = nullptr;
 DWORD dwFlags = 0;
 if (useExplicit != 0) {
 dwFlags = flags & 0xFFFFE0F7u;
 heapPath = BuildSystem32PathAlloc_Opaque(libName);
 } else {
 dwFlags = (flags & 0xFFFFE8F7u) | 0x800u;
 }
 LPCWSTR target = (heapPath != nullptr) ? heapPath : libName;
 HMODULE mod = LoadLibraryExW(target, nullptr, dwFlags);
 LocalFree(heapPath);
 return mod;
}
}
