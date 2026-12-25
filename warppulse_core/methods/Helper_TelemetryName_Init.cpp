#include <cstdint>
#include <cstring>
#include "warppulse_interfaces.h"
namespace warppulse::wp {
RoleNameSso* String_Assign(RoleNameSso* s, const char* src, uint64_t count);
namespace {
struct TelemetryEventRecord {
 RoleNameSso name;
 uint8_t flag20;
 uint8_t hasCustomName;
 uint8_t pad22[6];
};
const char* ActivePtr(const RoleNameSso* s) {
 if (0xFull < s->capacity) {
 const char* p = nullptr;
 std::memcpy(&p, s->buf, sizeof(p));
 return p;
 }
 return s->buf;
}
}
void* TelemetryName_Init(void* outRecord, const RoleNameSso* srcName) {
 auto* rec = static_cast<TelemetryEventRecord*>(outRecord);
 std::memset(&rec->name, 0, sizeof(rec->name));
 rec->name.capacity = 0xFu;
 if (srcName->size == 0) {
 String_Assign(&rec->name, "<unnamed>", 9u);
 } else {
 String_Assign(&rec->name, ActivePtr(srcName), srcName->size);
 }
 rec->flag20 = 0;
 rec->hasCustomName = (srcName->size != 0) ? 1u : 0u;
 return outRecord;
}
}
