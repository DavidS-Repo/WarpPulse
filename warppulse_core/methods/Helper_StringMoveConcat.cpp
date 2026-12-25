#include "warppulse_interfaces.h"
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <new>
#include <stdexcept>
namespace warppulse::wp {
[[noreturn]] static void StringMoveConcatThrowTooLong() {
 throw std::length_error("string too long");
}
[[noreturn]] static void StringMoveConcatThrowLength() {
 throw std::length_error("warppulse::wp::StringMoveConcat: allocation size overflow");
}
[[noreturn]] static void StringMoveConcatThrowAlloc() {
 throw std::length_error("warppulse::wp::StringMoveConcat: allocation failure");
}
static char* StringAllocBuffer(uint64_t bytes) {
 if (bytes < 0x1000ull) {
 if (bytes == 0ull) {
 return nullptr;
 }
 return static_cast<char*>(operator new(static_cast<size_t>(bytes)));
 }
 if (bytes + 0x27ull <= bytes) {
 StringMoveConcatThrowLength();
 }
 void* raw = operator new(static_cast<size_t>(bytes + 0x27ull));
 if (raw == nullptr) {
 StringMoveConcatThrowAlloc();
 }
 const uintptr_t aligned =
 (reinterpret_cast<uintptr_t>(raw) + 0x27u) & ~static_cast<uintptr_t>(0x1Fu);
 *reinterpret_cast<void**>(aligned - 8) = raw;
 return reinterpret_cast<char*>(aligned);
}
RoleNameSso* StringMoveConcat(RoleNameSso* out,
 uint64_t concatTag,
 RoleNameSso* lhs,
 RoleNameSso* rhs) {
 (void)concatTag;
 *reinterpret_cast<uint64_t*>(out->buf) = 0;
 out->size = 0;
 out->capacity = 0;
 const uint64_t lhsSize = lhs->size;
 const uint64_t rhsSize = rhs->size;
 const uint64_t totalSize = rhsSize + lhsSize;
 if ((lhs->capacity - lhsSize < rhsSize) || (lhs->capacity < rhs->capacity)) {
 if (rhs->capacity - rhsSize < lhsSize) {
 constexpr uint64_t kMaxStringSize = 0x7FFFFFFFFFFFFFFFull;
 if (kMaxStringSize - lhsSize < rhsSize) {
 StringMoveConcatThrowTooLong();
 }
 const uint64_t masked = totalSize | 0xFull;
 uint64_t newCap = kMaxStringSize;
 if (masked < 0x8000000000000000ull) {
 newCap = (masked < 0x16ull) ? 0x16ull : masked;
 }
 char* dst = StringAllocBuffer(newCap + 1ull);
 *reinterpret_cast<char**>(out->buf) = dst;
 out->size = totalSize;
 out->capacity = newCap;
 const char* lhsPtr = (0xFull < lhs->capacity)
 ? *reinterpret_cast<const char* const*>(lhs->buf)
 : lhs->buf;
 std::memmove(dst, lhsPtr, static_cast<size_t>(lhsSize));
 const char* rhsPtr = (0xFull < rhs->capacity)
 ? *reinterpret_cast<const char* const*>(rhs->buf)
 : rhs->buf;
 std::memmove(dst + lhsSize, rhsPtr, static_cast<size_t>(rhsSize + 1ull));
 } else {
 *out = *rhs;
 rhs->size = 0;
 rhs->buf[0] = '\0';
 rhs->capacity = 0xFull;
 char* dst = *reinterpret_cast<char**>(out->buf);
 std::memmove(dst + lhsSize, dst, static_cast<size_t>(rhsSize + 1ull));
 const char* lhsPtr = (0xFull < lhs->capacity)
 ? *reinterpret_cast<const char* const*>(lhs->buf)
 : lhs->buf;
 std::memmove(dst, lhsPtr, static_cast<size_t>(lhsSize));
 out->size = totalSize;
 }
 } else {
 *out = *lhs;
 lhs->size = 0;
 lhs->capacity = 0xFull;
 lhs->buf[0] = '\0';
 char* dst = (0xFull < out->capacity)
 ? *reinterpret_cast<char**>(out->buf)
 : out->buf;
 const char* rhsPtr = (0xFull < rhs->capacity)
 ? *reinterpret_cast<const char* const*>(rhs->buf)
 : rhs->buf;
 std::memmove(dst + lhsSize, rhsPtr, static_cast<size_t>(rhsSize + 1ull));
 out->size = totalSize;
 }
 return out;
}
}
