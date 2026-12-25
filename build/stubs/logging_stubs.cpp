#include "warppulse_interfaces.h"
#include <cstdarg>
#include <cstdio>
namespace warppulse::wp {
void WP_LogError(const char* fmt, ...) {
#ifndef WARPPULSE_STUB_SILENCE
    std::va_list ap;
    va_start(ap, fmt);
    std::vfprintf(stderr, fmt, ap);
    va_end(ap);
    std::fputc('\n', stderr);
#else
    (void)fmt;
#endif
}
void WP_LogWarn(const char* fmt, ...) {
#ifdef WARPPULSE_STUB_LOG_VERBOSE
    std::va_list ap;
    va_start(ap, fmt);
    std::vfprintf(stderr, fmt, ap);
    va_end(ap);
    std::fputc('\n', stderr);
#else
    (void)fmt;
#endif
}
}
