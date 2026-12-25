#include <atomic>
#include <cstdint>
namespace warppulse::wp {
using TelemetryEvaluateFn = void (*)(const void* handleKey, const void* record);
extern TelemetryEvaluateFn g_telemetryEvaluateCallback;
TelemetryEvaluateFn* g_telemetryEvaluateCallbackSlot = nullptr;
static std::atomic<int32_t> g_telemetryCallbackInitGuard{0};
uint64_t NVSDK_WP_SetTelemetryEvaluateCallback(TelemetryEvaluateFn callback) {
 int32_t expected = 0;
 if (g_telemetryCallbackInitGuard.compare_exchange_strong(expected, 1)) {
 g_telemetryEvaluateCallback = callback;
 g_telemetryCallbackInitGuard.store(2, std::memory_order_release);
 } else {
 while (g_telemetryCallbackInitGuard.load(std::memory_order_acquire) == 1) {
 }
 }
 g_telemetryEvaluateCallbackSlot = &g_telemetryEvaluateCallback;
 return 1u;
}
void ResetTelemetryEvaluateCallbackForTest() {
 g_telemetryEvaluateCallback = nullptr;
 g_telemetryEvaluateCallbackSlot = nullptr;
 g_telemetryCallbackInitGuard.store(0, std::memory_order_release);
}
}
