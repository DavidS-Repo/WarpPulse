#include "warppulse_interfaces.h"
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <new>
#include <stdexcept>
namespace warppulse::wp {
[[noreturn]] static void StringAssignThrowTooLong() {
 throw std::length_error("string too long");
}
[[noreturn]] static void StringAssignThrowLength() {
 throw std::length_error("warppulse::wp::String_Assign: allocation size overflow");
}
[[noreturn]] static void StringAssignThrowAlloc() {
 throw std::length_error("warppulse::wp::String_Assign: allocation failure");
}
RoleNameSso* String_Assign(RoleNameSso* s, const char* src, uint64_t count) {
 const uint64_t oldCap = s->capacity;
 if (count <= oldCap) {
 char* dst = (0xFull < oldCap) ? *reinterpret_cast<char**>(s->buf) : s->buf;
 s->size = count;
 std::memmove(dst, src, static_cast<size_t>(count));
 dst[count] = '\0';
 return s;
 }
 constexpr uint64_t kMaxStringSize = 0x7FFFFFFFFFFFFFFFull;
 if (kMaxStringSize < count) {
 StringAssignThrowTooLong();
 }
 uint64_t newCap = kMaxStringSize;
 uint64_t allocArg = count | 0xFull;
 char* newBuf = nullptr;
 if (allocArg < 0x8000000000000000ull &&
 oldCap <= kMaxStringSize - (oldCap >> 1)) {
 const uint64_t geometric = (oldCap >> 1) + oldCap;
 newCap = (allocArg < geometric) ? geometric : allocArg;
 const uint64_t allocSize = newCap + 1ull;
 if (0xFFFull < allocSize) {
 allocArg = newCap + 0x28ull;
 if (allocArg <= allocSize) {
 StringAssignThrowLength();
 }
 goto allocate_large;
 }
 newBuf = (allocSize == 0ull)
 ? nullptr
 : static_cast<char*>(operator new(static_cast<size_t>(allocSize)));
 } else {
 allocArg = 0x8000000000000027ull;
 allocate_large:
 void* raw = operator new(static_cast<size_t>(allocArg));
 if (raw == nullptr) {
 StringAssignThrowAlloc();
 }
 newBuf = reinterpret_cast<char*>(
 (reinterpret_cast<uintptr_t>(raw) + 0x27u) & ~static_cast<uintptr_t>(0x1Fu));
 reinterpret_cast<void**>(newBuf)[-1] = raw;
 }
 s->size = count;
 s->capacity = newCap;
 std::memmove(newBuf, src, static_cast<size_t>(count));
 newBuf[count] = '\0';
 if (0xFull < oldCap) {
 void* oldPtr = *reinterpret_cast<void**>(s->buf);
 void* toFree = oldPtr;
 if (0xFFFull < oldCap + 1ull) {
 toFree = *reinterpret_cast<void**>(reinterpret_cast<uintptr_t>(oldPtr) - 8);
 if (0x1Full < (reinterpret_cast<uintptr_t>(oldPtr) - 8 -
 reinterpret_cast<uintptr_t>(toFree))) {
 StringAssignThrowAlloc();
 }
 }
 operator delete(toFree);
 }
 *reinterpret_cast<char**>(s->buf) = newBuf;
 return s;
}
}
