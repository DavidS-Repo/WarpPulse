#include "warppulse_interfaces.h"
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <new>
#include <stdexcept>
namespace warppulse::wp {
void String_ClearFree(void* s);
RoleNameSso* StringMoveConcat(RoleNameSso* out,
 uint64_t concatTag,
 RoleNameSso* lhs,
 RoleNameSso* rhs);
RoleNameSso* IntToString(RoleNameSso* outStr, uint32_t value);
[[noreturn]] static void StringFormatThrowTooLong() {
 throw std::length_error("string too long");
}
[[noreturn]] static void StringFormatThrowLength() {
 throw std::length_error("warppulse::wp::String_Format: allocation size overflow");
}
[[noreturn]] static void StringFormatThrowAlloc() {
 throw std::length_error("warppulse::wp::String_Format: allocation failure");
}
static RoleNameSso* StringReallocateGrowAppend(RoleNameSso* s,
 uint64_t growCount,
 uint64_t unusedTag,
 const char* suffix,
 uint64_t suffixLen) {
 (void)unusedTag;
 const uint64_t oldSize = s->size;
 constexpr uint64_t kMaxStringSize = 0x7FFFFFFFFFFFFFFFull;
 if (kMaxStringSize - oldSize < growCount) {
 StringFormatThrowTooLong();
 }
 uint64_t newCap = kMaxStringSize;
 uint64_t allocArg = (oldSize + growCount) | 0xFull;
 const uint64_t oldCap = s->capacity;
 char* newBuf = nullptr;
 if (allocArg < 0x8000000000000000ull &&
 oldCap <= kMaxStringSize - (oldCap >> 1)) {
 const uint64_t geometric = (oldCap >> 1) + oldCap;
 newCap = (allocArg < geometric) ? geometric : allocArg;
 const uint64_t allocSize = newCap + 1ull;
 if (0xFFFull < allocSize) {
 allocArg = newCap + 0x28ull;
 if (allocArg <= allocSize) {
 StringFormatThrowLength();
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
 StringFormatThrowAlloc();
 }
 newBuf = reinterpret_cast<char*>(
 (reinterpret_cast<uintptr_t>(raw) + 0x27u) & ~static_cast<uintptr_t>(0x1Fu));
 reinterpret_cast<void**>(newBuf)[-1] = raw;
 }
 s->size = oldSize + growCount;
 char* suffixDst = newBuf + oldSize;
 s->capacity = newCap;
 if (oldCap < 0x10ull) {
 std::memmove(newBuf, s->buf, static_cast<size_t>(oldSize));
 std::memmove(suffixDst, suffix, static_cast<size_t>(suffixLen));
 suffixDst[suffixLen] = '\0';
 } else {
 char* oldPtr = *reinterpret_cast<char**>(s->buf);
 std::memmove(newBuf, oldPtr, static_cast<size_t>(oldSize));
 std::memmove(suffixDst, suffix, static_cast<size_t>(suffixLen));
 suffixDst[suffixLen] = '\0';
 void* toFree = oldPtr;
 if (0xFFFull < oldCap + 1ull) {
 toFree = *reinterpret_cast<void**>(reinterpret_cast<uintptr_t>(oldPtr) - 8);
 if (0x1Full < (reinterpret_cast<uintptr_t>(oldPtr) - 8 -
 reinterpret_cast<uintptr_t>(toFree))) {
 StringFormatThrowAlloc();
 }
 }
 operator delete(toFree);
 }
 *reinterpret_cast<char**>(s->buf) = newBuf;
 return s;
}
RoleNameSso* String_Format(const uint32_t* versionTriple, RoleNameSso* outStr) {
 static constexpr char kDotLiteral[] = ".";
 RoleNameSso patchStr{};
 RoleNameSso minorStr{};
 RoleNameSso majorStr{};
 RoleNameSso* pPatch = IntToString(&patchStr, versionTriple[2]);
 RoleNameSso* pMinor = IntToString(&minorStr, versionTriple[1]);
 RoleNameSso* pMajor = IntToString(&majorStr, versionTriple[0]);
 {
 const uint64_t sz = pMajor->size;
 if (pMajor->capacity == sz) {
 pMajor = StringReallocateGrowAppend(pMajor, 1, 0, kDotLiteral, 1);
 } else {
 pMajor->size = sz + 1ull;
 char* dst = (0xFull < pMajor->capacity)
 ? *reinterpret_cast<char**>(pMajor->buf)
 : pMajor->buf;
 dst[sz] = '.';
 dst[sz + 1ull] = '\0';
 }
 }
 RoleNameSso majorDot = *pMajor;
 pMajor->size = 0;
 pMajor->capacity = 0xFull;
 pMajor->buf[0] = '\0';
 RoleNameSso majorMinor{};
 StringMoveConcat(&majorMinor, 0, &majorDot, pMinor);
 RoleNameSso* pMajorMinor = &majorMinor;
 {
 const uint64_t sz = majorMinor.size;
 if (majorMinor.capacity == sz) {
 pMajorMinor = StringReallocateGrowAppend(&majorMinor, 1, 0, kDotLiteral, 1);
 } else {
 majorMinor.size = sz + 1ull;
 char* dst = (0xFull < majorMinor.capacity)
 ? *reinterpret_cast<char**>(majorMinor.buf)
 : majorMinor.buf;
 dst[sz] = '.';
 dst[sz + 1ull] = '\0';
 }
 }
 RoleNameSso majorMinorDot = *pMajorMinor;
 pMajorMinor->size = 0;
 pMajorMinor->capacity = 0xFull;
 pMajorMinor->buf[0] = '\0';
 StringMoveConcat(outStr, 0, &majorMinorDot, pPatch);
 String_ClearFree(&majorMinorDot);
 String_ClearFree(&majorMinor);
 String_ClearFree(&majorDot);
 String_ClearFree(&majorStr);
 String_ClearFree(&minorStr);
 String_ClearFree(&patchStr);
 return outStr;
}
}
