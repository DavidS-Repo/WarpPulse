#include "warppulse_interfaces.h"
#include <cstdint>
#include <new>
#include <stdexcept>
namespace warppulse::wp {
[[noreturn]] static void StringClearThrowAlloc() {
 throw std::length_error("warppulse::wp::String_ClearFree: invalid aligned allocation");
}
void String_ClearFree(void* s) {
 auto* str = reinterpret_cast<RoleNameSso*>(s);
 if (0xFull < str->capacity) {
 void* ptr = *reinterpret_cast<void**>(str->buf);
 void* toFree = ptr;
 if (0xFFFull < str->capacity + 1ull) {
 toFree = *reinterpret_cast<void**>(reinterpret_cast<uintptr_t>(ptr) - 8);
 if (0x1Full < (reinterpret_cast<uintptr_t>(ptr) - 8 -
 reinterpret_cast<uintptr_t>(toFree))) {
 StringClearThrowAlloc();
 }
 }
 operator delete(toFree);
 }
 str->size = 0;
 str->capacity = 0xFull;
 str->buf[0] = '\0';
}
}
