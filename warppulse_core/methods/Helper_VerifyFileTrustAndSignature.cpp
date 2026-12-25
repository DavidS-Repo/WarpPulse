#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <cstdint>
namespace warppulse::wp {
extern HMODULE gAdvapi32Module;
using OpenSCManagerWFn = SC_HANDLE(WINAPI*)(LPCWSTR, LPCWSTR, DWORD);
using OpenServiceWFn = SC_HANDLE(WINAPI*)(SC_HANDLE, LPCWSTR, DWORD);
using QueryServiceStatusFn = BOOL(WINAPI*)(SC_HANDLE, LPSERVICE_STATUS);
using CloseServiceHandleFn = BOOL(WINAPI*)(SC_HANDLE);
using CryptQueryObjectFn = BOOL(WINAPI*)(DWORD, const void*, DWORD, DWORD, DWORD,
 DWORD*, DWORD*, DWORD*, void**, void**, const void**);
using CertCloseStoreFn = BOOL(WINAPI*)(void*, DWORD);
using CryptMsgCloseFn = BOOL(WINAPI*)(void*);
extern OpenSCManagerWFn gOpenSCManagerWFn;
extern OpenServiceWFn gOpenServiceWFn;
extern QueryServiceStatusFn gQueryServiceStatusFn;
extern CloseServiceHandleFn gCloseServiceHandleFn;
extern CryptQueryObjectFn gCryptQueryObjectFn;
extern CertCloseStoreFn gCertCloseStoreFn;
extern CryptMsgCloseFn gCryptMsgCloseFn;
HMODULE LoadSystemLibraryExW(const wchar_t* libName, uint32_t flags);
int32_t EnsureWinTrustApisLoaded();
bool IsWindowsBuildAtLeast(uint32_t minBuild);
bool IsPathInTrustedSystemFolder(const wchar_t* filePath);
int32_t VerifyEmbeddedSignature(void* winTrustData,
 void* hCertStore,
 void* hCryptMsg,
 uint32_t* outIsTrusted);
namespace {
struct WintrustFileInfoLayout {
 uint32_t cbStruct;
 uint32_t pad04;
 LPCWSTR pcwszFilePath;
 HANDLE hFile;
 void* pgKnownSubject;
};
struct WintrustSignatureSettingsLayout {
 uint32_t cbStruct;
 uint32_t dwIndex;
 uint32_t dwFlags;
 uint32_t cSecondarySigs;
 uint32_t dwVerifiedSigIndex;
 uint32_t pad14;
 void* pCryptoPolicy;
};
struct WintrustDataLayout {
 uint32_t cbStruct;
 uint32_t pad04;
 void* pPolicyCallbackData;
 void* pSIPClientData;
 uint32_t dwUIChoice;
 uint32_t fdwRevocationChecks;
 uint32_t dwUnionChoice;
 uint32_t pad1C;
 void* pFile;
 uint32_t dwStateAction;
 uint32_t pad2C;
 HANDLE hWVTStateData;
 LPCWSTR pwszURLReference;
 uint32_t dwProvFlags;
 uint32_t dwUIContext;
 void* pSignatureSettings;
};
}
int32_t VerifyFileTrustAndSignature(const wchar_t* filePath,
 uint32_t* outIsTrusted) {
 DWORD err = 0;
 int32_t result = 0;
 void* hCertStore = nullptr;
 void* hCryptMsg = nullptr;
 const DWORD attrs = GetFileAttributesW(filePath);
 if (attrs == INVALID_FILE_ATTRIBUTES || (attrs & 0x50u) != 0u) {
 err = ERROR_FILE_NOT_FOUND;
 goto cleanup;
 }
 if (EnsureWinTrustApisLoaded() != 1) {
 err = ERROR_MOD_NOT_FOUND;
 goto cleanup;
 }
 if (!IsWindowsBuildAtLeast(0x23F0u) && IsPathInTrustedSystemFolder(filePath)) {
 if (gAdvapi32Module == nullptr) {
 gAdvapi32Module = LoadSystemLibraryExW(L"Advapi32.dll", 0u);
 }
 bool cryptSvcRunning = false;
 if (gAdvapi32Module != nullptr &&
 gOpenSCManagerWFn != nullptr &&
 gOpenServiceWFn != nullptr &&
 gQueryServiceStatusFn != nullptr &&
 gCloseServiceHandleFn != nullptr) {
 SC_HANDLE scm = gOpenSCManagerWFn(nullptr, nullptr, GENERIC_READ);
 if (scm != nullptr) {
 SC_HANDLE svc = gOpenServiceWFn(scm, L"CryptSvc", SERVICE_QUERY_STATUS);
 if (svc != nullptr) {
 SERVICE_STATUS status{};
 if (gQueryServiceStatusFn(svc, &status)) {
 const DWORD s = status.dwCurrentState;
 cryptSvcRunning = (s == 4u || s == 5u || s == 6u || s == 7u);
 }
 gCloseServiceHandleFn(svc);
 }
 gCloseServiceHandleFn(scm);
 }
 if (!cryptSvcRunning) {
 result = 1;
 goto cleanup;
 }
 } else {
 result = 1;
 goto cleanup;
 }
 }
 {
 DWORD encoding = 0;
 DWORD contentType = 0;
 DWORD formatType = 0;
 if (!gCryptQueryObjectFn(1u, filePath, 0x400u, 0u, 0u,
 &encoding, &contentType, &formatType,
 &hCertStore, &hCryptMsg, nullptr)) {
 err = GetLastError();
 result = 0;
 goto cleanup;
 }
 WintrustFileInfoLayout fileInfo{};
 fileInfo.cbStruct = 0x20u;
 fileInfo.pcwszFilePath = filePath;
 WintrustDataLayout wtd{};
 wtd.cbStruct = 0x58u;
 wtd.dwUIChoice = 2u;
 wtd.dwUnionChoice = 1u;
 wtd.pFile = &fileInfo;
 wtd.dwStateAction = 1u;
 wtd.dwProvFlags = 0x1000u;
 if (!IsWindowsBuildAtLeast(0x23F0u)) {
 result = VerifyEmbeddedSignature(&wtd, hCertStore, hCryptMsg, outIsTrusted);
 if (result == 0) {
 err = GetLastError();
 }
 } else {
 WintrustSignatureSettingsLayout sigSettings{};
 sigSettings.cbStruct = 0x20u;
 sigSettings.dwFlags = 3u;
 wtd.pSignatureSettings = &sigSettings;
 result = VerifyEmbeddedSignature(&wtd, hCertStore, hCryptMsg, outIsTrusted);
 if (result == 0) {
 err = GetLastError();
 for (uint32_t idx = 1u; idx <= sigSettings.cSecondarySigs; ++idx) {
 wtd.dwStateAction = 1u;
 wtd.hWVTStateData = nullptr;
 sigSettings.dwIndex = idx;
 result = VerifyEmbeddedSignature(&wtd, hCertStore, hCryptMsg, outIsTrusted);
 if (result != 0) {
 break;
 }
 err = GetLastError();
 }
 }
 }
 }
cleanup:
 if (hCertStore != nullptr) {
 gCertCloseStoreFn(hCertStore, 0u);
 }
 if (hCryptMsg != nullptr) {
 gCryptMsgCloseFn(hCryptMsg);
 }
 if (result != 0) {
 err = 0u;
 }
 SetLastError(err);
 return result;
}
}
