#include <cstdint>
#include <limits>
#include "warppulse_warp_stubs.h"
namespace sl::warppulse {
namespace {
constexpr const char kSourceFile[] =
 "C:\\JF141tB-J\\0\\warplink\\sdk\\source\\plugins\\wp.warppulse\\warppulseEntry.cpp";
constexpr const char kFuncName[] = "operator ()";
constexpr int64_t kWatchdogPeriodNs = 50000000LL;
constexpr double kTenDaysNs = 864000000000000.0;
constexpr int64_t kTenDaysNsInt = 864000000000000LL;
int64_t NowMonotonicNs() noexcept {
 const int64_t freq = QueryPerfFrequency();
 const int64_t ctr = QueryPerfCounter();
 if (freq == 10000000LL) {
 return ctr * 100LL;
 }
 return ((ctr % freq) * 1000000000LL) / freq + (ctr / freq) * 1000000000LL;
}
}
void AsyncMatrixWatchdog_Tick(WarpPulseContext* ctx) {
 const int64_t lastSignalMs = ctx->asyncMatrixSignalTimestampMs;
 if (lastSignalMs != 0 && ctx->asyncMatrixWatchdogPending != 0) {
 const int64_t nowNs = NowMonotonicNs();
 const int64_t elapsedMs = (nowNs / 1000000LL) - lastSignalMs;
 if (elapsedMs > kAsyncMatrixWatchdogStaleMs) {
 SlLogEmit(ConsoleForeground::eYellow, kSourceFile, 0x48Au, kFuncName,
 LogType::eWarn, 0u,
 "Async matrix watchdog: signal stale for %lldms, signalling fence",
 elapsedMs);
 ctx->compute->signalCPUFence(ctx->asyncMatrixFence, 0xFFFFFFFFFFFFFFFFULL);
 ctx->asyncMatrixWatchdogPending = 0;
 }
 }
 const int64_t startNs = NowMonotonicNs();
 int64_t targetNs = startNs + kWatchdogPeriodNs;
 if (startNs > 0x7FFFFFFFFD050F7ELL) {
 targetNs = std::numeric_limits<int64_t>::max();
 }
 while (true) {
 const int64_t curNs = NowMonotonicNs();
 if (targetNs <= curNs) {
 break;
 }
 const int64_t ticks = XtimeGetTicks();
 int64_t remNs = targetNs - curNs;
 int64_t absNs = ticks * 100LL;
 if (static_cast<double>(remNs) > kTenDaysNs) {
 remNs = kTenDaysNsInt;
 }
 absNs += remNs;
 const int64_t sec = absNs / 1000000000LL;
 const int32_t nsec = static_cast<int32_t>(absNs - sec * 1000000000LL);
 ThrdSleepUntil(sec, nsec);
 }
}
}
