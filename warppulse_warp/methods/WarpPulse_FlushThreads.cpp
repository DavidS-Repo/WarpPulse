#include "warppulse_warp_stubs.h"
namespace sl::warppulse {
namespace {
constexpr const char kSourceFile[] =
 "C:\\JF141tB-J\\0\\warplink\\sdk\\source\\plugins\\wp.warppulse\\warppulseEntry.cpp";
constexpr const char kFuncName[] = "flushThreads";
}
void FlushThreads(WarpPulseContext* ctx) {
 if (ctx->evalThread != nullptr) {
 if (WorkerThread_Flush(ctx->evalThread)) {
 SlLogEmit(ConsoleForeground::eYellow, kSourceFile, 0x199u, kFuncName,
 LogType::eWarn, 0u,
 "WarpPulse evaluate thread timed out");
 }
 }
 if (ctx->presentThread != nullptr) {
 if (WorkerThread_Flush(ctx->presentThread)) {
 SlLogEmit(ConsoleForeground::eYellow, kSourceFile, 0x1A2u, kFuncName,
 LogType::eWarn, 0u,
 "WarpPulse present thread timed out");
 }
 }
}
}
