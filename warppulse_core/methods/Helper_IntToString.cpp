#include "warppulse_interfaces.h"
#include <cstdint>
namespace warppulse::wp {
RoleNameSso* String_Assign(RoleNameSso* s, const char* src, uint64_t count);
RoleNameSso* IntToString(RoleNameSso* outStr, uint32_t value) {
 char digitBuf[21];
 char* const bufEnd = digitBuf + sizeof(digitBuf);
 char* cursor = bufEnd;
 if (static_cast<int32_t>(value) < 0) {
 uint32_t mag = 0u - value;
 do {
 --cursor;
 *cursor = static_cast<char>('0' + (mag % 10u));
 mag /= 10u;
 } while (mag != 0u);
 --cursor;
 *cursor = '-';
 } else {
 uint32_t mag = value;
 do {
 --cursor;
 *cursor = static_cast<char>('0' + (mag % 10u));
 mag /= 10u;
 } while (mag != 0u);
 }
 *reinterpret_cast<uint64_t*>(outStr->buf) = 0;
 outStr->size = 0;
 outStr->capacity = 0xFull;
 outStr->buf[0] = '\0';
 if (cursor != bufEnd) {
 String_Assign(outStr, cursor, static_cast<uint64_t>(bufEnd - cursor));
 }
 return outStr;
}
}
