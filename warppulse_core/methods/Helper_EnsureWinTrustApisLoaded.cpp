#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <cstdint>
namespace warppulse::wp {
extern HMODULE gCrypt32Module;
extern HMODULE gWintrustModule;
extern FARPROC gCryptMsgClose;
extern FARPROC gCertCloseStore;
extern FARPROC gCertFreeCertificateContext;
extern FARPROC gCertFindCertificateInStore;
extern FARPROC gCryptMsgGetParam;
extern FARPROC gCryptQueryObject;
extern FARPROC gCertGetNameStringA;
extern FARPROC gCryptDecodeObjectEx;
extern FARPROC gCertGetIssuerCertificateFromStore;
extern FARPROC gWinVerifyTrust;
extern FARPROC gWTHelperProvDataFromStateData;
extern FARPROC gWTHelperGetProvSignerFromChain;
extern FARPROC gWTHelperGetProvCertFromChain;
HMODULE LoadSystemLibraryExW(const wchar_t* libName, uint32_t flags);
namespace {
bool ResolveProc(HMODULE mod, FARPROC& slot, const char* name) {
 if (slot == nullptr) {
 slot = GetProcAddress(mod, name);
 }
 return slot != nullptr;
}
}
int32_t EnsureWinTrustApisLoaded() {
 if (gCrypt32Module == nullptr) {
 gCrypt32Module = LoadSystemLibraryExW(L"crypt32.dll", 0u);
 }
 if (gCrypt32Module == nullptr) {
 return 0;
 }
 if (gWintrustModule == nullptr) {
 gWintrustModule = LoadSystemLibraryExW(L"wintrust.dll", 0u);
 }
 if (gWintrustModule == nullptr) {
 return 0;
 }
 if (!ResolveProc(gCrypt32Module, gCertGetNameStringA, "CertGetNameStringA") ||
 !ResolveProc(gCrypt32Module, gCryptDecodeObjectEx, "CryptDecodeObjectEx") ||
 !ResolveProc(gCrypt32Module, gCertFreeCertificateContext, "CertFreeCertificateContext") ||
 !ResolveProc(gCrypt32Module, gCertFindCertificateInStore, "CertFindCertificateInStore") ||
 !ResolveProc(gCrypt32Module, gCertGetIssuerCertificateFromStore, "CertGetIssuerCertificateFromStore") ||
 !ResolveProc(gCrypt32Module, gCryptMsgGetParam, "CryptMsgGetParam") ||
 !ResolveProc(gCrypt32Module, gCryptQueryObject, "CryptQueryObject") ||
 !ResolveProc(gCrypt32Module, gCryptMsgClose, "CryptMsgClose") ||
 !ResolveProc(gCrypt32Module, gCertCloseStore, "CertCloseStore") ||
 !ResolveProc(gWintrustModule, gWinVerifyTrust, "WinVerifyTrust") ||
 !ResolveProc(gWintrustModule, gWTHelperProvDataFromStateData, "WTHelperProvDataFromStateData") ||
 !ResolveProc(gWintrustModule, gWTHelperGetProvCertFromChain, "WTHelperGetProvCertFromChain") ||
 !ResolveProc(gWintrustModule, gWTHelperGetProvSignerFromChain, "WTHelperGetProvSignerFromChain")) {
 return 0;
 }
 return 1;
}
}
