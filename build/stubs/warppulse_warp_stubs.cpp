#include <cstdint>
#include <cstring>
#include <new>
#include <stdexcept>
#include <string>
#include "warppulse_warp_plugin.h"
#include "warppulse_warp_stubs.h"
namespace sl::warppulse {
PluginContext*   gPluginContext  = nullptr;
WarpPulseContext* gCore           = nullptr;
uint8_t          gPluginLoaded   = 0;
uint8_t          gLogAbiLegacy   = 0;
uint8_t          gLogEnabled     = 0;
ILog*            gLogInterface   = nullptr;
IKeyboard*       gKeyboardInterface = nullptr;
MsvcSsoString    gEmbeddedJsonConfig = {};
StubHooks        gStubHooks = {};
namespace {
void ViewportRefCountDestroy(void* ) noexcept {}
void ViewportRefCountDeleteThis(void* self) noexcept {
    ::operator delete(self);
}
const void* kViewportRefCountVftableSlots[2] = {
    reinterpret_cast<const void*>(&ViewportRefCountDestroy),
    reinterpret_cast<const void*>(&ViewportRefCountDeleteThis),
};
}
const void* gViewportRefCountVftable = kViewportRefCountVftableSlots;
void* OperatorNew(size_t size) {
    return ::operator new(size);
}
void OperatorDelete(void* ptr) noexcept {
    ::operator delete(ptr);
}
int MtxLock(MtxStorage* ) noexcept {
    return 0;
}
int MtxUnlock(MtxStorage* ) noexcept {
    return 0;
}
void ThrowCError(int errorCode) {
    throw std::runtime_error("warppulse_warp_stub: _Mtx_lock failed (" +
                             std::to_string(errorCode) + ")");
}
void InvalidParameterNoInfo() {
    throw std::runtime_error("warppulse_warp_stub: _invalid_parameter_noinfo");
}
int32_t AtomicFetchSub1(int32_t* target) noexcept {
    const int32_t old = *target;
    *target = old - 1;
    return old;
}
void JsonInitEmpty(JsonValue* json, uint8_t ) {
    if (json != nullptr) {
        std::memset(json, 0, 16);
    }
}
void SsoStringAssign(MsvcSsoString* dst, const char* src, size_t len) {
    if (dst == nullptr) return;
    if (len <= 0x0Fu) {
        std::memcpy(dst->buf, src, len);
        dst->buf[len] = '\0';
        dst->size = len;
        dst->capacity = 0x0Fu;
    } else {
        char* raw = static_cast<char*>(::operator new(len + 1));
        std::memcpy(raw, src, len);
        raw[len] = '\0';
        if (dst->capacity > 0x0Fu && dst->ptr != nullptr) {
            ::operator delete(dst->ptr);
        }
        dst->ptr = raw;
        dst->size = len;
        dst->capacity = len;
    }
}
void SsoStringMoveAssign(MsvcSsoString* dst, MsvcSsoString* src) {
    if (dst == nullptr || src == nullptr) return;
    if (dst->capacity > 0x0Fu && dst->ptr != nullptr) {
        ::operator delete(dst->ptr);
    }
    *dst = *src;
    std::memset(src, 0, sizeof(*src));
    src->capacity = 0x0Fu;
}
MsvcSsoString* JsonDump(const JsonValue* , MsvcSsoString* outStr) {
    if (outStr != nullptr) {
        outStr->buf[0] = '\0';
        outStr->size = 0;
        outStr->capacity = 0x0Fu;
    }
    return outStr;
}
WarpPulseContext* WarpPulseContext_Ctor(void* rawMem) {
    auto* ctx = static_cast<WarpPulseContext*>(rawMem);
    std::memset(ctx, 0, sizeof(*ctx));
    ctx->fieldF64 = -1;
    ctx->field1114 = 1u;
    ctx->field1118 = -1;
    ctx->field11F4 = 3u;
    ctx->warppulseActive = 1u;
    ctx->presentRender = 0u;
    return ctx;
}
bool PluginCore_OnLoad(PluginContext* ctx, const char* loaderJSON,
                       const char* embeddedJSON) {
    if (gStubHooks.onPluginCoreLoad != nullptr) {
        return gStubHooks.onPluginCoreLoad(ctx, loaderJSON, embeddedJSON);
    }
    return true;
}
int32_t PluginCore_OnStartup(PluginContext* ctx, const char* jsonConfig) {
    if (gStubHooks.onPluginCoreStartup != nullptr) {
        return gStubHooks.onPluginCoreStartup(ctx, jsonConfig);
    }
    return 0;
}
const uint8_t* JsonAtKey(const JsonValue* json, const char* key) {
    if (gStubHooks.onJsonAtKey != nullptr) {
        return gStubHooks.onJsonAtKey(json, key);
    }
    return nullptr;
}
const uint8_t* JsonAtKeyChecked(const JsonValue* json, const char* key) {
    if (gStubHooks.onJsonAtKey != nullptr) {
        return gStubHooks.onJsonAtKey(json, key);
    }
    return nullptr;
}
void JsonGetUInt32(const uint8_t* node, uint32_t* outValue) {
    if (gStubHooks.onJsonGetUInt32 != nullptr) {
        gStubHooks.onJsonGetUInt32(node, outValue);
        return;
    }
    if (outValue != nullptr) *outValue = 0;
}
const char* JsonTypeName(const uint8_t* ) {
    return "null";
}
void ThrowJsonTypeError(int32_t id, const char* prefix, const char* actualType) {
    throw std::runtime_error(std::string("json type_error [") +
                             std::to_string(id) + "] " +
                             (prefix != nullptr ? prefix : "") + " got " +
                             (actualType != nullptr ? actualType : "?"));
}
SharedViewportPtr* SharedViewportMoveAssign(SharedViewportPtr* dst,
                                            SharedViewportPtr* src) {
    if (dst != nullptr && src != nullptr) {
        dst->ptr = src->ptr;
        dst->rep = src->rep;
        src->ptr = nullptr;
        src->rep = nullptr;
    }
    return dst;
}
uint32_t WarpPulse_EndEvaluation(void* , const void* ,
                                const void* , uint32_t ) {
    return 0;
}
const char* ComputeStatusToStr(ComputeStatus ) {
    return "eOk";
}
Float4* MakeFloat4(Float4* out, float x, float y, float z, float w) {
    if (out != nullptr) {
        out->x = x; out->y = y; out->z = z; out->w = w;
    }
    return out;
}
WorkerThread* AsyncMatrixWatcher_Ctor(void* rawMem) {
    auto* wt = static_cast<WorkerThread*>(rawMem);
    if (wt != nullptr) std::memset(wt, 0, 0x138);
    return wt;
}
void WorkerThreadUniqueReset(WorkerThread** slot, WorkerThread* newThread) {
    if (slot != nullptr) *slot = newThread;
}
bool WorkerThread_Flush(WorkerThread* thread) {
    if (gStubHooks.onWorkerThreadFlush != nullptr) {
        return gStubHooks.onWorkerThreadFlush(thread);
    }
    return true;
}
void WorkerThread_Delete(void* ownerHint, WorkerThread* thread) {
    if (gStubHooks.onWorkerThreadDelete != nullptr) {
        gStubHooks.onWorkerThreadDelete(ownerHint, thread);
        return;
    }
    ::operator delete(thread);
}
bool WorkerThread_QueueWatchdog(WorkerThread* thread,
                                void (*taskFn)(WarpPulseContext*),
                                WarpPulseContext* ctx, bool async) {
    if (gStubHooks.onWorkerThreadQueueWatchdog != nullptr) {
        return gStubHooks.onWorkerThreadQueueWatchdog(thread, taskFn, ctx, async);
    }
    return true;
}
void ResourceDescription_Dtor(ResourceDescription* desc) {
    if (desc != nullptr) {
        SsoStringFree(&desc->debugName);
    }
}
bool QueryImGuiInterface(IParameters* , ImGuiInterface** outUi) {
    if (outUi != nullptr) *outUi = nullptr;
    return false;
}
VirtKey* MakeVirtKey(VirtKey* out, uint32_t mainKey, uint8_t bControl,
                     uint8_t bAlt) {
    if (out != nullptr) {
        out->mainKey = mainKey;
        out->bShift = 1u;
        out->bControl = bControl;
        out->bAlt = bAlt;
        out->pad07 = 0u;
    }
    return out;
}
void HotkeyVectorAssign(MsvcVector<DebugHotkeyEntry>* vec,
                        const DebugHotkeyEntry* begin,
                        const DebugHotkeyEntry* end) {
    if (vec == nullptr) return;
    const size_t n = static_cast<size_t>(end - begin);
    DebugHotkeyEntry* storage = nullptr;
    if (n > 0) {
        storage = static_cast<DebugHotkeyEntry*>(
            ::operator new(n * sizeof(DebugHotkeyEntry)));
        std::memcpy(storage, begin, n * sizeof(DebugHotkeyEntry));
    }
    vec->first = storage;
    vec->last = storage + n;
    vec->end = storage + n;
}
void ClearBuffers(WarpPulseContext* ctx) {
    if (gStubHooks.onClearBuffers != nullptr) {
        gStubHooks.onClearBuffers(ctx);
    }
}
const char* GetPredictGetDataParamKey() {
    return "wp.param.predict.getData";
}
void WarpPulse_OnPredictCameraData(uint32_t ,
                                 const void* ) {
}
void WarpPulse_PrepareFrameInputs(WarpPulseContext* ctx, int32_t frameId,
                                 bool asyncMode, void* evalCtx) {
    if (gStubHooks.onPrepareFrameInputs != nullptr) {
        gStubHooks.onPrepareFrameInputs(ctx, frameId, asyncMode, evalCtx);
    }
}
void WarpPulse_EvaluateCleanup(void* evalCtx) {
    if (gStubHooks.onEvaluateCleanup != nullptr) {
        gStubHooks.onEvaluateCleanup(evalCtx);
    }
}
void WarpPulse_BuildVulkanResourceView(WarpPulseContext* ctx, void* chiResource,
                                      VulkanResourceView* outView) {
    if (gStubHooks.onBuildVulkanResourceView != nullptr) {
        gStubHooks.onBuildVulkanResourceView(ctx, chiResource, outView);
        return;
    }
    if (outView != nullptr) {
        std::memset(outView, 0, sizeof(*outView));
    }
}
void CommonResource_Init(CommonResourceQuery* out) {
    if (out != nullptr) {
        std::memset(out, 0, sizeof(*out));
    }
}
void CommonResource_Fetch(CommonResourceQuery* out, ICompute* compute,
                          uint32_t resourceTag, uint32_t frameIndex,
                          uint32_t viewportId, bool optional,
                          const void* params, uint32_t flags) {
    if (gStubHooks.onCommonResourceFetch != nullptr) {
        gStubHooks.onCommonResourceFetch(out, compute, resourceTag, frameIndex,
                                         viewportId, optional, params, flags);
    }
}
int64_t QueryPerfFrequency() {
    if (gStubHooks.onQueryPerfFrequency != nullptr) {
        return gStubHooks.onQueryPerfFrequency();
    }
    return 10000000LL;
}
int64_t QueryPerfCounter() {
    if (gStubHooks.onQueryPerfCounter != nullptr) {
        return gStubHooks.onQueryPerfCounter();
    }
    return 0LL;
}
int64_t XtimeGetTicks() {
    if (gStubHooks.onXtimeGetTicks != nullptr) {
        return gStubHooks.onXtimeGetTicks();
    }
    return 0LL;
}
void ThrdSleepUntil(int64_t sec, int32_t nsec) {
    if (gStubHooks.onThrdSleepUntil != nullptr) {
        gStubHooks.onThrdSleepUntil(sec, nsec);
    }
}
bool JsonHasKey(const JsonValue* json, const char* key) {
    if (gStubHooks.onJsonHasKey != nullptr) {
        return gStubHooks.onJsonHasKey(json, key);
    }
    return false;
}
void JsonSetStringPath(JsonValue* json, const char* path, const char* value) {
    if (gStubHooks.onJsonSetStringPath != nullptr) {
        gStubHooks.onJsonSetStringPath(json, path, value);
    }
}
void JsonSetBoolPath(JsonValue* json, const char* path, bool value) {
    if (gStubHooks.onJsonSetBoolPath != nullptr) {
        gStubHooks.onJsonSetBoolPath(json, path, value);
    }
}
void JsonSetUIntPath(JsonValue* json, const char* path, uint32_t value) {
    if (gStubHooks.onJsonSetUIntPath != nullptr) {
        gStubHooks.onJsonSetUIntPath(json, path, value);
    }
}
void JsonSetStringListPath(JsonValue* json, const char* path,
                           const char* const* items, size_t count) {
    if (gStubHooks.onJsonSetStringListPath != nullptr) {
        gStubHooks.onJsonSetStringListPath(json, path, items, count);
    }
}
PFunQueryFileVersion QueryFileVersionFn(IParameters* params) {
    if (gStubHooks.onQueryFileVersionFn != nullptr) {
        return gStubHooks.onQueryFileVersionFn(params);
    }
    return nullptr;
}
}
