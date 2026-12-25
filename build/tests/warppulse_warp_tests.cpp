#include <cstdint>
#include <cstdio>
#include <cstring>
#include <map>
#include <new>
#include <string>
#include <vector>
#include "warppulse_warp_plugin.h"
#include "warppulse_warp_stubs.h"
namespace {
using namespace sl::warppulse;
int g_checks   = 0;
int g_failures = 0;
#define CHECK(cond, msg)                                                        \
    do {                                                                        \
        ++g_checks;                                                             \
        if (!(cond)) {                                                          \
            ++g_failures;                                                       \
            std::printf("  FAIL %s:%d: %s\n", __FILE__, __LINE__, (msg));       \
        }                                                                       \
    } while (0)
void Section(const char* title) {
    std::printf("\n%s\n", title);
}
struct CmdCtxCapture {
    int flushAllCalls = 0;
    int waitForFenceCalls = 0;
    void* lastFence = nullptr;
    uint64_t lastFenceValue = 0;
};
CmdCtxCapture g_cmdCtxCap;
void MockFlushAll(void* self) {
    (void)self;
    ++g_cmdCtxCap.flushAllCalls;
}
int32_t MockWaitForFence(void* self, void* fence, uint64_t value,
                         const SourceLocation* loc) {
    (void)self; (void)loc;
    ++g_cmdCtxCap.waitForFenceCalls;
    g_cmdCtxCap.lastFence = fence;
    g_cmdCtxCap.lastFenceValue = value;
    return static_cast<int32_t>(ComputeStatus::eOk);
}
struct MockCmdCtx {
    void** vtable;
};
struct ComputeCapture {
    int getVkCalls = 0;
    int createCmdListCtxCalls = 0;
    void* ctxToReturn = nullptr;
    int32_t vkQueryResult = 0;
    VkQueueFamilyInfo vkInfoOut{};
};
ComputeCapture g_computeCap;
int32_t MockGetVkQueueFamilyInfo(void* self, void* queue, VkQueueFamilyInfo* out) {
    (void)self; (void)queue;
    ++g_computeCap.getVkCalls;
    if (out != nullptr) {
        *out = g_computeCap.vkInfoOut;
    }
    return g_computeCap.vkQueryResult;
}
int32_t MockCreateCommandListContext(void* self, void* queue, uint32_t count,
                                     ICommandListContext** outCtx,
                                     const char* name) {
    (void)self; (void)queue; (void)count; (void)name;
    ++g_computeCap.createCmdListCtxCalls;
    if (outCtx != nullptr) {
        *outCtx = static_cast<ICommandListContext*>(g_computeCap.ctxToReturn);
    }
    return static_cast<int32_t>(ComputeStatus::eOk);
}
struct MockCompute {
    void** vtable;
};
struct NgxCapture {
    int calls = 0;
    void* lastHandle = nullptr;
    std::string lastName;
};
NgxCapture g_wpCap;
void MockReleaseFeature(void* handle, const char* name) {
    ++g_wpCap.calls;
    g_wpCap.lastHandle = handle;
    g_wpCap.lastName = (name != nullptr) ? name : "";
}
struct MockNgxContext {
    void* pad00;
    void* pad08;
    void (*releaseFeature)(void*, const char*);
};
struct CoreFixture {
    WarpPulseContext* core = nullptr;
    MockCompute compute;
    void* computeVtable[30] = {};
    MockCmdCtx cmdCtx;
    void* cmdCtxVtable[14] = {};
    MockNgxContext wp;
    CoreFixture() {
        core = static_cast<WarpPulseContext*>(::operator new(sizeof(WarpPulseContext)));
        std::memset(core, 0, sizeof(*core));
        gCore = core;
        std::memset(computeVtable, 0, sizeof(computeVtable));
        computeVtable[5]  = reinterpret_cast<void*>(&MockGetVkQueueFamilyInfo);
        computeVtable[29] = reinterpret_cast<void*>(&MockCreateCommandListContext);
        compute.vtable = computeVtable;
        core->compute = reinterpret_cast<ICompute*>(&compute);
        std::memset(cmdCtxVtable, 0, sizeof(cmdCtxVtable));
        cmdCtxVtable[10] = reinterpret_cast<void*>(&MockFlushAll);
        cmdCtxVtable[13] = reinterpret_cast<void*>(&MockWaitForFence);
        cmdCtx.vtable = cmdCtxVtable;
        wp.pad00 = nullptr;
        wp.pad08 = nullptr;
        wp.releaseFeature = &MockReleaseFeature;
        core->wpContext = reinterpret_cast<NgxContext*>(&wp);
        g_computeCap = ComputeCapture{};
        g_cmdCtxCap = CmdCtxCapture{};
        g_wpCap = NgxCapture{};
        gLogEnabled = 0;
        gLogInterface = nullptr;
    }
    ~CoreFixture() {
        ::operator delete(core);
        gCore = nullptr;
    }
};
struct TagChain {
    WarpPulseOptions opts{};
    ViewportHandle vp{};
    void Build(uint64_t structVersion, uint8_t active, uint64_t v2, uint8_t v3,
               uint32_t viewportValue) {
        std::memset(&opts, 0, sizeof(opts));
        std::memset(&vp, 0, sizeof(vp));
        opts.base.next = nullptr;
        opts.base.structType = kWarpPulseOptionsGuid;
        opts.base.structVersion = structVersion;
        opts.warppulseActive = active;
        opts.optionV2Field28 = v2;
        opts.optionV3Field30 = v3;
        vp.base.next = &opts.base;
        vp.base.structType = kViewportHandleGuid;
        vp.base.structVersion = 1;
        vp.value = viewportValue;
    }
};
}
static void TestT1() {
    Section("[T1] wpGetPluginFunction dispatch");
    struct { const char* name; void* fn; } expected[] = {
        {"slOnPluginLoad",         reinterpret_cast<void*>(&slOnPluginLoad)},
        {"slOnPluginShutdown",     reinterpret_cast<void*>(&slOnPluginShutdown)},
        {"slOnPluginStartup",      reinterpret_cast<void*>(&slOnPluginStartup)},
        {"slSetData",              reinterpret_cast<void*>(&slSetData)},
        {"slWarpPulseSetOptions",   reinterpret_cast<void*>(&slWarpPulseSetOptions)},
        {"slWarpPulsePreSubmit",    reinterpret_cast<void*>(&slWarpPulsePreSubmit)},
        {"slIsSupported",          reinterpret_cast<void*>(&slIsSupported)},
        {"slShouldSkipRender",     reinterpret_cast<void*>(&slShouldSkipRender)},
        {"slFreeResources",        reinterpret_cast<void*>(&slFreeResources)},
    };
    for (const auto& e : expected) {
        void* got = wpGetPluginFunction(e.name);
        CHECK(got == e.fn, e.name);
    }
    CHECK(wpGetPluginFunction("slNoSuchFunction") == nullptr, "unknown -> null");
    CHECK(wpGetPluginFunction("") == nullptr, "empty -> null");
}
static void TestT2() {
    Section("[T2] slShouldSkipRender");
    CoreFixture f;
    bool out = true;
    f.core->presentRender = 0;
    int32_t rc = slShouldSkipRender(&out);
    CHECK(rc == 0, "returns 0");
    CHECK(out == true, "presentRender==0 -> skip=true");
    out = true;
    f.core->presentRender = 1;
    rc = slShouldSkipRender(&out);
    CHECK(rc == 0, "returns 0");
    CHECK(out == false, "presentRender==1 -> skip=false");
}
static void TestT3() {
    Section("[T3] slSetData tag walk + options apply");
    CoreFixture f;
    {
        TagChain chain;
        chain.Build(3, 1, 0xDEADBEEFULL, 1, 42);
        chain.vp.base.next = nullptr;
        Result rc = slSetData(reinterpret_cast<const BaseStructure*>(&chain.vp));
        CHECK(rc == Result::eErrorInvalidParameter, "missing Tag A -> 0x14");
    }
    {
        TagChain chain;
        chain.Build(3, 1, 0xDEADBEEFULL, 1, 42);
        chain.opts.base.next = nullptr;
        Result rc = slSetData(reinterpret_cast<const BaseStructure*>(&chain.opts));
        CHECK(rc == Result::eErrorInvalidParameter, "missing Tag B -> 0x14");
    }
    {
        TagChain chain;
        chain.Build(3, 1, 0xDEADBEEFULL, 1, 42);
        Result rc = slSetData(reinterpret_cast<const BaseStructure*>(&chain.vp));
        CHECK(rc == Result::eOk, "valid chain -> eOk");
        CHECK(f.core->options.warppulseActive == 1, "v1 warppulseActive applied");
        CHECK(f.core->optionV2Field28 == 0xDEADBEEFULL, "v2 field applied");
        CHECK(f.core->options.optionV3Field30 == 1, "v3 field applied");
        CHECK(f.core->activeFlag110C == 1u, "activeFlag110C set");
        CHECK(f.core->currentViewport.ptr != nullptr, "currentViewport stored");
        if (f.core->currentViewport.ptr != nullptr) {
            CHECK(f.core->currentViewport.ptr->value == 42u,
                  "viewport value copied");
        }
    }
    {
        TagChain chain;
        chain.Build(1, 0, 0xCAFEBABEULL, 1, 7);
        f.core->optionV2Field28 = 0xAAAA'AAAA'AAAA'AAAAULL; // pre-set sentinel
        f.core->options.optionV3Field30 = 0xEE;
        // slSetData only ever SETS activeFlag110C (when warppulseActive != 0);
        // it has no clear path. Pre-set to 0 so "untouched" is observable.
        f.core->activeFlag110C = 0u;
        Result rc = slSetData(reinterpret_cast<const BaseStructure*>(&chain.vp));
        CHECK(rc == Result::eOk, "v1 chain -> eOk");
        CHECK(f.core->options.warppulseActive == 0, "v1 active=0 applied");
        CHECK(f.core->optionV2Field28 == 0xAAAA'AAAA'AAAA'AAAAULL,
              "v2 NOT applied at structVersion 1");
        CHECK(f.core->options.optionV3Field30 == 0xEE,
              "v3 NOT applied at structVersion 1");
        CHECK(f.core->activeFlag110C == 0u,
              "activeFlag110C NOT set when warppulseActive == 0");
    }
}
static void TestT4() {
    Section("[T4] slWarpPulseSetOptions wrapper");
    CoreFixture f;
    TagChain chain;
    chain.Build(2, 1, 0x1234ULL, 0, 99);
    Result rc = slWarpPulseSetOptions(reinterpret_cast<const ViewportHandle*>(&chain.vp),
                                     reinterpret_cast<const WarpPulseOptions*>(&chain.opts));
    CHECK(rc == Result::eOk, "SetOptions -> eOk");
    CHECK(f.core->options.warppulseActive == 1, "options applied via wrapper");
    CHECK(f.core->optionV2Field28 == 0x1234ULL, "v2 applied (structVersion 2)");
    CHECK(f.core->options.optionV3Field30 == 0, "v3 not applied (structVersion 2)");
    CHECK(f.core->currentViewport.ptr != nullptr, "viewport stored via wrapper");
}
static void TestT5() {
    Section("[T5] slWarpPulsePreSubmit");
    CoreFixture f;
    {
        f.core->asyncMatrixFencePending = 0;
        Result rc = slWarpPulsePreSubmit(reinterpret_cast<void*>(0x1234));
        CHECK(rc == Result::eOk, "pending==0 -> eOk");
        CHECK(g_computeCap.createCmdListCtxCalls == 0, "no context creation");
        CHECK(g_cmdCtxCap.waitForFenceCalls == 0, "no fence wait");
    }
    {
        f.core->asyncMatrixFencePending = 1;
        f.core->gameCmdCtx = nullptr;
        f.core->gameCmdQueue = nullptr;
        Result rc = slWarpPulsePreSubmit(nullptr);
        CHECK(rc == Result::eErrorInvalidParameter, "null queue -> 0x14");
    }
    {
        f.core->asyncMatrixFencePending = 1;
        f.core->gameCmdCtx = nullptr;
        f.core->gameCmdQueue = nullptr;
        f.core->deviceType = RenderAPI::eD3D12;
        f.core->asyncMatrixFence = reinterpret_cast<void*>(0xFACEF0);
        f.core->asyncMatrixFenceValue = 77;
        g_computeCap.ctxToReturn = &f.cmdCtx;
        g_computeCap.vkInfoOut = VkQueueFamilyInfo{};
        void* queue = reinterpret_cast<void*>(0xFACE01);
        Result rc = slWarpPulsePreSubmit(queue);
        CHECK(rc == Result::eOk, "create+wait path -> eOk");
        CHECK(f.core->gameCmdQueue == queue, "non-Vulkan queue stored directly");
        CHECK(g_computeCap.getVkCalls == 0, "no VK queue-family query (D3D12)");
        CHECK(g_computeCap.createCmdListCtxCalls == 1, "context registered once");
        CHECK(f.core->gameCmdCtx == reinterpret_cast<ICommandListContext*>(&f.cmdCtx),
              "gameCmdCtx set by createCommandListContext");
        CHECK(g_cmdCtxCap.waitForFenceCalls == 1, "fence waited on once");
        CHECK(g_cmdCtxCap.lastFence == reinterpret_cast<void*>(0xFACEF0),
              "waitForFence received the async fence");
        CHECK(g_cmdCtxCap.lastFenceValue == 77, "waitForFence received the value");
        CHECK(f.core->asyncMatrixFencePending == 0, "pending cleared");
        CHECK(f.core->asyncMatrixFenceValue == 0, "fence value cleared");
    }
    {
        f.core->asyncMatrixFencePending = 1;
        f.core->gameCmdCtx = nullptr;
        f.core->gameCmdQueue = nullptr;
        f.core->deviceType = RenderAPI::eVulkan;
        g_computeCap.ctxToReturn = &f.cmdCtx;
        g_computeCap.vkQueryResult = 0;
        g_computeCap.vkInfoOut = VkQueueFamilyInfo{};
        g_computeCap.vkInfoOut.flags00 = 0;
        g_computeCap.vkInfoOut.queueFamilyIndex = 3;
        g_computeCap.vkInfoOut.queueIndex = 1;
        void* vkQueue = reinterpret_cast<void*>(0xBADF00D);
        Result rc = slWarpPulsePreSubmit(vkQueue);
        CHECK(rc == Result::eOk, "Vulkan path -> eOk");
        CHECK(g_computeCap.getVkCalls == 1, "VK queue-family queried once");
        CHECK(f.core->gameCmdQueue != nullptr, "descriptor wrapper allocated");
        if (f.core->gameCmdQueue != nullptr) {
            auto* desc = static_cast<VkCommandQueueDesc*>(f.core->gameCmdQueue);
            CHECK(desc->base.structType.lo == kVkCommandQueueMagicGuid.lo &&
                      desc->base.structType.hi == kVkCommandQueueMagicGuid.hi,
                  "wrapper carries the magic GUID");
            CHECK(desc->nativeQueue == vkQueue, "wrapper stores the native queue");
            CHECK(desc->queueType == 2, "queueType == 2");
            CHECK(desc->invertedFlag00 == 1u, "invertedFlag00 == (~flags00)&1");
            CHECK(desc->queueFamilyIndex == 3, "queueFamilyIndex copied");
            CHECK(desc->queueIndex == 1, "queueIndex copied");
        }
        CHECK(g_computeCap.createCmdListCtxCalls == 2, "context registered (2nd)");
        CHECK(g_cmdCtxCap.waitForFenceCalls == 2, "fence waited on (2nd)");
    }
}
static void TestT6() {
    Section("[T6] slFreeResources");
    CoreFixture f;
    {
        f.core->wpFeatureHandle = nullptr;
        Result rc = slFreeResources();
        CHECK(rc == Result::eOk, "null handle -> eOk");
        CHECK(g_cmdCtxCap.flushAllCalls == 0, "no flushes");
        CHECK(g_wpCap.calls == 0, "no WP release");
    }
    {
        f.core->wpFeatureHandle = reinterpret_cast<void*>(0xC0FFEE0);
        f.core->gameCmdCtx = reinterpret_cast<ICommandListContext*>(&f.cmdCtx);
        f.core->evalCmdCtx = reinterpret_cast<ICommandListContext*>(&f.cmdCtx);
        f.core->presentCmdCtx = reinterpret_cast<ICommandListContext*>(&f.cmdCtx);
        Result rc = slFreeResources();
        CHECK(rc == Result::eOk, "release path -> eOk");
        CHECK(g_cmdCtxCap.flushAllCalls == 3, "flushAll x3 (game/eval/present)");
        CHECK(g_wpCap.calls == 1, "releaseFeature called once");
        CHECK(g_wpCap.lastHandle == reinterpret_cast<void*>(0xC0FFEE0),
              "releaseFeature received the handle");
        CHECK(g_wpCap.lastName == "wp.warppulse", "releaseFeature tag");
        CHECK(f.core->wpFeatureHandle == nullptr, "handle cleared");
    }
}
namespace {
struct MockParamsTable {
    void** vtable;
    std::map<std::string, void*> entries;
};
bool MockGetPointerParam(IParameters* self, const char* key, void** outVal) {
    auto* tbl = reinterpret_cast<MockParamsTable*>(self);
    auto it = tbl->entries.find(key != nullptr ? key : "");
    if (it == tbl->entries.end()) {
        return false;
    }
    if (outVal != nullptr) {
        *outVal = it->second;
    }
    return true;
}
void* g_paramsVtable[8] = {
    nullptr, nullptr, nullptr, nullptr,
    nullptr, nullptr, nullptr,
    reinterpret_cast<void*>(&MockGetPointerParam),
};
struct MockKeyboard {
    void** vtable;
};
int g_kbRegisterCalls = 0;
std::vector<std::string> g_kbKeys;
void MockRegisterKey(IKeyboard* , const char* keyName, const VirtKey* ) {
    ++g_kbRegisterCalls;
    g_kbKeys.emplace_back(keyName != nullptr ? keyName : "");
}
void* g_kbVtable[1] = { reinterpret_cast<void*>(&MockRegisterKey) };
struct MockNgxParamsObj {
    void** vtable;
};
std::map<std::string, void*> g_wpPtrParams;
std::map<std::string, uint32_t> g_wpUIntParams;
void MockNgxSetVoidPtr(NgxParams* , const char* key, void* val) {
    g_wpPtrParams[key != nullptr ? key : ""] = val;
}
void MockNgxSetUInt(NgxParams* , const char* key, uint32_t val) {
    g_wpUIntParams[key != nullptr ? key : ""] = val;
}
void* g_wpParamsVtable[5] = {
    reinterpret_cast<void*>(&MockNgxSetVoidPtr),
    nullptr, nullptr, nullptr,
    reinterpret_cast<void*>(&MockNgxSetUInt),
};
struct FullNgxCapture {
    int createCalls = 0;
    int releaseCalls = 0;
    int evalCalls = 0;
    bool createReturns = true;
    void* handleToAssign = reinterpret_cast<void*>(0xBEEF01);
    void* lastEvalCmdList = nullptr;
};
FullNgxCapture g_fullNgxCap;
bool MockFullCreateFeature(void* , uint32_t ,
                           void** outHandle, const char* ) {
    ++g_fullNgxCap.createCalls;
    if (!g_fullNgxCap.createReturns) {
        return false;
    }
    if (outHandle != nullptr) {
        *outHandle = g_fullNgxCap.handleToAssign;
    }
    return true;
}
void MockFullReleaseFeature(void* , const char* ) {
    ++g_fullNgxCap.releaseCalls;
}
void MockFullEvaluateFeature(void* cmdList, void* , const char* ) {
    ++g_fullNgxCap.evalCalls;
    g_fullNgxCap.lastEvalCmdList = cmdList;
}
struct FullMockNgxContext {
    NgxParams* params;
    bool (*createFeature)(void*, uint32_t, void**, const char*);
    void (*releaseFeature)(void*, const char*);
    void (*evaluateFeature)(void*, void*, const char*);
};
struct FullComputeCapture {
    int createFenceCalls = 0;
    int createBufferCalls = 0;
    int destroyFenceCalls = 0;
    int destroyResourceCalls = 0;
    int destroyQueueCalls = 0;
    int destroyCmdCtxCalls = 0;
    int mapCalls = 0;
    int unmapCalls = 0;
    int signalFenceCalls = 0;
    uint64_t lastSignalVal = 0;
    int pclMarkerCalls = 0;
    int releaseObj80Calls = 0;
    Float4 mappedStorage[8]{};
    ComputeStatus createFenceRet = ComputeStatus::eOk;
};
FullComputeCapture g_fullCompCap;
ComputeStatus MockFullCreateBuffer(ICompute*, const ResourceDescription*, void** outRes, const char*) {
    ++g_fullCompCap.createBufferCalls;
    if (outRes) *outRes = reinterpret_cast<void*>(0xB0FF01);
    return ComputeStatus::eOk;
}
ComputeStatus MockFullCreateFence(ICompute*, uint32_t, uint64_t, void** outFence, const char*) {
    ++g_fullCompCap.createFenceCalls;
    if (g_fullCompCap.createFenceRet != ComputeStatus::eOk) return g_fullCompCap.createFenceRet;
    if (outFence) *outFence = reinterpret_cast<void*>(0xFECE01);
    return ComputeStatus::eOk;
}
ComputeStatus MockFullDestroyFence(ICompute*, void** fence) {
    ++g_fullCompCap.destroyFenceCalls;
    if (fence) *fence = nullptr;
    return ComputeStatus::eOk;
}
ComputeStatus MockFullDestroyResource(ICompute*, void*, uint32_t) {
    ++g_fullCompCap.destroyResourceCalls;
    return ComputeStatus::eOk;
}
ComputeStatus MockFullDestroyQueue(ICompute*, void*) {
    ++g_fullCompCap.destroyQueueCalls;
    return ComputeStatus::eOk;
}
ComputeStatus MockFullDestroyCmdCtx(ICompute*, ICommandListContext*) {
    ++g_fullCompCap.destroyCmdCtxCalls;
    return ComputeStatus::eOk;
}
ComputeStatus MockFullMapResource(ICompute*, void*, void*, void** outPtr, uint32_t, uint64_t, uint64_t) {
    ++g_fullCompCap.mapCalls;
    if (outPtr) *outPtr = g_fullCompCap.mappedStorage;
    return ComputeStatus::eOk;
}
ComputeStatus MockFullUnmapResource(ICompute*, void*, void*, uint32_t) {
    ++g_fullCompCap.unmapCalls;
    return ComputeStatus::eOk;
}
ComputeStatus MockFullSignalCpuFence(ICompute*, void*, uint64_t val) {
    ++g_fullCompCap.signalFenceCalls;
    g_fullCompCap.lastSignalVal = val;
    return ComputeStatus::eOk;
}
void MockFullSetPclMarker(ICompute*, uint32_t, int32_t) {
    ++g_fullCompCap.pclMarkerCalls;
}
ComputeStatus MockFullReleaseObj80(ICompute*, void*) {
    ++g_fullCompCap.releaseObj80Calls;
    return ComputeStatus::eOk;
}
void* g_fullComputeVtable[96] = {};
void InitFullComputeVtable() {
    std::memset(g_fullComputeVtable, 0, sizeof(g_fullComputeVtable));
    g_fullComputeVtable[0x088 / 8] = reinterpret_cast<void*>(&MockFullCreateBuffer);
    g_fullComputeVtable[0x098 / 8] = reinterpret_cast<void*>(&MockFullCreateFence);
    g_fullComputeVtable[0x0B0 / 8] = reinterpret_cast<void*>(&MockFullDestroyFence);
    g_fullComputeVtable[0x0B8 / 8] = reinterpret_cast<void*>(&MockFullDestroyResource);
    g_fullComputeVtable[0x0E0 / 8] = reinterpret_cast<void*>(&MockFullDestroyQueue);
    g_fullComputeVtable[0x0F0 / 8] = reinterpret_cast<void*>(&MockFullDestroyCmdCtx);
    g_fullComputeVtable[0x1D8 / 8] = reinterpret_cast<void*>(&MockFullMapResource);
    g_fullComputeVtable[0x1E0 / 8] = reinterpret_cast<void*>(&MockFullUnmapResource);
    g_fullComputeVtable[0x270 / 8] = reinterpret_cast<void*>(&MockFullSignalCpuFence);
    g_fullComputeVtable[0x298 / 8] = reinterpret_cast<void*>(&MockFullSetPclMarker);
    g_fullComputeVtable[0x2E8 / 8] = reinterpret_cast<void*>(&MockFullReleaseObj80);
}
int g_regEvalCalls = 0;
uint32_t g_regEvalFeature = 0;
PFunBeginEvaluate g_regEvalBegin = nullptr;
PFunEndEvaluate g_regEvalEnd = nullptr;
void MockRegisterEvaluateCallbacks(uint32_t featureId, PFunBeginEvaluate b, PFunEndEvaluate e) {
    ++g_regEvalCalls;
    g_regEvalFeature = featureId;
    g_regEvalBegin = b;
    g_regEvalEnd = e;
}
int g_pclStatsCalls = 0;
void MockSetPclStatsMarker(uint32_t , int32_t ) {
    ++g_pclStatsCalls;
}
}
static void TestT7() {
    Section("[T7] slOnPluginLoad ()");
    gStubHooks = StubHooks{};
    gPluginLoaded = 0;
    gPluginContext = nullptr;
    gCore = nullptr;
    MockParamsTable params{g_paramsVtable, {}};
    const char* outJson = nullptr;
    gStubHooks.onPluginCoreLoad = [](PluginContext*, const char*, const char*) -> bool {
        return false;
    };
    bool okFail = slOnPluginLoad(reinterpret_cast<IParameters*>(&params), "{}", &outJson);
    CHECK(!okFail, "PluginCore_OnLoad false -> slOnPluginLoad returns false");
    CHECK(gPluginLoaded == 0, "gPluginLoaded remains 0 on failure");
    ::operator delete(gPluginContext->extConfig);
    ::operator delete(gPluginContext->loaderJSON);
    ::operator delete(gPluginContext->pluginJSON);
    ::operator delete(gPluginContext);
    ::operator delete(gCore);
    gPluginContext = nullptr;
    gCore = nullptr;
    gStubHooks = StubHooks{};
    int jsonSetCalls = 0;
    gStubHooks.onJsonSetStringPath = [](JsonValue*, const char*, const char*) {
    };
    (void)jsonSetCalls;
    bool ok = slOnPluginLoad(reinterpret_cast<IParameters*>(&params), "{}", &outJson);
    CHECK(ok, "slOnPluginLoad returns true");
    CHECK(gPluginLoaded == 1, "gPluginLoaded set to 1");
    CHECK(gPluginContext != nullptr, "gPluginContext allocated");
    CHECK(gCore != nullptr, "gCore allocated");
    CHECK(gPluginContext->apiVersionMajor == 2u && gPluginContext->apiVersionMinor == 12u,
          "API version 2.12");
    CHECK(std::strcmp(gPluginContext->pluginName.c_str(), "wp.warppulse") == 0,
          "pluginName == wp.warppulse");
    CHECK(outJson != nullptr, "pluginJSON output populated");
    PluginContext* prevCtx = gPluginContext;
    bool ok2 = slOnPluginLoad(reinterpret_cast<IParameters*>(&params), "{}", &outJson);
    CHECK(ok2 && gPluginContext == prevCtx, "second slOnPluginLoad reuses context");
    ::operator delete(gPluginContext->extConfig);
    ::operator delete(gPluginContext->loaderJSON);
    ::operator delete(gPluginContext->pluginJSON);
    ::operator delete(gPluginContext);
    ::operator delete(gCore);
    gPluginContext = nullptr;
    gCore = nullptr;
    gPluginLoaded = 0;
}
static void TestT8() {
    Section("[T8] slOnPluginStartup ()");
    InitFullComputeVtable();
    gStubHooks = StubHooks{};
    g_fullCompCap = FullComputeCapture{};
    g_regEvalCalls = 0;
    g_kbRegisterCalls = 0;
    g_kbKeys.clear();
    PluginContext pctx{};
    WarpPulseContext lctx{};
    gPluginContext = &pctx;
    gCore = &lctx;
    MockParamsTable params{g_paramsVtable, {}};
    pctx.parameters = reinterpret_cast<IParameters*>(&params);
    MockKeyboard kb{g_kbVtable};
    gKeyboardInterface = reinterpret_cast<IKeyboard*>(&kb);
    gStubHooks.onPluginCoreStartup = [](PluginContext*, const char*) -> int32_t { return 1; };
    CHECK(!slOnPluginStartup("{}", reinterpret_cast<void*>(0x1)), "core status 1 -> false");
    CHECK(pctx.device == reinterpret_cast<void*>(0x1), "device stored");
    gStubHooks.onPluginCoreStartup = [](PluginContext*, const char*) -> int32_t { return 2; };
    CHECK(slOnPluginStartup("{}", reinterpret_cast<void*>(0x2)), "core status 2 -> true");
    gStubHooks.onPluginCoreStartup = nullptr;
    CHECK(!slOnPluginStartup("{}", reinterpret_cast<void*>(0x3)), "missing wpContext -> false");
    MockNgxParamsObj wpParamsObj{g_wpParamsVtable};
    FullMockNgxContext wp{reinterpret_cast<NgxParams*>(&wpParamsObj),
                           &MockFullCreateFeature, &MockFullReleaseFeature,
                           &MockFullEvaluateFeature};
    MockCompute comp{g_fullComputeVtable};
    params.entries["wp.param.global.wpContext"] = &wp;
    params.entries["wp.param.pcl.setPCLStatsMarker"] = reinterpret_cast<void*>(&MockSetPclStatsMarker);
    params.entries["wp.param.common.computeAPI"] = &comp;
    params.entries["wp.param.common.registerEvaluateCallbacks"] =
        reinterpret_cast<void*>(&MockRegisterEvaluateCallbacks);
    static uint8_t s_numNode = 5u;
    static uint32_t s_devType = 1u;
    gStubHooks.onJsonAtKey = [](const JsonValue*, const char*) -> const uint8_t* { return &s_numNode; };
    gStubHooks.onJsonGetUInt32 = [](const uint8_t*, uint32_t* out) { *out = s_devType; };
    bool okD3D12 = slOnPluginStartup("{}", reinterpret_cast<void*>(0xD3D12));
    CHECK(okD3D12, "D3D12 startup returns true");
    CHECK(g_regEvalCalls == 1 && g_regEvalFeature == kFeatureWarpPulse,
          "registered evaluate callbacks for feature 6");
    CHECK(g_regEvalBegin == &WarpPulse_BeginEvaluation, "begin eval callback matches");
    CHECK(g_fullCompCap.createFenceCalls == 1, "asyncMatrixFence created");
    CHECK(g_fullCompCap.createBufferCalls == 1, "asyncMatrixBuffer created");
    CHECK(g_fullCompCap.mapCalls == 1, "asyncMatrixBuffer mapped");
    CHECK(g_fullCompCap.mappedStorage[0].x == 1.0f && g_fullCompCap.mappedStorage[4].x == 1.0f &&
          g_fullCompCap.mappedStorage[7].w == 1.0f,
          "two 4x4 identity matrices written to mapped buffer");
    CHECK(lctx.asyncMatrixWatcher != nullptr, "asyncMatrixWatcher thread created");
    CHECK(g_kbRegisterCalls == 3 && g_kbKeys.size() == 3, "3 debug hotkeys registered");
    CHECK(g_kbKeys[0] == "show-debug-ui" && g_kbKeys[1] == "warppulse-active" &&
          g_kbKeys[2] == "present-render", "hotkey names match");
    ::operator delete(lctx.asyncMatrixWatcher);
    ::operator delete(lctx.hotkeys.first);
    gPluginContext = nullptr;
    gCore = nullptr;
    gKeyboardInterface = nullptr;
    gStubHooks = StubHooks{};
}
static void TestT9() {
    Section("[T9] slOnPluginShutdown ()");
    InitFullComputeVtable();
    gStubHooks = StubHooks{};
    g_fullCompCap = FullComputeCapture{};
    g_fullNgxCap = FullNgxCapture{};
    g_cmdCtxCap = CmdCtxCapture{};
    g_regEvalCalls = 0;
    static int s_flushCalls = 0;
    static int s_clearBufCalls = 0;
    s_flushCalls = 0;
    s_clearBufCalls = 0;
    gStubHooks.onWorkerThreadFlush = [](WorkerThread*) -> bool { ++s_flushCalls; return false; };
    gStubHooks.onClearBuffers = [](WarpPulseContext*) { ++s_clearBufCalls; };
    PluginContext pctx{};
    SsoStringAssign(&pctx.pluginName, "wp.warppulse", 11);
    pctx.extConfig  = static_cast<JsonValue*>(::operator new(16));
    pctx.loaderJSON = static_cast<JsonValue*>(::operator new(16));
    pctx.pluginJSON = static_cast<JsonValue*>(::operator new(16));
    WarpPulseContext lctx{};
    MockCompute comp{g_fullComputeVtable};
    MockNgxParamsObj wpParamsObj{g_wpParamsVtable};
    FullMockNgxContext wp{reinterpret_cast<NgxParams*>(&wpParamsObj),
                           &MockFullCreateFeature, &MockFullReleaseFeature,
                           &MockFullEvaluateFeature};
    void* cmdVtbl[14] = {};
    cmdVtbl[10] = reinterpret_cast<void*>(&MockFlushAll);
    MockCmdCtx cmd{cmdVtbl};
    lctx.compute = reinterpret_cast<ICompute*>(&comp);
    lctx.wpContext = reinterpret_cast<NgxContext*>(&wp);
    lctx.registerEvaluateCallbacks = &MockRegisterEvaluateCallbacks;
    lctx.computeObject80 = reinterpret_cast<void*>(0x80);
    lctx.fence1158 = reinterpret_cast<void*>(0x1158);
    lctx.asyncMatrixWatcher = static_cast<WorkerThread*>(::operator new(0x138));
    lctx.asyncMatrixFence = reinterpret_cast<void*>(0x1170);
    lctx.asyncMatrixBuffer = reinterpret_cast<void*>(0x1160);
    lctx.asyncMatrixMappedPtr = reinterpret_cast<void*>(0x1168);
    lctx.gameCmdCtx = reinterpret_cast<ICommandListContext*>(&cmd);
    lctx.gameCmdQueue = reinterpret_cast<void*>(0x9001);
    lctx.deviceType = RenderAPI::eVulkan;
    lctx.wpFeatureHandle = reinterpret_cast<void*>(0x1060);
    lctx.evalThread = reinterpret_cast<WorkerThread*>(0xE001);
    lctx.presentThread = reinterpret_cast<WorkerThread*>(0xE002);
    gPluginContext = &pctx;
    gCore = &lctx;
    slOnPluginShutdown();
    CHECK(pctx.extConfig == nullptr && pctx.loaderJSON == nullptr && pctx.pluginJSON == nullptr,
          "all 3 JSON objects freed and nulled");
    CHECK(g_regEvalCalls == 1 && g_regEvalBegin == nullptr && g_regEvalEnd == nullptr,
          "evaluate callbacks unregistered");
    CHECK(s_flushCalls == 3, "flushed evalThread, presentThread, and asyncMatrixWatcher");
    CHECK(s_clearBufCalls == 1, "ClearBuffers called once");
    CHECK(g_fullCompCap.releaseObj80Calls == 1 && lctx.computeObject80 == nullptr,
          "computeObject80 released");
    CHECK(g_fullCompCap.signalFenceCalls == 1 &&
          g_fullCompCap.lastSignalVal == 0xFFFFFFFFFFFFFFFFULL,
          "asyncMatrixFence signalled UINT64_MAX");
    CHECK(g_fullCompCap.destroyFenceCalls == 2 && lctx.asyncMatrixFence == nullptr,
          "both fences destroyed");
    CHECK(g_fullCompCap.unmapCalls == 1 && g_fullCompCap.destroyResourceCalls == 1 &&
          lctx.asyncMatrixBuffer == nullptr, "asyncMatrixBuffer unmapped & destroyed");
    CHECK(g_cmdCtxCap.flushAllCalls == 1 && g_fullCompCap.destroyCmdCtxCalls == 1,
          "gameCmdCtx flushed & destroyed");
    CHECK(g_fullCompCap.destroyQueueCalls == 1 && lctx.gameCmdQueue == nullptr,
          "Vulkan gameCmdQueue destroyed");
    CHECK(g_fullNgxCap.releaseCalls == 1 && lctx.wpFeatureHandle == nullptr,
          "WP feature released");
    CHECK(lctx.evalThread == nullptr && lctx.presentThread == nullptr,
          "worker thread pointers cleared");
    gPluginContext = nullptr;
    gCore = nullptr;
    gStubHooks = StubHooks{};
}
static void TestT10() {
    Section("[T10] FlushThreads & AsyncMatrixWatchdog_Tick");
    InitFullComputeVtable();
    gStubHooks = StubHooks{};
    g_fullCompCap = FullComputeCapture{};
    static int s_flushCount = 0;
    s_flushCount = 0;
    gStubHooks.onWorkerThreadFlush = [](WorkerThread*) -> bool {
        ++s_flushCount;
        return true;
    };
    WarpPulseContext lctx{};
    MockCompute comp{g_fullComputeVtable};
    lctx.compute = reinterpret_cast<ICompute*>(&comp);
    lctx.evalThread = reinterpret_cast<WorkerThread*>(0x1);
    lctx.presentThread = reinterpret_cast<WorkerThread*>(0x2);
    FlushThreads(&lctx);
    CHECK(s_flushCount == 2, "FlushThreads flushed both eval and present threads");
    static int64_t s_nowTicks = 0;
    static int s_sleepCalls = 0;
    gStubHooks.onQueryPerfFrequency = []() -> int64_t { return 10000000LL; };
    gStubHooks.onQueryPerfCounter   = []() -> int64_t { return s_nowTicks; };
    gStubHooks.onXtimeGetTicks      = []() -> int64_t { return s_nowTicks; };
    gStubHooks.onThrdSleepUntil     = [](int64_t sec, int32_t nsec) {
        ++s_sleepCalls;
        s_nowTicks = (sec * 1000000000LL + nsec) / 100LL;
    };
    lctx.asyncMatrixFence = reinterpret_cast<void*>(0xFECE);
    lctx.asyncMatrixSignalTimestampMs = 1000;
    lctx.asyncMatrixWatchdogPending = 1;
    s_nowTicks = 1050LL * 10000LL;
    s_sleepCalls = 0;
    AsyncMatrixWatchdog_Tick(&lctx);
    CHECK(g_fullCompCap.signalFenceCalls == 0, "fresh signal (50ms) does not trip watchdog");
    CHECK(lctx.asyncMatrixWatchdogPending == 1, "watchdogPending stays 1");
    CHECK(s_sleepCalls == 1, "watchdog slept 50ms period");
    s_nowTicks = 1150LL * 10000LL;
    s_sleepCalls = 0;
    AsyncMatrixWatchdog_Tick(&lctx);
    CHECK(g_fullCompCap.signalFenceCalls == 1 &&
          g_fullCompCap.lastSignalVal == 0xFFFFFFFFFFFFFFFFULL,
          "stale signal (150ms) trips watchdog and signals UINT64_MAX");
    CHECK(lctx.asyncMatrixWatchdogPending == 0, "watchdogPending cleared to 0");
    CHECK(s_sleepCalls == 1, "watchdog slept after signalling");
    gStubHooks = StubHooks{};
}
static void TestT11() {
    Section("[T11] BeginEvaluation, EvaluateWarpPulse & UpdateEmbeddedJson");
    InitFullComputeVtable();
    gStubHooks = StubHooks{};
    g_fullCompCap = FullComputeCapture{};
    g_fullNgxCap = FullNgxCapture{};
    g_wpPtrParams.clear();
    g_wpUIntParams.clear();
    g_pclStatsCalls = 0;
    WarpPulseContext lctx{};
    PluginContext pctx{};
    gCore = &lctx;
    gPluginContext = &pctx;
    MockParamsTable params{g_paramsVtable, {}};
    pctx.parameters = reinterpret_cast<IParameters*>(&params);
    MockCompute comp{g_fullComputeVtable};
    lctx.compute = reinterpret_cast<ICompute*>(&comp);
    MockNgxParamsObj wpParamsObj{g_wpParamsVtable};
    FullMockNgxContext wp{reinterpret_cast<NgxParams*>(&wpParamsObj),
                           &MockFullCreateFeature, &MockFullReleaseFeature,
                           &MockFullEvaluateFeature};
    lctx.wpContext = reinterpret_cast<NgxContext*>(&wp);
    ViewportHandle vp{};
    vp.value = 3u;
    lctx.currentViewport.ptr = &vp;
    static uint32_t s_resW = 1920u, s_resH = 1080u;
    gStubHooks.onCommonResourceFetch = [](CommonResourceQuery* out, ICompute*,
                                          uint32_t, uint32_t, uint32_t, bool,
                                          const void*, uint32_t) {
        out->width = s_resW;
        out->height = s_resH;
    };
    uint32_t frameToken[2] = {0u, 10u};
    uint32_t rc1 = WarpPulse_BeginEvaluation(reinterpret_cast<void*>(0xC1), frameToken, nullptr);
    CHECK(rc1 == 0u, "BeginEvaluation initial create -> 0");
    CHECK(g_fullNgxCap.createCalls == 1 && lctx.wpFeatureHandle != nullptr, "WP feature created");
    CHECK(g_wpUIntParams["WarpPulse.Output.Width"] == 1920u &&
          g_wpUIntParams["WarpPulse.Output.Height"] == 1080u, "WP output dimensions set");
    uint32_t rc2 = WarpPulse_BeginEvaluation(reinterpret_cast<void*>(0xC1), frameToken, nullptr);
    CHECK(rc2 == 0u && g_fullNgxCap.createCalls == 1, "same size skips recreate");
    s_resW = 2560u; s_resH = 1440u;
    uint32_t rc3 = WarpPulse_BeginEvaluation(reinterpret_cast<void*>(0xC1), frameToken, nullptr);
    CHECK(rc3 == 0u && g_fullNgxCap.releaseCalls == 1 && g_fullNgxCap.createCalls == 2,
          "larger resolution recreates WP feature");
    static int s_predictCamRegCalls = 0;
    s_predictCamRegCalls = 0;
    auto mockRegCam = +[](void (*)(uint32_t, const void*)) { ++s_predictCamRegCalls; };
    auto mockPredictGetData = +[](PredictInternalSharedData* out, void*) -> int32_t {
        out->fnSlot20 = reinterpret_cast<void*>(0xA8);
        out->fnSlot28 = reinterpret_cast<void*>(0xB0);
        out->fnSlot40 = reinterpret_cast<void*>(0x0);
        return 0;
    };
    (void)mockRegCam;
    void* cmdLists[1] = { reinterpret_cast<void*>(0xC0D1) };
    Result evFail = EvaluateWarpPulse(nullptr, 1u, 42, cmdLists);
    CHECK(evFail == Result::eErrorInvalidIntegration, "missing Predict shared data -> 0x26");
    params.entries["wp.param.predict.getData"] = reinterpret_cast<void*>(mockPredictGetData);
    lctx.setPclStatsMarker = reinterpret_cast<void*>(&MockSetPclStatsMarker);
    lctx.deviceType = RenderAPI::eD3D12;
    uint8_t fakeMatBuf[0x30]{};
    void* nativeMatPtr = reinterpret_cast<void*>(0x123456);
    std::memcpy(fakeMatBuf + 0x28, &nativeMatPtr, sizeof(void*));
    lctx.asyncMatrixBuffer = fakeMatBuf;
    uint8_t fakeOutBuf[0x30]{};
    void* nativeOutPtr = reinterpret_cast<void*>(0x654321);
    std::memcpy(fakeOutBuf + 0x28, &nativeOutPtr, sizeof(void*));
    lctx.outputResource1150 = fakeOutBuf;
    lctx.asyncMatrixWatchdogPending = 1;
    Result evOk = EvaluateWarpPulse(nullptr, 1u, 42, cmdLists);
    CHECK(evOk == Result::eOk, "EvaluateWarpPulse -> eOk");
    CHECK(lctx.predictSharedFnA8 == reinterpret_cast<void*>(0xA8), "Predict shared fn stored");
    CHECK(g_wpPtrParams["WarpPulse.MatrixBuffer"] == nativeMatPtr, "MatrixBuffer bound");
    CHECK(g_wpPtrParams["Output"] == nativeOutPtr, "Output bound");
    CHECK(g_fullNgxCap.evalCalls == 1 && g_fullNgxCap.lastEvalCmdList == cmdLists[0],
          "WP evaluateFeature called");
    CHECK(lctx.asyncMatrixFencePending == 1 && lctx.asyncMatrixFenceValue == 43u,
          "asyncMatrixFence armed for frameId + 1 (43)");
    CHECK(g_pclStatsCalls == 4 && g_fullCompCap.pclMarkerCalls == 4,
          "4 PCL markers emitted (0x10, 0x12, 0x13, 0x0F)");
    static int s_wpReqCalls = 0;
    static int s_updCommonCalls = 0;
    static int s_vkListCalls = 0;
    s_wpReqCalls = 0; s_updCommonCalls = 0; s_vkListCalls = 0;
    auto mockNgxReq = +[](uint32_t fid, FeatureRequirementsDesc* desc) -> bool {
        ++s_wpReqCalls;
        return fid == 0x0Fu && desc->minArch == 0x160u && desc->minOsBuild == 0x4A61u;
    };
    auto mockUpdCommon = +[](JsonValue*, const FeatureRequirementsDesc*) { ++s_updCommonCalls; };
    params.entries["wp.param.common.WPGetFeatureRequirements"] = reinterpret_cast<void*>(mockNgxReq);
    params.entries["wp.param.common.updateCommonEmbeddedJSONConfig"] = reinterpret_cast<void*>(mockUpdCommon);
    static uint8_t s_maskNode = 5u;
    gStubHooks.onJsonHasKey = [](const JsonValue*, const char* k) -> bool {
        return std::strcmp(k, "supportedAdapters") == 0;
    };
    gStubHooks.onJsonAtKey = [](const JsonValue*, const char*) -> const uint8_t* { return &s_maskNode; };
    gStubHooks.onJsonGetUInt32 = [](const uint8_t*, uint32_t* out) { *out = 1u; };
    gStubHooks.onJsonSetStringListPath = [](JsonValue*, const char*, const char* const*, size_t) {
        ++s_vkListCalls;
    };
    UpdateEmbeddedJson(nullptr);
    CHECK(s_wpReqCalls == 1 && s_updCommonCalls == 1, "UpdateEmbeddedJson queried WP requirements");
    CHECK(lctx.supportedAdaptersMask == 1u, "supportedAdaptersMask populated");
    CHECK(s_vkListCalls == 2, "VK instance (3) + device (10) extension lists written");
    gPluginContext = nullptr;
    gCore = nullptr;
    gStubHooks = StubHooks{};
}
namespace sl::warppulse {
int32_t WarpPulseDllMain(void* hinstDLL, uint32_t fdwReason);
}
static void TestT12() {
    Section("[T12] WarpPulseDllMain () detach cleanup");
    gStubHooks = StubHooks{};
    auto* dummyPlug = new PluginContext{};
    auto* dummyCore = new WarpPulseContext{};
    gPluginContext = dummyPlug;
    gCore = dummyCore;
    gPluginLoaded = 1u;
    CHECK(WarpPulseDllMain(nullptr, 1u) == 1, "WarpPulseDllMain ATTACH returns 1");
    CHECK(gPluginContext == dummyPlug && gCore == dummyCore,
          "ATTACH leaves gPluginContext & gCore intact");
    gPluginLoaded = 0u;
    CHECK(WarpPulseDllMain(nullptr, 0u) == 1, "WarpPulseDllMain DETACH (unloaded) returns 1");
    CHECK(gPluginContext == dummyPlug && gCore == dummyCore,
          "DETACH with gPluginLoaded==0 leaves globals intact");
    gPluginLoaded = 1u;
    CHECK(WarpPulseDllMain(nullptr, 0u) == 1, "WarpPulseDllMain DETACH (loaded) returns 1");
    CHECK(gPluginContext == nullptr && gCore == nullptr,
          "DETACH with gPluginLoaded==1 deletes & nulls gPluginContext and gCore");
    gPluginLoaded = 0u;
    gStubHooks = StubHooks{};
}
int main() {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    std::printf("================================================================\n");
    std::printf("warppulse_warp_tests — Release-2 plugin implementation (wp.warppulse)\n");
    std::printf("================================================================\n");
    TestT1();
    TestT2();
    TestT3();
    TestT4();
    TestT5();
    TestT6();
    TestT7();
    TestT8();
    TestT9();
    TestT10();
    TestT11();
    TestT12();
    std::printf("\n================================================================\n");
    std::printf("%d checks, %d failures\n", g_checks, g_failures);
    if (g_failures == 0) {
        std::printf("ALL TESTS PASSED\n");
    } else {
        std::printf("FAILURES PRESENT\n");
    }
    std::printf("================================================================\n");
    return g_failures == 0 ? 0 : 1;
}
