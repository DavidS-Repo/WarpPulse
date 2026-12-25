#include <cstdint>
#include <cstring>
#include <stdexcept>
#include "warppulse_interfaces.h"
namespace warppulse::wp {
void String_ClearFree(void* s);
RoleNameSso* String_Concat(RoleNameSso* out,
 uint64_t concatTag,
 const RoleNameSso* allocSource,
 const char* leftPtr,
 uint64_t leftSize,
 const char* rightPtr,
 uint64_t rightSize);
void* TelemetryName_Init(void* outRecord, const RoleNameSso* srcName);
[[noreturn]] static void TelemetryReportThrowTooLong() {
 throw std::length_error("string too long");
}
void* Telemetry_ReportEvent(uint64_t unused1,
 void* outRecord,
 uint64_t unused3,
 const RoleNameSso* eventSuffix) {
 (void)unused1;
 (void)unused3;
 static constexpr char kPrefix[] = "nv.wp.warppulse.";
 static constexpr uint64_t kPrefixLen = 0x10u;
 if (0x7FFFFFFFFFFFFFFFull - eventSuffix->size < kPrefixLen) {
 TelemetryReportThrowTooLong();
 }
 const char* suffixPtr = eventSuffix->buf;
 if (0xFull < eventSuffix->capacity) {
 std::memcpy(&suffixPtr, eventSuffix->buf, sizeof(suffixPtr));
 }
 RoleNameSso temp{};
 String_Concat(&temp, 0u, eventSuffix, kPrefix, kPrefixLen,
 suffixPtr, eventSuffix->size);
 TelemetryName_Init(outRecord, &temp);
 String_ClearFree(&temp);
 return outRecord;
}
}
