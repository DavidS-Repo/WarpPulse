#include "warppulse_interfaces.h"
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <new>
#include <stdexcept>
namespace warppulse::wp {
[[noreturn]] static void StringConcatThrowLength() {
 throw std::length_error("warppulse::wp::String_Concat: allocation size overflow");
}
[[noreturn]] static void StringConcatThrowAlloc() {
 throw std::length_error("warppulse::wp::String_Concat: allocation failure");
}
RoleNameSso* String_Concat(RoleNameSso* out,
 uint64_t concatTag,
 const RoleNameSso* allocSource,
 const char* leftPtr,
 uint64_t leftSize,
 const char* rightPtr,
 uint64_t rightSize) {
 (void)concatTag;
 (void)allocSource;
 *reinterpret_cast<uint64_t*>(out->buf) = 0;
 out->size = 0;
 out->capacity = 0;
 const uint64_t totalSize = leftSize + rightSize;
 uint64_t newCap = 0xFull;
 char* dst = out->buf;
 if (0xFull < totalSize) {
 newCap = totalSize | 0xFull;
 uint64_t largeBytes = 0;
 if (newCap < 0x8000000000000000ull) {
 if (newCap < 0x16ull) {
 newCap = 0x16ull;
 }
 const uint64_t allocSize = newCap + 1ull;
 if (0xFFFull < allocSize) {
 largeBytes = newCap + 0x28ull;
 if (largeBytes <= allocSize) {
 StringConcatThrowLength();
 }
 goto allocate_large;
 }
 dst = (allocSize == 0ull)
 ? nullptr
 : static_cast<char*>(operator new(static_cast<size_t>(allocSize)));
 } else {
 largeBytes = 0x8000000000000027ull;
 newCap = 0x7FFFFFFFFFFFFFFFull;
 allocate_large:
 void* raw = operator new(static_cast<size_t>(largeBytes));
 if (raw == nullptr) {
 StringConcatThrowAlloc();
 }
 dst = reinterpret_cast<char*>(
 (reinterpret_cast<uintptr_t>(raw) + 0x27u) & ~static_cast<uintptr_t>(0x1Fu));
 reinterpret_cast<void**>(dst)[-1] = raw;
 }
 *reinterpret_cast<char**>(out->buf) = dst;
 }
 out->size = totalSize;
 out->capacity = newCap;
 std::memmove(dst, leftPtr, static_cast<size_t>(leftSize));
 std::memmove(dst + leftSize, rightPtr, static_cast<size_t>(rightSize));
 dst[totalSize] = '\0';
 return out;
}
}
