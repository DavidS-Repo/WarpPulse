#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <cstring>
namespace warppulse::wp {
using CertGetNameStringAFn = DWORD(WINAPI*)(const void* pCertContext,
 DWORD dwType,
 DWORD dwFlags,
 void* pvTypePara,
 LPSTR pszNameString,
 DWORD cchNameString);
extern CertGetNameStringAFn gCertGetNameStringA;
bool IsTrustedCertificate(const void* certContext) {
 char subjectBuf[256]{};
 if (gCertGetNameStringA != nullptr) {
 gCertGetNameStringA(certContext, 4u, 0u, nullptr, subjectBuf, 256u);
 }
 return _strnicmp(subjectBuf, "WarpPulse Labs ", 7) == 0;
}
}
