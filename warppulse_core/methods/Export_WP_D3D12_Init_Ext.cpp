#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <intrin.h>
#include <cstdint>
#include "warppulse_params.h"
namespace warppulse::wp {
const wchar_t* strncasecmp_wrapper(const wchar_t* haystack,
 const wchar_t* needle);
uint32_t WP_InitWorker(uint64_t hostParam,
 const wchar_t* wideName,
 int featureParam,
 void* parameterQuery,
 void* appObject,
 uint64_t param6,
 uint64_t param7,
 uint64_t param8,
 uint64_t param9);
uint32_t NVSDK_WP_D3D12_Init_Ext(uint64_t appId,
 const wchar_t* appDataPath,
 void* d3d12Device,
 int32_t sdkVersion,
 void* featureInfo) {
 HMODULE callerMod = nullptr;
 if (!GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
 GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
 static_cast<LPCSTR>(_ReturnAddress()),
 &callerMod)) {
 return static_cast<uint32_t>(WPResult::kResultFail02);
 }
 wchar_t pathBuf[264]{};
 GetModuleFileNameW(callerMod, pathBuf, 0x104u);
 if (strncasecmp_wrapper(pathBuf, L"warppulse.dll") == nullptr) {
 return static_cast<uint32_t>(WPResult::kResultFail02);
 }
 return WP_InitWorker(appId, appDataPath, sdkVersion, featureInfo,
 d3d12Device, 0u, 0u, 0u, 0u);
}
}
