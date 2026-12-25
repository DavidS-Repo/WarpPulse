#pragma once
#include <cstddef>
#include <cstdint>
#include "warppulse_predict_types.h"
namespace sl::predict {
template <typename FnPtr>
inline FnPtr VTableSlotAt(const void* obj, size_t byteOffset) noexcept {
 const auto* vtableBase = *reinterpret_cast<const uint8_t* const*>(obj);
 return *reinterpret_cast<const FnPtr*>(vtableBase + byteOffset);
}
enum class LogType : uint32_t {
 eInfo = 0,
 eWarn = 1,
 eError = 2,
};
enum class ConsoleForeground : uint32_t {
 eRed = 0x0C,
 eYellow = 0x0E,
 eWhite = 0x0F,
};
struct IParameters {
 void setPointerParam(const char* key, void* val) noexcept {
 using Fn = void (*)(IParameters*, const char*, void*);
 VTableSlotAt<Fn>(this, 0x00)(this, key, val);
 }
 void setUIntParam(const char* key, uint32_t val) noexcept {
 using Fn = void (*)(IParameters*, const char*, uint32_t);
 VTableSlotAt<Fn>(this, 0x10)(this, key, val);
 }
 bool getPointerParam(const char* key, void** outVal) noexcept {
 using Fn = bool (*)(IParameters*, const char*, void**);
 return VTableSlotAt<Fn>(this, 0x38)(this, key, outVal);
 }
};
struct IFrameToken {
 uint32_t getFrameIndex() noexcept {
 using Fn = uint32_t (*)(IFrameToken*);
 return VTableSlotAt<Fn>(this, 0x00)(this);
 }
 BaseStructure* asBaseStructure() noexcept {
 return reinterpret_cast<BaseStructure*>(reinterpret_cast<uint8_t*>(this) + 8);
 }
};
struct ICompute {
 int32_t getFinishedFrameIndex(uint32_t* outFrame) noexcept {
 using Fn = int32_t (*)(ICompute*, uint32_t*);
 return VTableSlotAt<Fn>(this, 0x58)(this, outFrame);
 }
 uint64_t getFenceValue(void* fence) noexcept {
 using Fn = uint64_t (*)(ICompute*, void*);
 return VTableSlotAt<Fn>(this, 0xC8)(this, fence);
 }
 int32_t waitCPUFence(void* fence, uint32_t value) noexcept {
 using Fn = int32_t (*)(ICompute*, void*, uint32_t);
 return VTableSlotAt<Fn>(this, 0xD0)(this, fence, value);
 }
 int32_t setSleepMode(const PredictOptions* opts) noexcept {
 using Fn = int32_t (*)(ICompute*, const PredictOptions*);
 return VTableSlotAt<Fn>(this, 0x278)(this, opts);
 }
 int32_t getLatencyReport(PredictState* state) noexcept {
 using Fn = int32_t (*)(ICompute*, PredictState*);
 return VTableSlotAt<Fn>(this, 0x280)(this, state);
 }
 int32_t getSleepStatus(PredictState* state) noexcept {
 using Fn = int32_t (*)(ICompute*, PredictState*);
 return VTableSlotAt<Fn>(this, 0x288)(this, state);
 }
 int32_t sleep() noexcept {
 using Fn = int32_t (*)(ICompute*);
 return VTableSlotAt<Fn>(this, 0x290)(this);
 }
 int32_t setPredictMarker(uint32_t marker, uint32_t frameId) noexcept {
 using Fn = int32_t (*)(ICompute*, uint32_t, uint32_t);
 return VTableSlotAt<Fn>(this, 0x298)(this, marker, frameId);
 }
};
struct ILog {
 template <typename... Args>
 void logLegacy(uint32_t channel, ConsoleForeground color, const char* file,
 uint32_t line, const char* func, LogType type,
 const char* fmt, Args... args) noexcept {
 using Fn = void (*)(ILog*, uint32_t, uint32_t, const char*, uint32_t,
 const char*, uint32_t, const char*, ...);
 VTableSlotAt<Fn>(this, 0x00)(
 this, channel, static_cast<uint32_t>(color), file, line, func,
 static_cast<uint32_t>(type), fmt, args...);
 }
 template <typename... Args>
 void logCurrent(uint32_t channel, ConsoleForeground color, const char* file,
 uint32_t line, const char* func, LogType type,
 uint8_t isUnique, const char* fmt, Args... args) noexcept {
 using Fn = void (*)(ILog*, uint32_t, uint32_t, const char*, uint32_t,
 const char*, uint32_t, uint8_t, const char*, ...);
 VTableSlotAt<Fn>(this, 0x00)(
 this, channel, static_cast<uint32_t>(color), file, line, func,
 static_cast<uint32_t>(type), isUnique, fmt, args...);
 }
};
extern PluginContext* gPluginContext;
extern PredictContext* gCore;
extern uint8_t gPluginLoaded;
extern uint8_t gLogAbiLegacy;
extern uint8_t gLogEnabled;
extern ILog* gLogInterface;
extern uint32_t gNonNvidiaWarnedOnce;
extern MsvcSsoString gEmbeddedJsonConfig;
template <typename... Args>
inline void SlLogEmit(ConsoleForeground color, const char* file, uint32_t line,
 const char* func, LogType type, uint8_t isUnique,
 const char* fmt, Args... args) noexcept {
 if (gLogEnabled == 0 || gLogInterface == nullptr) {
 return;
 }
 if (gLogAbiLegacy != 0) {
 gLogInterface->logLegacy(1u, color, file, line, func, type, fmt, args...);
 } else {
 gLogInterface->logCurrent(1u, color, file, line, func, type, isUnique, fmt, args...);
 }
}
void* OperatorNew(size_t size);
void OperatorDelete(void* ptr) noexcept;
int MtxLock(MtxStorage* mtx) noexcept;
int MtxUnlock(MtxStorage* mtx) noexcept;
int CndSignal(CndStorage* cnd) noexcept;
bool CndTimedWait(CndStorage* cnd, MtxStorage* mtx, int64_t deadlineNs) noexcept;
[[noreturn]] void ThrowCError(int errorCode);
[[noreturn]] void InvalidParameterNoInfo();
int64_t QueryPerfFrequency();
int64_t QueryPerfCounter();
void SsoStringAssign(MsvcSsoString* dst, const char* src, size_t len);
void SsoStringMoveAssign(MsvcSsoString* dst, MsvcSsoString* src);
inline void SsoStringFree(MsvcSsoString* s) noexcept {
 if (s->capacity > 0x0Fu) {
 OperatorDelete(s->ptr);
 }
}
void JsonInitEmpty(JsonValue* json, uint8_t valueType);
MsvcSsoString* JsonDump(const JsonValue* json, MsvcSsoString* outStr);
void UpdateEmbeddedJson(JsonValue* extConfig);
bool PluginCore_OnLoad(PluginContext* ctx, const char* loaderJSON, const char* embeddedJSON);
int32_t PluginCore_OnStartup(PluginContext* ctx, const char* jsonConfig);
const char* ComputeStatusToStr(int32_t status);
PredictContext* PredictContext_Ctor(void* rawMem);
struct StubHooks {
 bool (*onPluginCoreLoad)(PluginContext*, const char*, const char*) = nullptr;
 int32_t (*onPluginCoreStartup)(PluginContext*, const char*) = nullptr;
 bool (*onGetJsonDeviceType)(const JsonValue*, uint32_t*) = nullptr;
 bool (*onGetJsonEngineType)(const JsonValue*, uint32_t*) = nullptr;
 bool (*onGetJsonFrameLimitUs)(const JsonValue*, uint32_t*) = nullptr;
 bool (*onGetJsonUseMarkers)(const JsonValue*, uint8_t*) = nullptr;
 int64_t (*onQueryPerfFrequency)() = nullptr;
 int64_t (*onQueryPerfCounter)() = nullptr;
 bool (*onCndTimedWait)(CndStorage*, MtxStorage*, int64_t) = nullptr;
};
extern StubHooks gStubHooks;
}
