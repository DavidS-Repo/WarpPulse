#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <cwchar>
namespace warppulse::wp {
bool GetModuleDirAndNameW(const char* addrOrName,
 wchar_t** outDir,
 wchar_t** outFileName) {
 HMODULE mod = nullptr;
 const DWORD flags = (addrOrName == nullptr) ? 2u : 6u;
 if (!GetModuleHandleExA(flags, addrOrName, &mod)) {
 return false;
 }
 wchar_t pathBuf[264]{};
 if (GetModuleFileNameW(mod, pathBuf, 0x104u) == 0u) {
 return false;
 }
 wchar_t* slash = std::wcsrchr(pathBuf, L'\\');
 if (slash == nullptr) {
 *outFileName = _wcsdup(pathBuf);
 *outDir = _wcsdup(L"");
 } else {
 *outFileName = _wcsdup(slash + 1);
 *slash = L'\0';
 *outDir = _wcsdup(pathBuf);
 }
 return true;
}
}
