#include <cstdint>
#include "warppulse_interfaces.h"
namespace warppulse::wp {
uint32_t Logger_Initialize(const wchar_t* loggerName,
 const wchar_t* widePath,
 uint32_t level,
 void* callback,
 bool disableOtherSinks,
 uint32_t flags);
uint32_t WPWarpPulse_InitLogging(const wchar_t* wideName, void* parameterQuery) {
 if (parameterQuery == nullptr) {
 return Logger_Initialize(L"warppulse", wideName, 0u, nullptr, false, 0x7FFEu);
 }
 auto* params = static_cast<WPParameter*>(parameterQuery);
 uint32_t minLevel = 0;
 if (params->GetByName("Minimum.Logging.Level", &minLevel) != 1) {
 minLevel = 0;
 }
 void* logCallback = nullptr;
 if (params->GetByName("Log.Callback", &logCallback) != 1) {
 logCallback = nullptr;
 }
 int32_t disableOtherSinks = 0;
 if (params->GetByName("Disable.Other.Logging.Sinks", &disableOtherSinks) != 1) {
 disableOtherSinks = 0;
 }
 return Logger_Initialize(L"warppulse", wideName, minLevel, logCallback,
 disableOtherSinks != 0, 0xFu);
}
}
