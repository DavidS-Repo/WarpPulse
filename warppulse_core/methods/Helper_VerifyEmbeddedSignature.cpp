#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <cstdint>
namespace warppulse::wp {
using WinVerifyTrustFn = LONG(WINAPI*)(HWND, GUID*, LPVOID);
using ProvDataFn = void*(WINAPI*)(HANDLE);
using GetSignerFn = void*(WINAPI*)(void*, DWORD, BOOL, DWORD);
using GetCertFn = void*(WINAPI*)(void*, DWORD);
using GetIssuerFn = void*(WINAPI*)(void*, void*, DWORD, DWORD*);
using FreeCertFn = BOOL(WINAPI*)(void*);
extern WinVerifyTrustFn gWinVerifyTrustFn;
extern ProvDataFn gWTHelperProvDataFromStateDataFn;
extern GetSignerFn gWTHelperGetProvSignerFromChainFn;
extern GetCertFn gWTHelperGetProvCertFromChainFn;
extern GetIssuerFn gCertGetIssuerCertFromStoreFn;
extern FreeCertFn gCertFreeCertContextFn;
bool IsTrustedCertificate(const void* certContext);
int32_t IsTrustedRootPublicKey_Opaque(const uint32_t* pubKeyBlob);
int32_t VerifyEmbeddedSignature(void* winTrustData,
 void* hCertStore,
 void* hCryptMsg,
 uint32_t* outIsTrusted) {
 (void)hCryptMsg;
 GUID actionGuid = {0x00AAC56Bu, 0xCD44u, 0x11D0u,
 {0x8Cu, 0xC2u, 0x00u, 0xC0u, 0x4Fu, 0xC2u, 0x95u, 0xEEu}};
 if (winTrustData == nullptr) {
 SetLastError(ERROR_BAD_ARGUMENTS);
 return 0;
 }
 auto* wtdBytes = static_cast<uint8_t*>(winTrustData);
 DWORD err = static_cast<DWORD>(gWinVerifyTrustFn(nullptr, &actionGuid, winTrustData));
 void* issuerCert = nullptr;
 int32_t ok = 0;
 if (err == ERROR_SUCCESS || err == static_cast<DWORD>(0x800B010Au)) {
 HANDLE stateData = *reinterpret_cast<HANDLE*>(wtdBytes + 0x38);
 void* provData = gWTHelperProvDataFromStateDataFn(stateData);
 void* signer = (provData != nullptr)
 ? gWTHelperGetProvSignerFromChainFn(provData, 0u, FALSE, 0u)
 : nullptr;
 void* provCert = (signer != nullptr)
 ? gWTHelperGetProvCertFromChainFn(signer, 0u)
 : nullptr;
 if (provCert == nullptr) {
 err = GetLastError();
 } else {
 void* leafCert = *reinterpret_cast<void**>(static_cast<uint8_t*>(provCert) + 8);
 bool trusted = (err == ERROR_SUCCESS);
 if (!trusted) {
 DWORD flags = 0;
 issuerCert = gCertGetIssuerCertFromStoreFn(hCertStore, leafCert, 0u, &flags);
 if (issuerCert == nullptr) {
 err = GetLastError();
 } else {
 const uint8_t* certInfo = *reinterpret_cast<const uint8_t**>(
 static_cast<uint8_t*>(issuerCert) + 0x18);
 const auto* pubKey = reinterpret_cast<const uint32_t*>(certInfo + 0x78);
 if (IsTrustedRootPublicKey_Opaque(pubKey) != 0) {
 err = ERROR_SUCCESS;
 trusted = true;
 }
 }
 }
 if (trusted) {
 ok = 1;
 if (outIsTrusted != nullptr) {
 *outIsTrusted = IsTrustedCertificate(leafCert) ? 1u : 0u;
 }
 }
 }
 }
 *reinterpret_cast<uint32_t*>(wtdBytes + 0x30) = 2u;
 gWinVerifyTrustFn(nullptr, &actionGuid, winTrustData);
 if (issuerCert != nullptr) {
 gCertFreeCertContextFn(issuerCert);
 }
 SetLastError(err);
 return ok;
}
}
