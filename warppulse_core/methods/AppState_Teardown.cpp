#include <cstdint>
#include <new>
#include "warppulse_types.h"
namespace warppulse::wp {
uint32_t WPWarpPulse_ShutdownCore(WPWarpPulseCore* core);
void WPWarpPulseCore_dtor(WPWarpPulseCore* core);
int32_t AppState_Teardown(void* appState) {
 int32_t status = 1;
 auto* base = static_cast<uint8_t*>(appState);
 auto** coreSlot = reinterpret_cast<WPWarpPulseCore**>(base + 0x38);
 if (*coreSlot != nullptr) {
 status = static_cast<int32_t>(WPWarpPulse_ShutdownCore(*coreSlot));
 WPWarpPulseCore* core = *coreSlot;
 if (core != nullptr) {
 WPWarpPulseCore_dtor(core);
 operator delete(core);
 }
 *coreSlot = nullptr;
 }
 auto** serviceSlot = reinterpret_cast<void**>(base + 0x68);
 if (*serviceSlot != nullptr) {
 using DeletingDtorFn = void (*)(void* self, int32_t flags);
 auto* vtable = *reinterpret_cast<DeletingDtorFn**>(*serviceSlot);
 vtable[0](*serviceSlot, 1);
 *serviceSlot = nullptr;
 }
 return status;
}
}
