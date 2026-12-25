#include <cstdarg>
#include <cstdint>
namespace warppulse::wp {
extern int32_t gWpLogLevel;
void NgxLogEmitV_Opaque(int32_t level, const char* fmt, va_list args);
void NgxLogWarn_Impl(const char* fmt, ...) {
 if (1 < gWpLogLevel) {
 va_list args;
 va_start(args, fmt);
 NgxLogEmitV_Opaque(2, fmt, args);
 va_end(args);
 }
}
}
