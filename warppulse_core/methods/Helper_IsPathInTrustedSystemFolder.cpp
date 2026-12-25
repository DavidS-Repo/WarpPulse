#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <cstdint>
#include <cstring>
#include <cwchar>
namespace warppulse::wp {
extern uint32_t gWin7CheckCached;
extern OSVERSIONINFOEXW gWin7Osvi;
extern HMODULE gShell32Module;
using SHGetFolderPathWFn = HRESULT(WINAPI*)(HWND, int, HANDLE, DWORD, LPWSTR);
extern SHGetFolderPathWFn gSHGetFolderPathW;
HMODULE LoadSystemLibraryExW(const wchar_t* libName, uint32_t flags);
uint64_t StringCchCatW_Safe(wchar_t* dst, int64_t dstCch, const wchar_t* src);
bool IsPathInTrustedSystemFolder(const wchar_t* filePath) {
 if (gWin7Osvi.dwOSVersionInfoSize == 0u) {
 ULONGLONG mask = VerSetConditionMask(0, VER_MAJORVERSION, VER_GREATER_EQUAL);
 mask = VerSetConditionMask(mask, VER_MINORVERSION, VER_GREATER_EQUAL);
 mask = VerSetConditionMask(mask, VER_SERVICEPACKMAJOR, VER_GREATER_EQUAL);
 gWin7Osvi.dwOSVersionInfoSize = sizeof(OSVERSIONINFOEXW);
 gWin7Osvi.dwMajorVersion = 6u;
 gWin7Osvi.dwMinorVersion = 1u;
 gWin7Osvi.wServicePackMajor = 0u;
 const BOOL isWin7Plus = VerifyVersionInfoW(
 &gWin7Osvi, VER_MAJORVERSION | VER_MINORVERSION | VER_SERVICEPACKMAJOR, mask);
 gWin7CheckCached = isWin7Plus ? 0u : 1u;
 }
 if (gWin7CheckCached != 0u) {
 return true;
 }
 if (filePath == nullptr) {
 return false;
 }
 const DWORD fullLen = GetFullPathNameW(filePath, 0u, nullptr, nullptr);
 if (fullLen == 0u) {
 return false;
 }
 auto* fullBuf = static_cast<wchar_t*>(LocalAlloc(LPTR, static_cast<SIZE_T>(fullLen) * 2u));
 if (fullBuf == nullptr) {
 return false;
 }
 bool matched = false;
 if (GetFullPathNameW(filePath, fullLen, fullBuf, nullptr) < fullLen) {
 static constexpr int kCsidls[3] = {0x24, 0x26, 0x2A};
 for (int i = 0; i < 3; ++i) {
 wchar_t folderBuf[264]{};
 if (gShell32Module == nullptr) {
 gShell32Module = LoadSystemLibraryExW(L"Shell32.dll", 0u);
 if (gShell32Module != nullptr) {
 gSHGetFolderPathW = reinterpret_cast<SHGetFolderPathWFn>(
 GetProcAddress(gShell32Module, "SHGetFolderPathW"));
 }
 }
 if (gSHGetFolderPathW == nullptr) {
 break;
 }
 if (gSHGetFolderPathW(nullptr, kCsidls[i], nullptr, 0u, folderBuf) != S_OK) {
 break;
 }
 const size_t folderLen = std::wcslen(folderBuf);
 const int64_t allocCch = static_cast<int64_t>(folderLen + 2);
 auto* prefixBuf = static_cast<wchar_t*>(
 LocalAlloc(LPTR, static_cast<SIZE_T>(allocCch) * 2u));
 if (prefixBuf == nullptr) {
 break;
 }
 std::memcpy(prefixBuf, folderBuf, folderLen * sizeof(wchar_t));
 prefixBuf[folderLen] = L'\0';
 StringCchCatW_Safe(prefixBuf, allocCch, L"\\");
 StringCchCatW_Safe(prefixBuf, allocCch, L"");
 const size_t prefixLen = std::wcslen(prefixBuf);
 const int cmp = _wcsnicmp(fullBuf, prefixBuf, prefixLen);
 LocalFree(prefixBuf);
 if (cmp == 0) {
 matched = true;
 break;
 }
 }
 }
 LocalFree(fullBuf);
 return matched;
}
}
