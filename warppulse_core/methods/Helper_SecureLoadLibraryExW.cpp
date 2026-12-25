#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <cctype>
#include <cstdint>
namespace warppulse::wp {
int32_t VerifyFileTrustAndSignature(const wchar_t* filePath,
 uint32_t* outIsTrusted);
HMODULE SecureLoadLibraryExW(const wchar_t* filePath,
 uint32_t flags,
 int32_t requireTrustedCert) {
 SetLastError(0u);
 if (filePath == nullptr) {
 SetLastError(ERROR_BAD_ARGUMENTS);
 return nullptr;
 }
 const wchar_t c0 = filePath[0];
 const bool isRooted = (c0 == L'\\' || c0 == L'/');
 const bool isDriveAbs =
 std::isalpha(static_cast<unsigned char>(c0)) &&
 filePath[1] == L':' &&
 (filePath[2] == L'\\' || filePath[2] == L'/');
 if (!isRooted && !isDriveAbs) {
 SetLastError(ERROR_BAD_ARGUMENTS);
 return nullptr;
 }
 const DWORD attrs = GetFileAttributesW(filePath);
 if (attrs == INVALID_FILE_ATTRIBUTES || (attrs & 0x50u) != 0u) {
 SetLastError(ERROR_MOD_NOT_FOUND);
 return nullptr;
 }
 HANDLE hFile = CreateFileW(filePath, GENERIC_READ, FILE_SHARE_READ,
 nullptr, OPEN_EXISTING, 0u, nullptr);
 if (hFile == INVALID_HANDLE_VALUE) {
 SetLastError(ERROR_SHARING_VIOLATION);
 return nullptr;
 }
 HMODULE loaded = nullptr;
 uint32_t isTrusted = 0u;
 uint32_t* isTrustedPtr = (requireTrustedCert != 0) ? &isTrusted : nullptr;
 if (VerifyFileTrustAndSignature(filePath, isTrustedPtr) != 0) {
 if (requireTrustedCert == 0 || isTrusted != 0u) {
 loaded = LoadLibraryExW(filePath, nullptr, flags & 0xFFFFE8F7u);
 } else {
 SetLastError(static_cast<DWORD>(0x80092009u));
 }
 }
 const DWORD savedErr = GetLastError();
 CloseHandle(hFile);
 SetLastError(savedErr);
 if (loaded == nullptr) {
 return nullptr;
 }
 SetLastError(0u);
 return loaded;
}
}
