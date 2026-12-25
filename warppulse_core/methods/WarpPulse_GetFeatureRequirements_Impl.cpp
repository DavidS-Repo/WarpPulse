#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <cstdint>
#include <cstring>
#include <new>
#include "warppulse_interfaces.h"
#include "warppulse_params.h"
namespace warppulse::wp {
RoleNameSso* String_Format(const uint32_t* versionTriple, RoleNameSso* outStr);
void String_ClearFree(void* s);
HMODULE AdapterEnum_LoadLibrary_Opaque(const wchar_t* name, uint32_t flags);
void AdapterEnum_FreeLibrary_Opaque(HMODULE mod);
int32_t NvApi_EnumPhysicalGPUs_Opaque(void* handles, uint32_t* count);
int32_t NvApi_GetGpuInfo_Opaque(uint64_t handle, void* outInfo);
int32_t NvApi_GetArchInfo_Opaque(uint64_t handle, void* outArch);
int32_t NvApi_GetAdapterLuid_Opaque(uint64_t info, void* outLuid);
namespace req_detail {
struct DxgiAdapterVtable {
 int32_t (*getDesc)(void* adapter, void* outDesc);
};
using RtlGetVersionFn = LONG(WINAPI*)(OSVERSIONINFOEXW*);
}
uint32_t WPWarpPulse_GetFeatureRequirements_Impl(void* adapterOrDevice,
 void* vkInstance,
 void* vkPhysicalDevice,
 const void* featureDiscoveryInfo,
 uint32_t* outSupported) {
 (void)vkInstance;
 (void)vkPhysicalDevice;
 if (outSupported == nullptr || featureDiscoveryInfo == nullptr ||
 *reinterpret_cast<const int32_t*>(
 static_cast<const uint8_t*>(featureDiscoveryInfo) + 4) != 0xF) {
 return static_cast<uint32_t>(WPResult::kResultFail05);
 }
 uint32_t supportFlags = 0u;
 outSupported[1] = 0x160u;
 static constexpr char kMinOsVersion[7] = {'1', '0', '.', '0', '.', '0', '\0'};
 std::memcpy(reinterpret_cast<uint8_t*>(outSupported) + 8,
 kMinOsVersion, sizeof(kMinOsVersion));
 uint64_t targetLuid = 0u;
 if (adapterOrDevice == nullptr) {
 HMODULE vkMod = AdapterEnum_LoadLibrary_Opaque(L"vulkan-1.dll", 2u);
 if (vkMod == nullptr) {
 return 1u;
 }
 FARPROC getProc = GetProcAddress(vkMod, "vkGetInstanceProcAddr");
 AdapterEnum_FreeLibrary_Opaque(vkMod);
 if (getProc == nullptr) {
 return 1u;
 }
 } else {
 uint8_t descBuf[0x130]{};
 auto* vt = *reinterpret_cast<req_detail::DxgiAdapterVtable**>(adapterOrDevice);
 if (vt->getDesc(adapterOrDevice, descBuf) != 0) {
 return 1u;
 }
 std::memcpy(&targetLuid, descBuf + 0x118, sizeof(targetLuid));
 }
 uint64_t gpuHandles[64]{};
 uint32_t gpuCount = 0u;
 if (NvApi_EnumPhysicalGPUs_Opaque(gpuHandles, &gpuCount) != 0 || gpuCount == 0u) {
 return static_cast<uint32_t>(WPResult::kResultFail02);
 }
 const uint32_t targetLo = static_cast<uint32_t>(targetLuid);
 const uint32_t targetHi = static_cast<uint32_t>(targetLuid >> 32);
 for (uint32_t i = 0u; i < gpuCount; ++i) {
 uint64_t gpuInfo = 0u;
 if (NvApi_GetGpuInfo_Opaque(gpuHandles[i], &gpuInfo) != 0) {
 return static_cast<uint32_t>(WPResult::kResultFail02);
 }
 uint8_t luidBuf[0x238]{};
 *reinterpret_cast<uint32_t*>(luidBuf) = 0x10238u;
 uint64_t gpuLuid = 0u;
 *reinterpret_cast<uint64_t**>(luidBuf + 8) = &gpuLuid;
 if (NvApi_GetAdapterLuid_Opaque(gpuInfo, luidBuf) != 0) {
 return static_cast<uint32_t>(WPResult::kResultFail02);
 }
 if (static_cast<uint32_t>(gpuLuid) == targetLo &&
 static_cast<uint32_t>(gpuLuid >> 32) == targetHi) {
 uint32_t archBuf[16]{};
 archBuf[0] = 0x20010u;
 if (NvApi_GetArchInfo_Opaque(gpuHandles[i], archBuf) != 0) {
 return static_cast<uint32_t>(WPResult::kResultFail02);
 }
 if (archBuf[1] < 0x160u) {
 supportFlags = 4u;
 }
 break;
 }
 }
 bool gotKernelVer = false;
 bool gotRtlVer = false;
 uint32_t kVer[3] = {0u, 0u, 0u};
 OSVERSIONINFOEXW rtlVer{};
 char k32Path[272]{};
 HMODULE k32 = GetModuleHandleA("kernel32.dll");
 if (GetModuleFileNameA(k32, k32Path, 0x104u) != 0u) {
 DWORD verHandle = 0u;
 const DWORD verSize = GetFileVersionInfoSizeA(k32Path, &verHandle);
 if (verSize != 0u) {
 void* verBuf = operator new(verSize);
 if (GetFileVersionInfoA(k32Path, verHandle, verSize, verBuf)) {
 void* fixedInfo = nullptr;
 UINT fixedLen = 0u;
 if (VerQueryValueA(verBuf, "\\", &fixedInfo, &fixedLen) &&
 fixedLen != 0u &&
 *static_cast<const uint32_t*>(fixedInfo) == 0xFEEF04BDu) {
 const auto* b = static_cast<const uint8_t*>(fixedInfo);
 kVer[0] = *reinterpret_cast<const uint16_t*>(b + 0x12);
 kVer[1] = *reinterpret_cast<const uint16_t*>(b + 0x10);
 kVer[2] = *reinterpret_cast<const uint16_t*>(b + 0x16);
 gotKernelVer = true;
 }
 }
 operator delete(verBuf);
 }
 }
 HMODULE ntdll = GetModuleHandleW(L"ntdll.dll");
 if (ntdll != nullptr) {
 auto rtlGetVersion = reinterpret_cast<req_detail::RtlGetVersionFn>(
 GetProcAddress(ntdll, "RtlGetVersion"));
 if (rtlGetVersion != nullptr) {
 rtlVer.dwOSVersionInfoSize = sizeof(OSVERSIONINFOEXW);
 if (rtlGetVersion(&rtlVer) == 0) {
 gotRtlVer = true;
 }
 }
 }
 if (!gotRtlVer) {
 }
 if (!gotKernelVer) {
 }
 if (!gotRtlVer && !gotKernelVer) {
 return static_cast<uint32_t>(WPResult::kResultFail02);
 }
 uint32_t effectiveVer[3] = {
 rtlVer.dwMajorVersion,
 rtlVer.dwMinorVersion,
 rtlVer.dwBuildNumber,
 };
 const bool kVerHigher =
 (kVer[0] > rtlVer.dwMajorVersion) ||
 (kVer[0] == rtlVer.dwMajorVersion && kVer[1] > rtlVer.dwMinorVersion) ||
 (kVer[0] == rtlVer.dwMajorVersion && kVer[1] == rtlVer.dwMinorVersion &&
 kVer[2] > rtlVer.dwBuildNumber);
 if (kVerHigher) {
 RoleNameSso fmt{};
 String_Format(kVer, &fmt);
 String_ClearFree(&fmt);
 effectiveVer[0] = kVer[0];
 effectiveVer[1] = kVer[1];
 effectiveVer[2] = kVer[2];
 }
 if (static_cast<int32_t>(effectiveVer[0]) < 10) {
 RoleNameSso fmt{};
 String_Format(effectiveVer, &fmt);
 String_ClearFree(&fmt);
 supportFlags |= 8u;
 }
 *outSupported = supportFlags;
 return 1u;
}
}
