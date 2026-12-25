#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <cctype>
#include <cstdint>
namespace warppulse::wp {
extern uint32_t gCachedWindowsBuild;
extern HMODULE gAdvapi32Module;
using RegOpenKeyExWFn = LSTATUS(WINAPI*)(HKEY, LPCWSTR, DWORD, REGSAM, PHKEY);
using RegCloseKeyFn = LSTATUS(WINAPI*)(HKEY);
extern RegOpenKeyExWFn gRegOpenKeyExW;
extern RegCloseKeyFn gRegCloseKey;
HMODULE LoadSystemLibraryExW(const wchar_t* libName, uint32_t flags);
uint32_t QueryRegistryValueAllocW(void* hKey,
 const wchar_t* valueName,
 uint32_t* outType,
 void** outData);
bool IsWindowsBuildAtLeast(uint32_t minBuild) {
 if (gCachedWindowsBuild == 0u) {
 ULONGLONG condMask = VerSetConditionMask(0, VER_BUILDNUMBER, VER_GREATER_EQUAL);
 OSVERSIONINFOEXW osvi{};
 osvi.dwBuildNumber = minBuild;
 if (VerifyVersionInfoW(&osvi, VER_BUILDNUMBER, condMask)) {
 return true;
 }
 uint32_t regType = 0;
 void* regData = nullptr;
 DWORD err = 0;
 if (gAdvapi32Module == nullptr) {
 gAdvapi32Module = LoadSystemLibraryExW(L"Advapi32.dll", 0u);
 }
 if (gAdvapi32Module != nullptr && gRegOpenKeyExW == nullptr) {
 gRegOpenKeyExW = reinterpret_cast<RegOpenKeyExWFn>(
 GetProcAddress(gAdvapi32Module, "RegOpenKeyExW"));
 }
 if (gAdvapi32Module != nullptr && gRegCloseKey == nullptr) {
 gRegCloseKey = reinterpret_cast<RegCloseKeyFn>(
 GetProcAddress(gAdvapi32Module, "RegCloseKey"));
 }
 if (gAdvapi32Module == nullptr || gRegOpenKeyExW == nullptr ||
 gRegCloseKey == nullptr) {
 err = GetLastError();
 } else {
 HKEY hKey = nullptr;
 err = static_cast<DWORD>(gRegOpenKeyExW(
 HKEY_LOCAL_MACHINE,
 L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion",
 0u, KEY_QUERY_VALUE, &hKey));
 if (err == ERROR_SUCCESS) {
 err = QueryRegistryValueAllocW(hKey, L"CurrentBuildNumber",
 &regType, &regData);
 gRegCloseKey(hKey);
 }
 }
 if (err == ERROR_SUCCESS && regType == REG_SZ && regData != nullptr) {
 const auto* s = static_cast<const wchar_t*>(regData);
 for (; *s != L'\0'; ++s) {
 if (!std::isdigit(static_cast<unsigned char>(*s))) {
 gCachedWindowsBuild = 0u;
 break;
 }
 gCachedWindowsBuild =
 gCachedWindowsBuild * 10u + static_cast<uint32_t>(*s - L'0');
 }
 }
 LocalFree(regData);
 }
 return minBuild <= gCachedWindowsBuild;
}
}
