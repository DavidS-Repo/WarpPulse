#include <cstdint>
#include <cstring>
#include <stdexcept>
#include "warppulse_interfaces.h"
namespace warppulse::wp {
void String_ClearFree(void* s);
RoleNameSso* String_Assign(RoleNameSso* s, const char* src, uint64_t count);
RoleNameSso* String_Concat(RoleNameSso* out,
 uint64_t concatTag,
 const RoleNameSso* allocSource,
 const char* leftPtr,
 uint64_t leftSize,
 const char* rightPtr,
 uint64_t rightSize);
RoleNameSso* TelemetryPrefix_Extract(const RoleNameSso* srcRecordOrStr,
 RoleNameSso* outStr);
void* TelemetryName_Init(void* outRecord, const RoleNameSso* srcName);
[[noreturn]] static void TelemetryEvalThrowTooLong() {
 throw std::length_error("string too long");
}
void* Telemetry_ReportEvaluate(const void* parentRecord, void* outRecord) {
 static constexpr char kDefaultPrefix[] = "nv.wp.warppulse.";
 static constexpr uint64_t kDefaultPrefixLen = 0x10u;
 static constexpr char kSuffix[] = "resource";
 static constexpr uint64_t kSuffixLen = 8u;
 const auto* parentName = static_cast<const RoleNameSso*>(parentRecord);
 RoleNameSso prefix{};
 TelemetryPrefix_Extract(parentName, &prefix);
 if (prefix.size == 0) {
 String_Assign(&prefix, kDefaultPrefix, kDefaultPrefixLen);
 }
 if (0x7FFFFFFFFFFFFFFFull - prefix.size < kSuffixLen) {
 TelemetryEvalThrowTooLong();
 }
 const char* prefixPtr = prefix.buf;
 if (0xFull < prefix.capacity) {
 std::memcpy(&prefixPtr, prefix.buf, sizeof(prefixPtr));
 }
 RoleNameSso fullStr{};
 String_Concat(&fullStr, 0u, &prefix, prefixPtr, prefix.size,
 kSuffix, kSuffixLen);
 TelemetryName_Init(outRecord, &fullStr);
 String_ClearFree(&fullStr);
 static_cast<uint8_t*>(outRecord)[0x20] =
 static_cast<const uint8_t*>(parentRecord)[0x20];
 String_ClearFree(&prefix);
 return outRecord;
}
}
