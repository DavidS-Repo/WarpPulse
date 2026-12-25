#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <cstdint>
#include <cstring>
#include <cwchar>
namespace warppulse::wp {
extern uint32_t gSystemCryptoPreloaded;
extern HMODULE gCrypt32Module;
extern HMODULE gCryptBaseModule;
extern HMODULE gCryptNetModule;
extern HMODULE gMsAsn1Module;
extern HMODULE gDrvStoreModule;
extern HMODULE gDevObjModule;
extern HMODULE gWldpModule;
namespace {
LPWSTR AllocSystemDllPath(const wchar_t* dllName) {
 UINT sysLen = GetSystemDirectoryW(nullptr, 0);
 const size_t nameLen = std::wcslen(dllName);
 const size_t allocBytes = (static_cast<size_t>(sysLen) + 1 + nameLen + 1) * sizeof(wchar_t);
 auto* buf = static_cast<LPWSTR>(LocalAlloc(LPTR, allocBytes));
 if (buf == nullptr) {
 return nullptr;
 }
 sysLen = GetSystemDirectoryW(buf, sysLen);
 if (sysLen > 0 && buf[sysLen - 1] != L'\\') {
 buf[sysLen++] = L'\\';
 }
 std::memcpy(buf + sysLen, dllName, nameLen * sizeof(wchar_t));
 buf[sysLen + nameLen] = L'\0';
 return buf;
}
bool PreloadOne(HMODULE& slot, const wchar_t* name, int32_t useExplicitSysDir, DWORD flags) {
 LPWSTR heapPath = nullptr;
 LPCWSTR target = name;
 if (useExplicitSysDir != 0) {
 heapPath = AllocSystemDllPath(name);
 target = heapPath;
 }
 slot = LoadLibraryExW(target, nullptr, flags);
 if (useExplicitSysDir != 0) {
 LocalFree(heapPath);
 }
 return (slot != nullptr) || (GetLastError() == ERROR_MOD_NOT_FOUND);
}
}
uint32_t PreloadSystemCryptoLibraries(int32_t useExplicitSysDir) {
 char exePath[272]{};
 DWORD len = GetModuleFileNameA(nullptr, exePath, 0x104u);
 if (len > 9u) {
 DWORD pos = len;
 while (pos != 0 && exePath[pos] != '\\') {
 --pos;
 }
 if (std::strncmp(exePath + pos, "\\mfpmp.exe", 7) == 0) {
 return gSystemCryptoPreloaded;
 }
 }
 if (gMsAsn1Module == nullptr && gCrypt32Module == nullptr &&
 gCryptBaseModule == nullptr && gDrvStoreModule == nullptr &&
 gDevObjModule == nullptr && gWldpModule == nullptr) {
 const DWORD flags = (useExplicitSysDir != 0) ? 0u : 0x800u;
 gSystemCryptoPreloaded = 0u;
 if (PreloadOne(gMsAsn1Module, L"msasn1.dll", useExplicitSysDir, flags) &&
 PreloadOne(gCryptNetModule, L"cryptnet.dll", useExplicitSysDir, flags) &&
 PreloadOne(gDrvStoreModule, L"drvstore.dll", useExplicitSysDir, flags) &&
 PreloadOne(gDevObjModule, L"devobj.dll", useExplicitSysDir, flags) &&
 PreloadOne(gWldpModule, L"wldp.dll", useExplicitSysDir, flags) &&
 PreloadOne(gCryptBaseModule, L"cryptbase.dll", useExplicitSysDir, flags)) {
 gSystemCryptoPreloaded = 1u;
 }
 }
 return gSystemCryptoPreloaded;
}
}
