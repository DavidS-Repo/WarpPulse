#include <cstdarg>
#include <cstdint>
namespace warppulse::wp {
void NgxLogEmitV_Opaque(int32_t level, const char* fmt, va_list args);
void NgxLogError_Impl(const char* fmt, ...) {
 va_list args;
 va_start(args, fmt);
 NgxLogEmitV_Opaque(1, fmt, args);
 va_end(args);
}
}
