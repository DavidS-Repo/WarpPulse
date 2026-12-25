#pragma once
#include <cstddef>
#include <cstdint>
#include "warppulse_warp_types.h"
namespace sl::warppulse {
template <typename FnPtr>
inline FnPtr VTableSlotAt(const void* obj, size_t byteOffset) noexcept {
 const auto* vtableBase = *reinterpret_cast<const uint8_t* const*>(obj);
 return *reinterpret_cast<const FnPtr*>(vtableBase + byteOffset);
}
template <typename FnPtr>
inline FnPtr MemberFnAt(const void* obj, size_t byteOffset) noexcept {
 const auto* base = reinterpret_cast<const uint8_t*>(obj);
 return *reinterpret_cast<const FnPtr*>(base + byteOffset);
}
struct IParameters {
 bool getPointerParam(const char* key, void** outVal) noexcept {
 using Fn = bool (*)(IParameters*, const char*, void**);
 return VTableSlotAt<Fn>(this, 0x38)(this, key, outVal);
 }
};
struct ILog {
 template <typename... Args>
 void logLegacy(uint32_t channel,
 ConsoleForeground color,
 const char* file,
 uint32_t line,
 const char* func,
 LogType type,
 const char* fmt,
 Args... args) noexcept {
 using Fn = void (*)(ILog*, uint32_t, uint32_t, const char*, uint32_t,
 const char*, uint32_t, const char*, ...);
 VTableSlotAt<Fn>(this, 0x00)(
 this, channel, static_cast<uint32_t>(color), file, line, func,
 static_cast<uint32_t>(type), fmt, args...);
 }
 template <typename... Args>
 void logCurrent(uint32_t channel,
 ConsoleForeground color,
 const char* file,
 uint32_t line,
 const char* func,
 LogType type,
 uint8_t isUnique,
 const char* fmt,
 Args... args) noexcept {
 using Fn = void (*)(ILog*, uint32_t, uint32_t, const char*, uint32_t,
 const char*, uint32_t, uint8_t, const char*, ...);
 VTableSlotAt<Fn>(this, 0x00)(
 this, channel, static_cast<uint32_t>(color), file, line, func,
 static_cast<uint32_t>(type), isUnique, fmt, args...);
 }
};
struct IKeyboard {
 void registerKey(const char* keyName, const VirtKey* key) noexcept {
 using Fn = void (*)(IKeyboard*, const char*, const VirtKey*);
 VTableSlotAt<Fn>(this, 0x00)(this, keyName, key);
 }
};
struct ICommandListContext {
 void flushAll() noexcept {
 using Fn = void (*)(ICommandListContext*);
 VTableSlotAt<Fn>(this, 0x50)(this);
 }
 ComputeStatus waitForFence(void* fence,
 uint64_t fenceValue,
 const SourceLocation* loc) noexcept {
 using Fn = ComputeStatus (*)(ICommandListContext*, void*, uint64_t,
 const SourceLocation*);
 return VTableSlotAt<Fn>(this, 0x68)(this, fence, fenceValue, loc);
 }
};
struct ICompute {
 int32_t getVkQueueFamilyInfo(void* vkQueue, VkQueueFamilyInfo* outInfo) noexcept {
 using Fn = int32_t (*)(ICompute*, void*, VkQueueFamilyInfo*);
 return VTableSlotAt<Fn>(this, 0x28)(this, vkQueue, outInfo);
 }
 ComputeStatus createBuffer(const ResourceDescription* desc,
 void** outResource,
 const char* debugName) noexcept {
 using Fn = ComputeStatus (*)(ICompute*, const ResourceDescription*,
 void**, const char*);
 return VTableSlotAt<Fn>(this, 0x88)(this, desc, outResource, debugName);
 }
 ComputeStatus createFence(uint32_t flags,
 uint64_t initialValue,
 void** outFence,
 const char* debugName) noexcept {
 using Fn = ComputeStatus (*)(ICompute*, uint32_t, uint64_t,
 void**, const char*);
 return VTableSlotAt<Fn>(this, 0x98)(this, flags, initialValue, outFence, debugName);
 }
 ComputeStatus destroyFence(void** fence) noexcept {
 using Fn = ComputeStatus (*)(ICompute*, void**);
 return VTableSlotAt<Fn>(this, 0xB0)(this, fence);
 }
 ComputeStatus destroyResource(void* resource, uint32_t frameDelay) noexcept {
 using Fn = ComputeStatus (*)(ICompute*, void*, uint32_t);
 return VTableSlotAt<Fn>(this, 0xB8)(this, resource, frameDelay);
 }
 ComputeStatus destroyCommandQueue(void* queue) noexcept {
 using Fn = ComputeStatus (*)(ICompute*, void*);
 return VTableSlotAt<Fn>(this, 0xE0)(this, queue);
 }
 ComputeStatus createCommandListContext(void* queue,
 uint32_t count,
 ICommandListContext** outCtx,
 const char* name) noexcept {
 using Fn = ComputeStatus (*)(ICompute*, void*, uint32_t,
 ICommandListContext**, const char*);
 return VTableSlotAt<Fn>(this, 0xE8)(this, queue, count, outCtx, name);
 }
 ComputeStatus destroyCommandListContext(ICommandListContext* ctx) noexcept {
 using Fn = ComputeStatus (*)(ICompute*, ICommandListContext*);
 return VTableSlotAt<Fn>(this, 0xF0)(this, ctx);
 }
 ComputeStatus mapResource(void* cmdList,
 void* resource,
 void** outMappedPtr,
 uint32_t subresource,
 uint64_t offset,
 uint64_t size) noexcept {
 using Fn = ComputeStatus (*)(ICompute*, void*, void*, void**,
 uint32_t, uint64_t, uint64_t);
 return VTableSlotAt<Fn>(this, 0x1D8)(this, cmdList, resource, outMappedPtr,
 subresource, offset, size);
 }
 ComputeStatus unmapResource(void* cmdList,
 void* resource,
 uint32_t subresource) noexcept {
 using Fn = ComputeStatus (*)(ICompute*, void*, void*, uint32_t);
 return VTableSlotAt<Fn>(this, 0x1E0)(this, cmdList, resource, subresource);
 }
 ComputeStatus signalCPUFence(void* fence, uint64_t value) noexcept {
 using Fn = ComputeStatus (*)(ICompute*, void*, uint64_t);
 return VTableSlotAt<Fn>(this, 0x270)(this, fence, value);
 }
 void setPclMarker(uint32_t marker, int32_t frameId) noexcept {
 using Fn = void (*)(ICompute*, uint32_t, int32_t);
 VTableSlotAt<Fn>(this, 0x298)(this, marker, frameId);
 }
 ComputeStatus releaseObject80(void* object) noexcept {
 using Fn = ComputeStatus (*)(ICompute*, void*);
 return VTableSlotAt<Fn>(this, 0x2E8)(this, object);
 }
};
struct NgxParams {
 void setVoidPointer(const char* key, void* val) noexcept {
 using Fn = void (*)(NgxParams*, const char*, void*);
 VTableSlotAt<Fn>(this, 0x00)(this, key, val);
 }
 void setUInt(const char* key, uint32_t val) noexcept {
 using Fn = void (*)(NgxParams*, const char*, uint32_t);
 VTableSlotAt<Fn>(this, 0x20)(this, key, val);
 }
};
struct NgxContext {
 NgxParams* getParams() noexcept {
 return *reinterpret_cast<NgxParams* const*>(this);
 }
 bool createFeature(void* cmdList, uint32_t featureId,
 void** outHandle, const char* featureName) noexcept {
 using Fn = bool (*)(void*, uint32_t, void**, const char*);
 return MemberFnAt<Fn>(this, 0x08)(cmdList, featureId, outHandle, featureName);
 }
 void releaseFeature(void* featureHandle, const char* featureName) noexcept {
 using Fn = void (*)(void*, const char*);
 MemberFnAt<Fn>(this, 0x10)(featureHandle, featureName);
 }
 void evaluateFeature(void* cmdList, void* featureHandle,
 const char* featureName) noexcept {
 using Fn = void (*)(void*, void*, const char*);
 MemberFnAt<Fn>(this, 0x18)(cmdList, featureHandle, featureName);
 }
};
struct ImGuiInterface {
 void setCurrentContext(void* ctx) noexcept {
 using Fn = void (*)(void*);
 MemberFnAt<Fn>(this, 0x008)(ctx);
 }
 void setEnabled(bool enable) noexcept {
 using Fn = void (*)(bool);
 MemberFnAt<Fn>(this, 0xCB0)(enable);
 }
 bool isEnabled() noexcept {
 using Fn = bool (*)();
 return MemberFnAt<Fn>(this, 0xCB8)();
 }
 void* getCurrentContext() noexcept {
 using Fn = void* (*)();
 return MemberFnAt<Fn>(this, 0xCC0)();
 }
};
extern PluginContext* gPluginContext;
extern WarpPulseContext* gCore;
extern uint8_t gPluginLoaded;
extern uint8_t gLogAbiLegacy;
extern uint8_t gLogEnabled;
extern ILog* gLogInterface;
extern IKeyboard* gKeyboardInterface;
extern MsvcSsoString gEmbeddedJsonConfig;
extern const void* gViewportRefCountVftable;
template <typename... Args>
inline void SlLogEmit(ConsoleForeground color,
 const char* file,
 uint32_t line,
 const char* func,
 LogType type,
 uint8_t isUnique,
 const char* fmt,
 Args... args) noexcept {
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
[[noreturn]] void ThrowCError(int errorCode);
[[noreturn]] void InvalidParameterNoInfo();
int32_t AtomicFetchSub1(int32_t* target) noexcept;
inline void SsoStringFree(MsvcSsoString* s) noexcept {
 if (s->capacity > 0x0Fu) {
 void* raw = s->ptr;
 if (s->capacity + 1u > 0xFFFu) {
 void* orig = *reinterpret_cast<void**>(
 static_cast<uint8_t*>(raw) - sizeof(void*));
 const auto delta = static_cast<uintptr_t>(
 static_cast<uint8_t*>(raw) - sizeof(void*) - static_cast<uint8_t*>(orig));
 if (delta > 0x1Fu) {
 InvalidParameterNoInfo();
 }
 raw = orig;
 }
 OperatorDelete(raw);
 }
}
inline void RefCountRelease(RefCountControlBlock* rep) noexcept {
 if (rep == nullptr) {
 return;
 }
 if (AtomicFetchSub1(&rep->uses) == 1) {
 using DestroyFn = void (*)(RefCountControlBlock*);
 VTableSlotAt<DestroyFn>(rep, 0x00)(rep);
 if (AtomicFetchSub1(&rep->weaks) == 1) {
 using DeleteFn = void (*)(RefCountControlBlock*);
 VTableSlotAt<DeleteFn>(rep, 0x08)(rep);
 }
 }
}
void JsonInitEmpty(JsonValue* json, uint8_t valueType);
void SsoStringAssign(MsvcSsoString* dst, const char* src, size_t len);
void SsoStringMoveAssign(MsvcSsoString* dst, MsvcSsoString* src);
MsvcSsoString* JsonDump(const JsonValue* json, MsvcSsoString* outStr);
WarpPulseContext* WarpPulseContext_Ctor(void* rawMem);
bool PluginCore_OnLoad(PluginContext* ctx, const char* loaderJSON, const char* embeddedJSON);
void UpdateEmbeddedJson(JsonValue* extConfig);
int32_t PluginCore_OnStartup(PluginContext* ctx, const char* jsonConfig);
const uint8_t* JsonAtKey(const JsonValue* json, const char* key);
const uint8_t* JsonAtKeyChecked(const JsonValue* json, const char* key);
void JsonGetUInt32(const uint8_t* node, uint32_t* outValue);
const char* JsonTypeName(const uint8_t* node);
[[noreturn]] void ThrowJsonTypeError(int32_t id, const char* prefix, const char* actualType);
SharedViewportPtr* SharedViewportMoveAssign(SharedViewportPtr* dst, SharedViewportPtr* src);
uint32_t WarpPulse_BeginEvaluation(void* cmdList, const void* frameToken, const void* params);
uint32_t WarpPulse_EndEvaluation(void* cmdList, const void* frameToken, const void* params,
 uint32_t flags);
const char* ComputeStatusToStr(ComputeStatus status);
Float4* MakeFloat4(Float4* out, float x, float y, float z, float w);
WorkerThread* AsyncMatrixWatcher_Ctor(void* rawMem);
void WorkerThreadUniqueReset(WorkerThread** slot, WorkerThread* newThread);
bool WorkerThread_Flush(WorkerThread* thread);
void WorkerThread_Delete(void* ownerHint, WorkerThread* thread);
void AsyncMatrixWatchdog_Tick(WarpPulseContext* ctx);
bool WorkerThread_QueueWatchdog(WorkerThread* thread,
 void (*taskFn)(WarpPulseContext*),
 WarpPulseContext* ctx,
 bool async);
void ResourceDescription_Dtor(ResourceDescription* desc);
bool QueryImGuiInterface(IParameters* params, ImGuiInterface** outUi);
VirtKey* MakeVirtKey(VirtKey* out, uint32_t mainKey, uint8_t bControl, uint8_t bAlt);
void HotkeyVectorAssign(MsvcVector<DebugHotkeyEntry>* vec,
 const DebugHotkeyEntry* begin,
 const DebugHotkeyEntry* end);
void FlushThreads(WarpPulseContext* ctx);
void ClearBuffers(WarpPulseContext* ctx);
Result EvaluateWarpPulse(void* evalCtx,
 uint32_t cmdListCount,
 int32_t frameId,
 void** cmdLists);
struct PredictInternalSharedData {
 BaseStructure base;
 void* fnSlot20;
 void* fnSlot28;
 void* reserved30;
 void* reserved38;
 void* fnSlot40;
};
static_assert(sizeof(PredictInternalSharedData) == 0x48);
struct CommonResourceQuery {
 uint32_t width;
 uint32_t height;
 RefCountControlBlock* repA;
 RefCountControlBlock* repB;
};
struct VulkanResourceView {
 uint64_t words[7];
};
struct FeatureRequirementTag {
 uint32_t tagId;
 uint32_t tagType;
};
struct FeatureRequirementsDesc {
 uint64_t minOsMajor;
 uint32_t minOsBuild;
 uint64_t flags2AC;
 const char* buildTag;
 uint32_t minArch;
 uint8_t flag294;
 uint32_t flags248;
 FeatureRequirementTag requiredTags[7];
};
const char* GetPredictGetDataParamKey();
void WarpPulse_OnPredictCameraData(uint32_t frameId, const void* predictCameraData);
void WarpPulse_PrepareFrameInputs(WarpPulseContext* ctx, int32_t frameId,
 bool asyncMode, void* evalCtx);
void WarpPulse_EvaluateCleanup(void* evalCtx);
void WarpPulse_BuildVulkanResourceView(WarpPulseContext* ctx, void* chiResource,
 VulkanResourceView* outView);
void CommonResource_Init(CommonResourceQuery* out);
void CommonResource_Fetch(CommonResourceQuery* out, ICompute* compute,
 uint32_t resourceTag, uint32_t frameIndex,
 uint32_t viewportId, bool optional,
 const void* params, uint32_t flags);
int64_t QueryPerfFrequency();
int64_t QueryPerfCounter();
int64_t XtimeGetTicks();
void ThrdSleepUntil(int64_t sec, int32_t nsec);
bool JsonHasKey(const JsonValue* json, const char* key);
void JsonSetStringPath(JsonValue* json, const char* path, const char* value);
void JsonSetBoolPath(JsonValue* json, const char* path, bool value);
void JsonSetUIntPath(JsonValue* json, const char* path, uint32_t value);
void JsonSetStringListPath(JsonValue* json, const char* path,
 const char* const* items, size_t count);
using PFunQueryFileVersion = void (*)(const char* dllName, const char* fieldName,
 MsvcSsoString* outValue);
PFunQueryFileVersion QueryFileVersionFn(IParameters* params);
struct StubHooks {
 bool (*onPluginCoreLoad)(PluginContext*, const char*, const char*) = nullptr;
 int32_t (*onPluginCoreStartup)(PluginContext*, const char*) = nullptr;
 const uint8_t* (*onJsonAtKey)(const JsonValue*, const char*) = nullptr;
 void (*onJsonGetUInt32)(const uint8_t*, uint32_t*) = nullptr;
 bool (*onJsonHasKey)(const JsonValue*, const char*) = nullptr;
 void (*onJsonSetStringPath)(JsonValue*, const char*, const char*) = nullptr;
 void (*onJsonSetBoolPath)(JsonValue*, const char*, bool) = nullptr;
 void (*onJsonSetUIntPath)(JsonValue*, const char*, uint32_t) = nullptr;
 void (*onJsonSetStringListPath)(JsonValue*, const char*, const char* const*, size_t) = nullptr;
 bool (*onWorkerThreadFlush)(WorkerThread*) = nullptr;
 void (*onWorkerThreadDelete)(void*, WorkerThread*) = nullptr;
 bool (*onWorkerThreadQueueWatchdog)(WorkerThread*, void (*)(WarpPulseContext*), WarpPulseContext*, bool) = nullptr;
 void (*onClearBuffers)(WarpPulseContext*) = nullptr;
 void (*onCommonResourceFetch)(CommonResourceQuery*, ICompute*, uint32_t, uint32_t, uint32_t, bool, const void*, uint32_t) = nullptr;
 void (*onPrepareFrameInputs)(WarpPulseContext*, int32_t, bool, void*) = nullptr;
 void (*onEvaluateCleanup)(void*) = nullptr;
 void (*onBuildVulkanResourceView)(WarpPulseContext*, void*, VulkanResourceView*) = nullptr;
 int64_t (*onQueryPerfFrequency)() = nullptr;
 int64_t (*onQueryPerfCounter)() = nullptr;
 int64_t (*onXtimeGetTicks)() = nullptr;
 void (*onThrdSleepUntil)(int64_t, int32_t) = nullptr;
 PFunQueryFileVersion (*onQueryFileVersionFn)(IParameters*) = nullptr;
};
extern StubHooks gStubHooks;
}
