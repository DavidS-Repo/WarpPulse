#include <cstdint>
#include <cstring>
#include <new>
#include <stdexcept>
#include <string>
#include "warppulse_predict_plugin.h"
#include "warppulse_predict_stubs.h"
namespace sl::predict {
PluginContext* gPluginContext       = nullptr;
PredictContext* gCore                = nullptr;
uint8_t        gPluginLoaded        = 0;
uint8_t        gLogAbiLegacy        = 0;
uint8_t        gLogEnabled          = 0;
ILog*          gLogInterface        = nullptr;
uint32_t       gNonNvidiaWarnedOnce = 0;
MsvcSsoString  gEmbeddedJsonConfig  = {};
StubHooks      gStubHooks           = {};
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
int CndSignal(CndStorage* ) noexcept {
    return 0;
}
bool CndTimedWait(CndStorage* cnd, MtxStorage* mtx, int64_t deadlineNs) noexcept {
    if (gStubHooks.onCndTimedWait != nullptr) {
        return gStubHooks.onCndTimedWait(cnd, mtx, deadlineNs);
    }
    return false;
}
void ThrowCError(int errorCode) {
    throw std::runtime_error("warppulse_predict_stub: _Mtx_lock failed (" +
                             std::to_string(errorCode) + ")");
}
void InvalidParameterNoInfo() {
    throw std::runtime_error("warppulse_predict_stub: _invalid_parameter_noinfo");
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
void JsonInitEmpty(JsonValue* json, uint8_t ) {
    if (json != nullptr) std::memset(json, 0, 16);
}
MsvcSsoString* JsonDump(const JsonValue* , MsvcSsoString* outStr) {
    if (outStr != nullptr) {
        outStr->buf[0] = '\0';
        outStr->size = 0;
        outStr->capacity = 0x0Fu;
    }
    return outStr;
}
bool PluginCore_OnLoad(PluginContext* ctx, const char* loaderJSON, const char* embeddedJSON) {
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
const char* ComputeStatusToStr(int32_t ) {
    return "eOk";
}
PredictContext* PredictContext_Ctor(void* rawMem) {
    auto* ctx = static_cast<PredictContext*>(rawMem);
    std::memset(ctx, 0, sizeof(*ctx));
    return ctx;
}
}
