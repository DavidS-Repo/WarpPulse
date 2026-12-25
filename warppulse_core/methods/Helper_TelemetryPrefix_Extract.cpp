#include <cstdint>
#include <cstring>
#include "warppulse_interfaces.h"
namespace warppulse::wp {
RoleNameSso* String_Assign(RoleNameSso* s, const char* src, uint64_t count);
namespace {
const char* ActivePtr(const RoleNameSso* s) {
 if (0xFull < s->capacity) {
 const char* p = nullptr;
 std::memcpy(&p, s->buf, sizeof(p));
 return p;
 }
 return s->buf;
}
}
RoleNameSso* TelemetryPrefix_Extract(const RoleNameSso* srcRecordOrStr,
 RoleNameSso* outStr) {
 static constexpr char kTag[] = "warppulse.";
 static constexpr uint64_t kTagLen = 9u;
 const char* srcPtr = ActivePtr(srcRecordOrStr);
 const uint64_t size = srcRecordOrStr->size;
 uint64_t foundPos = ~static_cast<uint64_t>(0);
 if (kTagLen <= size) {
 for (uint64_t i = size - kTagLen;; --i) {
 if (srcPtr[i] == kTag[0] &&
 std::memcmp(srcPtr + i, kTag, kTagLen) == 0) {
 foundPos = i;
 break;
 }
 if (i == 0) {
 break;
 }
 }
 }
 std::memset(outStr, 0, sizeof(*outStr));
 outStr->capacity = 0xFu;
 outStr->buf[0] = '\0';
 if (foundPos != ~static_cast<uint64_t>(0)) {
 uint64_t copyLen = foundPos + kTagLen;
 if (size < copyLen) {
 copyLen = size;
 }
 String_Assign(outStr, srcPtr, copyLen);
 }
 return outStr;
}
}
