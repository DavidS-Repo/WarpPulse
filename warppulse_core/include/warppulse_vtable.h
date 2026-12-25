#pragma once
#include <cstdint>
namespace warppulse::wp {
struct WpShaderParameterStructVtable {
 void* slot0_guardStub;
 int32_t (*slot1_populate)(void*);
 void* (*slot2_getPayload)(void* self);
 uint32_t (*slot3_getPayloadSize)(void*);
};
static_assert(sizeof(WpShaderParameterStructVtable) == 32, "4 vtable slots");
inline constexpr uintptr_t kStateVtableRva = 0x67588;
inline constexpr uintptr_t kStateVtableSlot0 = 0u;
inline constexpr uintptr_t kStateVtableSlot1 = 0u;
inline constexpr uintptr_t kStateVtableSlot2 = 0u;
inline constexpr uintptr_t kStateVtableSlot3 = 0u;
inline constexpr uintptr_t kCrtInitArrayRva = 0x65418;
inline constexpr uintptr_t kGuardDispatchPtrRva = 0x653F0;
}
