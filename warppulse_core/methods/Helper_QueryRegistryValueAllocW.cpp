#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <cstdint>
namespace warppulse::wp {
extern HMODULE gAdvapi32Module;
using RegQueryValueExWFn = LSTATUS(WINAPI*)(HKEY hKey,
 LPCWSTR lpValueName,
 LPDWORD lpReserved,
 LPDWORD lpType,
 LPBYTE lpData,
 LPDWORD lpcbData);
extern RegQueryValueExWFn gRegQueryValueExW;
HMODULE LoadSystemLibraryExW(const wchar_t* libName, uint32_t flags);
uint32_t QueryRegistryValueAllocW(void* hKey,
 const wchar_t* valueName,
 uint32_t* outType,
 void** outData) {
 if (gAdvapi32Module == nullptr) {
 gAdvapi32Module = LoadSystemLibraryExW(L"Advapi32.dll", 0u);
 }
 if (gAdvapi32Module != nullptr && gRegQueryValueExW == nullptr) {
 gRegQueryValueExW = reinterpret_cast<RegQueryValueExWFn>(
 GetProcAddress(gAdvapi32Module, "RegQueryValueExW"));
 }
 if (gAdvapi32Module != nullptr && gRegQueryValueExW != nullptr) {
 DWORD type = 0;
 DWORD size = 0;
 LSTATUS st = gRegQueryValueExW(static_cast<HKEY>(hKey), valueName,
 nullptr, &type, nullptr, &size);
 if (st != ERROR_SUCCESS) {
 return static_cast<uint32_t>(st);
 }
 if (size == 0u) {
 return ERROR_SUCCESS;
 }
 DWORD pad = 0u;
 if (type == REG_SZ || type == REG_EXPAND_SZ) {
 pad = 2u;
 } else if (type == REG_MULTI_SZ) {
 pad = 4u;
 }
 HLOCAL buf = LocalAlloc(LPTR, static_cast<SIZE_T>(size + pad));
 *outData = buf;
 if (buf != nullptr) {
 DWORD outTypeLocal = 0;
 st = gRegQueryValueExW(static_cast<HKEY>(hKey), valueName, nullptr,
 &outTypeLocal, static_cast<LPBYTE>(buf), &size);
 if (outType != nullptr) {
 *outType = static_cast<uint32_t>(outTypeLocal);
 }
 if (st != ERROR_SUCCESS) {
 LocalFree(buf);
 *outData = nullptr;
 }
 return static_cast<uint32_t>(st);
 }
 }
 return static_cast<uint32_t>(GetLastError());
}
}
