#include <cstdint>
namespace warppulse::wp {
void CFG_guard_stub(void* target);
uint32_t Logger_InitializeImplOpaque(const wchar_t* loggerName,
 const wchar_t* widePath,
 uint32_t level,
 void* callback,
 bool disableOtherSinks,
 uint32_t flags);
uint32_t Logger_Initialize(const wchar_t* loggerName,
 const wchar_t* widePath,
 uint32_t level,
 void* callback,
 bool disableOtherSinks,
 uint32_t flags) {
 CFG_guard_stub(callback);
 return Logger_InitializeImplOpaque(loggerName, widePath, level, callback,
 disableOtherSinks, flags);
}
}
