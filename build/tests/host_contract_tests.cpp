#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <functional>
#include <new>
#include <string>
#include <utility>
#include <vector>
#include "warppulse_types.h"
#include "warppulse_params.h"
#include "warppulse_interfaces.h"
#include "warppulse_registry.h"
#include "warppulse_matrix.h"
namespace warppulse::wp {
uint32_t   gInstanceCounter = 0x1000;
RegistryBase gAppRegistry   = {};
uint64_t   gAppKeyCounter   = 0;
using TelemetryEvaluateFn = void (*)(const void* handleKey, const void* record);
extern TelemetryEvaluateFn g_telemetryEvaluateCallback;
}
namespace warppulse::wp {
WPWarpPulseCore* WPWarpPulseCore_ctor(WPWarpPulseCore* core, uint32_t deviceType);
WarpPulseFeatureEntry* FeatureState_ctor(WarpPulseFeatureEntry* entry);
FeatureLookupResult* FeatureRegistry_LookupOrCreate(WPWarpPulseCore* core,
                                                    FeatureLookupResult* out,
                                                    const FeatureRegistryKey* key);
void FeatureRegistry_Grow(WPWarpPulseCore* core, uint64_t requestedCount);
void FeatureRegistry_Clear(RegistryBase* registry);
void FeatureRegistry_Destroy(RegistryBase* registry);
void* FeatureRegistry_FindByHandle(void* appObject);
AppLookupResult* AppRegistry_LookupOrCreate(RegistryBase* registry,
                                            AppLookupResult* out,
                                            const uint8_t* key);
void AppRegistry_Grow(RegistryBase* registry, uint64_t requestedCount);
HandleLookupResult* HandleRegistry_Insert(RegistryBase* registry,
                                          HandleLookupResult* out,
                                          const uint32_t* key);
void HandleRegistry_Grow(RegistryBase* registry, uint64_t requestedCount);
uint64_t GetOrCreateAppKey(void* appObject);
uint32_t WPWarpPulse_CreateFeature(WPWarpPulseCore* core,
                                   uint32_t appField48,
                                   uint32_t featureId,
                                   void* hostParameters,
                                   WPParameter* pParams,
                                   FeatureHandle* outHandle);
uint32_t WPWarpPulse_ReleaseFeature(WPWarpPulseCore* core,
                                    const FeatureRegistryKey* key);
struct ResourceSubrectPair {
    void*   resource;
    Subrect subrect;
};
static_assert(sizeof(ResourceSubrectPair) == 24, "resource+subrect pair 24 B");
uint32_t WPWarpPulse_SanitizeResourceExtent(WPWarpPulseCore* core,
                                            LaunchService* service,
                                            ResourceSubrectPair* resourceSubrect,
                                            RoleNameSso* roleName);
uint32_t WPWarpPulse_EvaluateFeature(WPWarpPulseCore* core, void* hostParams,
                                     const FeatureRegistryKey* handleKey,
                                     WPParameter* params);
}
namespace {
using namespace warppulse::wp;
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
void MatIdentity(float m[16]) {
    std::memcpy(m, kIdentityMatrix, sizeof(kIdentityMatrix));
}
void MatRotZ(float m[16], float degrees) {
    const float r = degrees * (3.14159265358979323846f / 180.0f);
    const float c = std::cosf(r);
    const float s = std::sinf(r);
    m[0] = c;  m[1] = -s; m[2] = 0; m[3] = 0;
    m[4] = s;  m[5] = c;  m[6] = 0; m[7] = 0;
    m[8] = 0;  m[9] = 0;  m[10] = 1; m[11] = 0;
    m[12] = 0; m[13] = 0; m[14] = 0; m[15] = 1;
}
void MatZero(float m[16]) {
    std::memset(m, 0, 16 * sizeof(float));
}
bool MatEq(const float* a, const float* b) {
    return std::memcmp(a, b, 16 * sizeof(float)) == 0;
}
void InitStandaloneRegistry(RegistryBase* r, size_t entrySize,
                            uint64_t bucketCount = 8) {
    void* sentinel = ::operator new(entrySize);
    std::memset(sentinel, 0, entrySize);
    *reinterpret_cast<uint64_t*>(sentinel) =
        reinterpret_cast<uint64_t>(sentinel);
    *reinterpret_cast<uint64_t*>(static_cast<uint8_t*>(sentinel) + 8) =
        reinterpret_cast<uint64_t>(sentinel);
    uint64_t* buckets = new uint64_t[bucketCount * 2];
    for (uint64_t i = 0; i < bucketCount * 2; i += 2) {
        buckets[i]     = reinterpret_cast<uint64_t>(sentinel);
        buckets[i + 1] = reinterpret_cast<uint64_t>(sentinel);
    }
    r->loadFactor     = 1.0f;
    r->pad04          = 0;
    r->listSentinel   = reinterpret_cast<uint64_t>(sentinel);
    r->liveCount      = 0;
    r->bucketVecBegin = reinterpret_cast<uint64_t>(buckets);
    r->bucketVecEnd   = reinterpret_cast<uint64_t>(buckets) + bucketCount * 0x10;
    r->bucketVecCap   = r->bucketVecEnd;
    r->bucketMask     = bucketCount - 1;
    r->bucketCount    = bucketCount;
}
RegistryBase* CoreView(WPWarpPulseCore* core) {
    return reinterpret_cast<RegistryBase*>(&core->f70);
}
struct MockParams final : WPParameter {
    std::vector<std::pair<std::string, std::function<void(void*)>>> entries;
    std::vector<std::string> queried;
    int GetByName(const char* name, void* dest) override {
        queried.emplace_back(name);
        for (const auto& e : entries) {
            if (e.first == name) {
                e.second(dest);
                return 1;
            }
        }
        return 0;
    }
    void setI32(const char* n, int32_t v) {
        entries.emplace_back(n, [v](void* d) { *static_cast<int32_t*>(d) = v; });
    }
    void setF32(const char* n, float v) {
        entries.emplace_back(n, [v](void* d) { *static_cast<float*>(d) = v; });
    }
    void setU64(const char* n, uint64_t v) {
        entries.emplace_back(n, [v](void* d) { *static_cast<uint64_t*>(d) = v; });
    }
    void setPtr(const char* n, void* v) {
        entries.emplace_back(n, [v](void* d) { *static_cast<void**>(d) = v; });
    }
    bool wasQueried(const char* n) const {
        for (const auto& q : queried) {
            if (q == n) return true;
        }
        return false;
    }
};
struct MockEvalService {
    void** vtable = nullptr;
    uint64_t lp0 = 0x1A0, lp1 = 0x1A1, lp2 = 0x1A2, lp3 = 0x1A3;
    uint64_t extentVal = 0;
    uint64_t kernelLo  = 0, kernelHi = 0;
    uint64_t matrixVaField = 0;
    uint64_t programmedVa  = 0xBEEFCAFEF00DCAFEull;
    uint64_t seedA = 5000000, seedB = 0x5678;
    int rcCheckGpu = 0, rcExtentSan = 0, rcExtentEval = 0, rcSelect = 0;
    int rcReport = 0, rcFinalize = 0, rcPrepScatter = 0, rcCached = 0;
    int rcSeedScale = 0, rcSeedPair = 0;
    int slot0Calls = 0, slot1Calls = 0, slot2Calls = 0, slot3Calls = 0;
    int slot4Calls = 0, slot5Calls = 0, slot6Calls = 0, slot7Calls = 0;
    int slot8Calls = 0, slot9Calls = 0;
    int startEvalCalls = 0, sanitizeExtentCalls = 0, bindSrvCalls = 0;
    int bindUavCalls = 0, finalizeCalls = 0, setMatrixVaCalls = 0;
    int32_t lastGpuFlag = 0, lastReportCount = 0;
    double  lastSeedScale = 0.0;
    uint64_t lastMatrixVaHandle = 0;
    std::vector<uint64_t> selectLaunchSlots;
};
static bool InKernelSpan(const MockEvalService* m, uint64_t addr) {
    return m->kernelLo != 0 && addr >= m->kernelLo && addr < m->kernelHi;
}
static int MockSlot0(void* self, void* a2, void* a3, void* a4) {
    auto* m = static_cast<MockEvalService*>(self);
    ++m->slot0Calls;
    if (a3 == reinterpret_cast<void*>(static_cast<uintptr_t>(1))) {
        ++m->startEvalCalls;
        return 0;
    }
    const uint64_t a2u = reinterpret_cast<uint64_t>(a2);
    if (a2u == m->lp0 || a2u == m->lp1 || a2u == m->lp2 || a2u == m->lp3) {
        m->selectLaunchSlots.push_back(a2u);
        return m->rcSelect;
    }
    const uint64_t a3u = reinterpret_cast<uint64_t>(a3);
    if (InKernelSpan(m, a3u)) {
        ++m->bindSrvCalls;
        *static_cast<void**>(a3) = a2;
        return 0;
    }
    if (a3u >= 0x10000 && a3u < (uint64_t{1} << 47)) {
        *static_cast<uint64_t*>(a3) = m->extentVal;
        ++m->sanitizeExtentCalls;
        return m->rcExtentSan;
    }
    (void)a4;
    return 0;
}
static int MockSlot1(void* self, void* a2, int32_t a3, void* a4) {
    auto* m = static_cast<MockEvalService*>(self);
    ++m->slot1Calls;
    m->lastGpuFlag = a3;
    (void)a2; (void)a4;
    return m->rcCheckGpu;
}
static int MockSlot2(void* self, void* a2, void* a3) {
    auto* m = static_cast<MockEvalService*>(self);
    ++m->slot2Calls;
    (void)a2;
    if (a3 != nullptr) {
        *static_cast<uint64_t*>(a3) = m->extentVal;
    }
    return m->rcExtentEval;
}
static int MockSlot3(void* self, void* a2, void* a3, int32_t a4, int32_t a5,
                     int32_t a6) {
    auto* m = static_cast<MockEvalService*>(self);
    ++m->slot3Calls;
    m->lastReportCount = a4;
    (void)a2; (void)a3; (void)a5; (void)a6;
    return m->rcReport;
}
static int MockSlot4(void* self, void* a2, void* a3) {
    auto* m = static_cast<MockEvalService*>(self);
    ++m->slot4Calls;
    const uint64_t a3u = reinterpret_cast<uint64_t>(a3);
    if (InKernelSpan(m, a3u)) {
        ++m->bindUavCalls;
        *static_cast<void**>(a3) = a2;
        return 0;
    }
    ++m->finalizeCalls;
    (void)a2;
    return m->rcFinalize;
}
static int MockSlot5(void* self, void* a2, void* a3, void* a4) {
    auto* m = static_cast<MockEvalService*>(self);
    ++m->slot5Calls;
    (void)a2; (void)a3;
    if (a4 != nullptr) {
        *static_cast<uint64_t*>(a4) = 0;
    }
    return m->rcPrepScatter;
}
static int MockSlot6(void* self, uint64_t a2, uint64_t a3) {
    auto* m = static_cast<MockEvalService*>(self);
    if (m->matrixVaField != 0 && a3 == m->matrixVaField) {
        ++m->setMatrixVaCalls;
        m->lastMatrixVaHandle = a2;
        *reinterpret_cast<uint64_t*>(static_cast<uintptr_t>(a3)) =
            m->programmedVa;
        return 0;
    }
    ++m->slot6Calls;
    if (a2 != 0) {
        *reinterpret_cast<uint32_t*>(static_cast<uintptr_t>(a2)) = 0;
    }
    return m->rcCached;
}
static int MockSlot7(void* self, double scale) {
    auto* m = static_cast<MockEvalService*>(self);
    ++m->slot7Calls;
    m->lastSeedScale = scale;
    return m->rcSeedScale;
}
static int MockSlot8(void* self, uint64_t* a2, uint64_t* a3) {
    auto* m = static_cast<MockEvalService*>(self);
    ++m->slot8Calls;
    if (a2 != nullptr) *a2 = m->seedA;
    if (a3 != nullptr) *a3 = m->seedB;
    return m->rcSeedPair;
}
static int MockSlot9(void* self, void* a2) {
    auto* m = static_cast<MockEvalService*>(self);
    ++m->slot9Calls;
    (void)a2;
    return 0;
}
struct MockCreateService {
    void** vtable = nullptr;
    int rcOnCreate = 0, rcEnsure = 0;
    int onCreateCalls = 0, ensureCalls = 0, releaseCalls = 0;
    void* gpuObjectToSet = reinterpret_cast<void*>(static_cast<uintptr_t>(0xABCD0000));
};
static int MockCreateRelease(void* self, void* obj) {
    auto* m = static_cast<MockCreateService*>(self);
    ++m->releaseCalls;
    (void)obj;
    return 0;
}
static int MockCreateOnCreate(void* self, void* p) {
    auto* m = static_cast<MockCreateService*>(self);
    ++m->onCreateCalls;
    (void)p;
    return m->rcOnCreate;
}
static int MockCreateEnsure(void* self, void** gpu) {
    auto* m = static_cast<MockCreateService*>(self);
    ++m->ensureCalls;
    if (gpu != nullptr) {
        *gpu = m->gpuObjectToSet;
    }
    return m->rcEnsure;
}
struct MockAppObject {
    void** vtable = nullptr;
    uint64_t storedKey = 0;
    bool hasKey = false;
    int setPropertyCalls = 0;
};
static int MockAppGetProp(void* self, const uint8_t* pid, void* desc,
                          void* outKey) {
    auto* m = static_cast<MockAppObject*>(self);
    (void)pid; (void)desc;
    if (!m->hasKey) {
        return static_cast<int>(0xFFFFFFFF);
    }
    *static_cast<uint64_t*>(outKey) = m->storedKey;
    return 0;
}
static int MockAppSetProp(void* self, const uint8_t* pid, void* descOrSize,
                          void* outKey) {
    auto* m = static_cast<MockAppObject*>(self);
    (void)pid; (void)descOrSize;
    ++m->setPropertyCalls;
    m->storedKey = *static_cast<uint64_t*>(outKey);
    m->hasKey = true;
    return 0;
}
struct TelemetryCapture {
    int calls = 0;
    const void* argKey = nullptr;
    const void* argRecord = nullptr;
    uint8_t record[600] = {};
};
TelemetryCapture g_telemetry;
static void CaptureTelemetry(const void* handleKey, const void* record) {
    ++g_telemetry.calls;
    g_telemetry.argKey = handleKey;
    g_telemetry.argRecord = record;
    std::memcpy(g_telemetry.record, record, sizeof(g_telemetry.record));
}
int ReadI32(const uint8_t* rec, size_t off) {
    int32_t v = 0;
    std::memcpy(&v, rec + off, sizeof(v));
    return v;
}
uint32_t ReadU32(const uint8_t* rec, size_t off) {
    uint32_t v = 0;
    std::memcpy(&v, rec + off, sizeof(v));
    return v;
}
struct EvalFixture {
    alignas(16) WPWarpPulseCore core{};
    MockEvalService svc;
    void* vtableStorage[12] = {};
    WarpPulseFeatureEntry* entry = nullptr;
    FeatureRegistryKey key{0x77, 15};
    MockParams params;
    uint8_t resOutput[8] = {};
    uint8_t resHudless[8] = {};
    uint8_t resDepth[8] = {};
    float mW2V[16] = {};
    float mV2C[16] = {};
    float mPrevW2V[16] = {};
    float mPrevV2C[16] = {};
    void* hostParams = reinterpret_cast<void*>(static_cast<uintptr_t>(0x480000));
    void Setup() {
        vtableStorage[0] = reinterpret_cast<void*>(&MockSlot0);
        vtableStorage[1] = reinterpret_cast<void*>(&MockSlot1);
        vtableStorage[2] = reinterpret_cast<void*>(&MockSlot2);
        vtableStorage[3] = reinterpret_cast<void*>(&MockSlot3);
        vtableStorage[4] = reinterpret_cast<void*>(&MockSlot4);
        vtableStorage[5] = reinterpret_cast<void*>(&MockSlot5);
        vtableStorage[6] = reinterpret_cast<void*>(&MockSlot6);
        vtableStorage[7] = reinterpret_cast<void*>(&MockSlot7);
        vtableStorage[8] = reinterpret_cast<void*>(&MockSlot8);
        vtableStorage[9] = reinterpret_cast<void*>(&MockSlot9);
        svc.vtable = vtableStorage;
        svc.extentVal = 1920u | (static_cast<uint64_t>(1080u) << 32);
        WPWarpPulseCore_ctor(&core, 0);
        core.launchParam0 = reinterpret_cast<void*>(static_cast<uintptr_t>(svc.lp0));
        core.launchParam1 = reinterpret_cast<void*>(static_cast<uintptr_t>(svc.lp1));
        core.launchParam2 = reinterpret_cast<void*>(static_cast<uintptr_t>(svc.lp2));
        core.launchParam3 = reinterpret_cast<void*>(static_cast<uintptr_t>(svc.lp3));
        core.service = reinterpret_cast<LaunchService*>(&svc);
        svc.kernelLo = reinterpret_cast<uint64_t>(&core);
        (void)svc.kernelLo;
        FeatureLookupResult out{};
        auto* r = FeatureRegistry_LookupOrCreate(&core, &out, &key);
        entry = r->entry;
        entry->outputWidth  = 1920;
        entry->outputHeight = 1080;
        entry->flag1B0 = 0;
        entry->scatterBuffer =
            reinterpret_cast<ScatterBufferDesc*>(static_cast<uintptr_t>(0x5CA77E));
        svc.kernelLo = reinterpret_cast<uint64_t>(&entry->kernelBlock);
        svc.kernelHi = svc.kernelLo + sizeof(entry->kernelBlock);
        svc.matrixVaField =
            reinterpret_cast<uint64_t>(&entry->kernelBlock.matrixBufferVA);
        MatIdentity(mW2V);
        MatIdentity(mV2C);
        MatIdentity(mPrevW2V);
        MatIdentity(mPrevV2C);
        params.setPtr("Output", resOutput);
        params.setPtr("HudlessColor", resHudless);
        params.setPtr("Depth", resDepth);
        params.setPtr(param_name::WorldToViewMatrix, mW2V);
        params.setPtr(param_name::ViewToClipMatrix, mV2C);
        params.setPtr(param_name::PrevRenderedWorldToViewMatrix, mPrevW2V);
        params.setPtr(param_name::PrevRenderedViewToClipMatrix, mPrevV2C);
    }
    uint32_t Evaluate() {
        return WPWarpPulse_EvaluateFeature(&core, hostParams, &key, &params);
    }
    void Teardown() {
        FeatureRegistry_Clear(CoreView(&core));
        FeatureRegistry_Destroy(CoreView(&core));
    }
};
}
static void TestR1() {
    Section("[R1] Fnv1aHash64 known vectors");
    const uint8_t emptyData[1] = {0};
    CHECK(Fnv1aHash64(emptyData, 0) == 0xcbf29ce484222325ull, "empty hash == basis");
    CHECK(Fnv1aHash64(reinterpret_cast<const uint8_t*>("a"), 1) == 0xaf63dc4c8601ec8cull,
          "\"a\" vector");
    CHECK(Fnv1aHash64(reinterpret_cast<const uint8_t*>("foobar"), 6) ==
              0x85944171f73967e8ull,
          "\"foobar\" vector");
}
static void TestR2() {
    Section("[R2] GetOrCreateAppKey create/reuse/null");
    MockAppObject app;
    void* vt[2] = {reinterpret_cast<void*>(&MockAppGetProp),
                   reinterpret_cast<void*>(&MockAppSetProp)};
    app.vtable = vt;
    app.hasKey = false;
    gAppKeyCounter = 0x100;
    const uint64_t k = GetOrCreateAppKey(&app);
    CHECK(k == 0x101, "created key == counter+1");
    CHECK(gAppKeyCounter == 0x101, "counter incremented");
    CHECK(app.setPropertyCalls == 1, "setProperty called once");
    CHECK(app.storedKey == k, "key written back to the app object");
    CHECK(GetOrCreateAppKey(&app) == k, "reuse returns the same key");
    CHECK(app.setPropertyCalls == 1, "no second setProperty");
    CHECK(gAppKeyCounter == 0x101, "counter unchanged on reuse");
    CHECK(GetOrCreateAppKey(nullptr) == 0, "null app object -> 0");
}
static void TestR3() {
    Section("[R3] AppRegistry lookup/insert/growth");
    RegistryBase reg;
    InitStandaloneRegistry(&reg, sizeof(AppRegistryEntry), 8);
    uint64_t key1 = 0x1122334455667788ull;
    uint64_t key2 = 0x99AABBCCDDEEFF00ull;
    AppLookupResult out{};
    AppRegistry_LookupOrCreate(&reg, &out, reinterpret_cast<const uint8_t*>(&key1));
    CHECK(out.created == 1, "first insert created");
    CHECK(out.entry != nullptr, "entry non-null");
    CHECK(out.entry->appKey == key1, "key stored");
    CHECK(out.entry->field20 == 1, "field20 == 1 at creation");
    CHECK(out.entry->strCap == 7, "strCap == 7 (wstring SSO hypothesis)");
    CHECK(reg.liveCount == 1, "liveCount == 1");
    AppRegistryEntry* first = out.entry;
    AppRegistry_LookupOrCreate(&reg, &out, reinterpret_cast<const uint8_t*>(&key1));
    CHECK(out.created == 0, "second insert found");
    CHECK(out.entry == first, "same entry");
    CHECK(reg.liveCount == 1, "liveCount still 1");
    AppRegistry_LookupOrCreate(&reg, &out, reinterpret_cast<const uint8_t*>(&key2));
    CHECK(out.created == 1, "distinct key created");
    CHECK(out.entry != first, "distinct entry");
    CHECK(reg.liveCount == 2, "liveCount == 2");
    AppRegistry_Grow(&reg, 64);
    CHECK(reg.bucketCount >= 64, "grown to >= 64 buckets");
    CHECK(reg.bucketMask == reg.bucketCount - 1, "mask consistent");
    AppRegistry_LookupOrCreate(&reg, &out, reinterpret_cast<const uint8_t*>(&key1));
    CHECK(out.created == 0, "key1 still found after growth");
    CHECK(out.entry == first, "same entry after growth");
    AppRegistry_LookupOrCreate(&reg, &out, reinterpret_cast<const uint8_t*>(&key2));
    CHECK(out.created == 0, "key2 still found after growth");
}
static void TestR4() {
    Section("[R4] HandleRegistry insert/growth");
    RegistryBase reg;
    InitStandaloneRegistry(&reg, sizeof(HandleRegistryNode), 8);
    uint32_t key = 0xDEADBEEF;
    HandleLookupResult out{};
    HandleRegistry_Insert(&reg, &out, &key);
    CHECK(out.created == 1, "first insert created");
    CHECK(out.entry != nullptr, "node non-null");
    CHECK(out.entry->key == key, "4-byte key stored at +0x10");
    CHECK(out.entry->appObject == 0, "appObject zeroed at creation");
    CHECK(reg.liveCount == 1, "liveCount == 1");
    HandleRegistryNode* first = out.entry;
    HandleRegistry_Insert(&reg, &out, &key);
    CHECK(out.created == 0, "second insert found");
    CHECK(out.entry == first, "same node");
    HandleRegistry_Grow(&reg, 32);
    CHECK(reg.bucketCount >= 32, "grown to >= 32 buckets");
    HandleRegistry_Insert(&reg, &out, &key);
    CHECK(out.created == 0, "node still found after growth");
    CHECK(out.entry == first, "same node after growth");
}
static void TestR5() {
    Section("[R5] FeatureRegistry ctor/lookup/growth/clear");
    alignas(16) WPWarpPulseCore core{};
    WPWarpPulseCore_ctor(&core, 2);
    CHECK(core.label == rdata::kNaLabel, "label == \"n/a\"");
    CHECK(core.f70 == 1.0f, "load factor 1.0f");
    CHECK(core.bucketCount == 8, "8 buckets");
    CHECK(core.bucketMask == 7, "mask 7");
    CHECK(core.liveCount == 0, "liveCount 0");
    CHECK(core.mipLevel == 3, "mipLevel 3");
    CHECK(core.deviceType == 2, "deviceType stored");
    CHECK(core.service == nullptr, "service null after ctor");
    auto* sentinel = reinterpret_cast<WarpPulseFeatureEntry*>(core.listSentinel);
    const uint64_t sentinelU = reinterpret_cast<uint64_t>(core.listSentinel);
    CHECK(sentinel->listLinkA == sentinelU &&
              sentinel->listLinkB == sentinelU,
          "sentinel self-linked");
    auto* buckets = reinterpret_cast<BucketHeader*>(core.bucketVecBegin);
    bool allEmpty = true;
    for (int i = 0; i < 8; ++i) {
        if (buckets[i].field00 != sentinelU ||
            buckets[i].field08 != sentinelU) {
            allEmpty = false;
        }
    }
    CHECK(allEmpty, "all buckets empty (== sentinel)");
    FeatureRegistryKey k1{7, 15};
    FeatureLookupResult out{};
    auto* r = FeatureRegistry_LookupOrCreate(&core, &out, &k1);
    CHECK(out.created == 1, "first lookup created");
    CHECK(r == &out, "returns the out pointer");
    WarpPulseFeatureEntry* e1 = out.entry;
    CHECK(e1->appInstanceId == 7, "counter stored at +0x10");
    CHECK(e1->featureId == 15, "featureId stored at +0x14");
    CHECK(e1->seedCounter == 0xA501, "seed ctor 0xA501");
    CHECK(e1->flag1B0 == -1, "flag1B0 ctor -1");
    CHECK(e1->outputWidth == -1 && e1->outputHeight == -1, "dim sentinels -1");
    CHECK(core.liveCount == 1, "liveCount 1");
    FeatureRegistry_LookupOrCreate(&core, &out, &k1);
    CHECK(out.created == 0 && out.entry == e1, "second lookup found");
    CHECK(core.liveCount == 1, "liveCount unchanged");
    FeatureRegistryKey k2{8, 15};
    FeatureRegistry_LookupOrCreate(&core, &out, &k2);
    CHECK(out.created == 1 && out.entry != e1, "distinct key created");
    CHECK(core.liveCount == 2, "liveCount 2");
    FeatureRegistry_Grow(&core, 64);
    CHECK(core.bucketCount == 64, "grown to 64 buckets");
    CHECK(core.bucketMask == 63, "mask 63");
    FeatureRegistry_LookupOrCreate(&core, &out, &k1);
    CHECK(out.created == 0 && out.entry == e1, "e1 survives rehash");
    FeatureRegistry_LookupOrCreate(&core, &out, &k2);
    CHECK(out.created == 0, "e2 survives rehash");
    FeatureRegistry_Clear(CoreView(&core));
    CHECK(core.liveCount == 0, "liveCount 0 after clear");
    auto* buckets2 = reinterpret_cast<BucketHeader*>(core.bucketVecBegin);
    bool allEmpty2 = true;
    for (int i = 0; i < 64; ++i) {
        if (buckets2[i].field00 != sentinelU ||
            buckets2[i].field08 != sentinelU) {
            allEmpty2 = false;
        }
    }
    CHECK(allEmpty2, "all buckets re-anchored to sentinel after clear");
    FeatureRegistry_LookupOrCreate(&core, &out, &k1);
    CHECK(out.created == 1, "re-create after clear");
    CHECK(core.liveCount == 1, "liveCount 1 after re-create");
    FeatureRegistry_Destroy(CoreView(&core));
    CHECK(core.bucketVecBegin == 0 && core.bucketVecEnd == 0 &&
              core.bucketVecCap == 0,
          "destroy zeroes the bucket vector");
}
static void TestR6() {
    Section("[R6] FeatureRegistry_FindByHandle hit/miss");
    InitStandaloneRegistry(&gAppRegistry, sizeof(AppRegistryEntry), 8);
    gAppKeyCounter = 0x200;
    MockAppObject app;
    void* vt[2] = {reinterpret_cast<void*>(&MockAppGetProp),
                   reinterpret_cast<void*>(&MockAppSetProp)};
    app.vtable = vt;
    app.hasKey = false;
    const uint64_t appKey = GetOrCreateAppKey(&app);
    CHECK(appKey == 0x201, "app key created");
    AppLookupResult aout{};
    AppRegistry_LookupOrCreate(&gAppRegistry, &aout,
                               reinterpret_cast<const uint8_t*>(&appKey));
    CHECK(aout.created == 1, "app entry inserted");
    void* state = FeatureRegistry_FindByHandle(&app);
    CHECK(state == reinterpret_cast<void*>(&aout.entry->stateField00),
          "hit returns node+0x18 (app-state base)");
    MockAppObject app2;
    app2.vtable = vt;
    app2.hasKey = true;
    app2.storedKey = 0xBEEF;
    CHECK(FeatureRegistry_FindByHandle(&app2) == nullptr, "miss returns null");
    CHECK(FeatureRegistry_FindByHandle(nullptr) == nullptr, "null -> miss");
}
static void TestC1() {
    Section("[C1] CreateFeature success (two instances)");
    alignas(16) WPWarpPulseCore core{};
    WPWarpPulseCore_ctor(&core, 0);
    MockCreateService svc;
    void* vt[3] = {reinterpret_cast<void*>(&MockCreateRelease),
                   reinterpret_cast<void*>(&MockCreateOnCreate),
                   reinterpret_cast<void*>(&MockCreateEnsure)};
    svc.vtable = vt;
    core.service = reinterpret_cast<LaunchService*>(&svc);
    MockParams params;
    params.setI32("WarpPulse.Output.Width", 1920);
    params.setI32("WarpPulse.Output.Height", 1080);
    gInstanceCounter = 0x1000;
    FeatureHandle handle = nullptr;
    uint32_t rc = WPWarpPulse_CreateFeature(&core, 0, 15, nullptr, &params,
                                            &handle);
    CHECK(rc == 1, "first CreateFeature returns 1");
    CHECK(svc.onCreateCalls == 1, "OnCreateParameters called");
    CHECK(svc.ensureCalls == 1, "EnsureFeatureGpuObject called");
    CHECK(handle != nullptr, "handle non-null");
    FeatureRegistryKey key{*reinterpret_cast<uint32_t*>(handle),
                           *reinterpret_cast<uint32_t*>(
                               static_cast<uint8_t*>(handle) + 4)};
    CHECK(key.featureId == 15, "handle key featureId == 15");
    CHECK(key.counter == 0x1000, "handle counter == instance counter");
    FeatureLookupResult out{};
    FeatureRegistry_LookupOrCreate(&core, &out, &key);
    CHECK(out.created == 0, "entry exists");
    WarpPulseFeatureEntry* entry = out.entry;
    CHECK(reinterpret_cast<uint8_t*>(handle) ==
              reinterpret_cast<uint8_t*>(entry) + 0x10,
          "handle == &entry->appInstanceId");
    CHECK(entry->outputWidth == 1920 && entry->outputHeight == 1080,
          "output dims stored");
    CHECK(entry->flag1B0 == 0, "flag1B0 reset to 0");
    CHECK(MatEq(entry->cachedWorldToView, kIdentityMatrix), "cached W2V identity");
    CHECK(MatEq(entry->cachedViewToClip, kIdentityMatrix), "cached V2C identity");
    CHECK(entry->gpuObject == svc.gpuObjectToSet, "gpu object stored");
    CHECK(entry->seedCounter == 0xA501, "seed ctor value intact");
    CHECK(core.liveCount == 1, "liveCount 1");
    CHECK(gInstanceCounter == 0x1001, "instance counter incremented");
    FeatureHandle handle2 = nullptr;
    rc = WPWarpPulse_CreateFeature(&core, 0, 15, nullptr, &params, &handle2);
    CHECK(rc == 1, "second CreateFeature returns 1");
    CHECK(handle2 != handle, "distinct handle");
    FeatureRegistryKey key2{*reinterpret_cast<uint32_t*>(handle2),
                            *reinterpret_cast<uint32_t*>(
                                static_cast<uint8_t*>(handle2) + 4)};
    CHECK(key2.counter == 0x1001, "second counter");
    CHECK(core.liveCount == 2, "liveCount 2");
    FeatureRegistry_Clear(CoreView(&core));
    FeatureRegistry_Destroy(CoreView(&core));
}
static void TestC2() {
    Section("[C2] CreateFeature errors 05/02/0D");
    alignas(16) WPWarpPulseCore core{};
    WPWarpPulseCore_ctor(&core, 0);
    MockCreateService svc;
    void* vt[3] = {reinterpret_cast<void*>(&MockCreateRelease),
                   reinterpret_cast<void*>(&MockCreateOnCreate),
                   reinterpret_cast<void*>(&MockCreateEnsure)};
    svc.vtable = vt;
    core.service = reinterpret_cast<LaunchService*>(&svc);
    MockParams noDims;
    FeatureHandle h = nullptr;
    uint32_t rc = WPWarpPulse_CreateFeature(&core, 0, 15, nullptr, &noDims, &h);
    CHECK(rc == static_cast<uint32_t>(WPResult::kResultFail05),
          "missing dims -> 0xBAD00005");
    MockParams halfDims;
    halfDims.setI32("WarpPulse.Output.Width", 1920);
    rc = WPWarpPulse_CreateFeature(&core, 0, 15, nullptr, &halfDims, &h);
    CHECK(rc == static_cast<uint32_t>(WPResult::kResultFail05),
          "missing Height -> 0xBAD00005");
    MockParams okDims;
    okDims.setI32("WarpPulse.Output.Width", 1920);
    okDims.setI32("WarpPulse.Output.Height", 1080);
    svc.rcEnsure = 1;
    rc = WPWarpPulse_CreateFeature(&core, 0, 15, nullptr, &okDims, &h);
    CHECK(rc == static_cast<uint32_t>(WPResult::kResultFail02),
          "gpu-object fail -> 0xBAD00002");
    svc.rcEnsure = 0;
    core.liveCount = 0xFFFFFFFF;
    rc = WPWarpPulse_CreateFeature(&core, 0, 15, nullptr, &okDims, &h);
    CHECK(rc == static_cast<uint32_t>(WPResult::kResultFail0D),
          "cap -> 0xBAD0000D");
    core.liveCount = 0;
    FeatureRegistry_Destroy(CoreView(&core));
}
static void TestC3() {
    Section("[C3] ReleaseFeature success + invalid handle");
    alignas(16) WPWarpPulseCore core{};
    WPWarpPulseCore_ctor(&core, 0);
    MockCreateService svc;
    void* vt[3] = {reinterpret_cast<void*>(&MockCreateRelease),
                   reinterpret_cast<void*>(&MockCreateOnCreate),
                   reinterpret_cast<void*>(&MockCreateEnsure)};
    svc.vtable = vt;
    core.service = reinterpret_cast<LaunchService*>(&svc);
    MockParams params;
    params.setI32("WarpPulse.Output.Width", 1920);
    params.setI32("WarpPulse.Output.Height", 1080);
    gInstanceCounter = 0x2000;
    FeatureHandle handle = nullptr;
    uint32_t rc = WPWarpPulse_CreateFeature(&core, 0, 15, nullptr, &params,
                                            &handle);
    CHECK(rc == 1, "create ok");
    FeatureRegistryKey key{*reinterpret_cast<uint32_t*>(handle),
                           *reinterpret_cast<uint32_t*>(
                               static_cast<uint8_t*>(handle) + 4)};
    FeatureRegistryKey bogus{0xBEEF, 15};
    rc = WPWarpPulse_ReleaseFeature(&core, &bogus);
    CHECK(rc == static_cast<uint32_t>(WPResult::kResultFail04),
          "invalid handle -> 0xBAD00004");
    rc = WPWarpPulse_ReleaseFeature(&core, &key);
    CHECK(rc == 1, "release returns 1");
    CHECK(core.liveCount == 0, "liveCount 0");
    CHECK(svc.releaseCalls == 2, "Dispose released gpuObject + scatterBuffer");
    FeatureLookupResult out{};
    FeatureRegistry_LookupOrCreate(&core, &out, &key);
    CHECK(out.created == 1, "key reusable after release");
    CHECK(core.liveCount == 1, "liveCount 1 after re-create");
    FeatureRegistry_Clear(CoreView(&core));
    FeatureRegistry_Destroy(CoreView(&core));
}
struct MockSanitizeServiceHolder {
    void** vtable = nullptr;
    uint64_t extentVal = 0;
    int rc = 0;
    int calls = 0;
};
static int MockSanQueryExtent(void* self, void* resource, void* out) {
    auto* m = static_cast<MockSanitizeServiceHolder*>(self);
    ++m->calls;
    (void)resource;
    if (out != nullptr) {
        *static_cast<uint64_t*>(out) = m->extentVal;
    }
    return m->rc;
}
static void TestSanitize() {
    Section("[S1-S8] SanitizeResourceExtent");
    alignas(16) WPWarpPulseCore core{};
    WPWarpPulseCore_ctor(&core, 0);
    MockSanitizeServiceHolder svc;
    void* vt[1] = {reinterpret_cast<void*>(&MockSanQueryExtent)};
    svc.vtable = vt;
    svc.extentVal = 2048u | (static_cast<uint64_t>(1024u) << 32);
    auto makeRole = [](const char* name) {
        RoleNameSso role{};
        const size_t len = std::strlen(name);
        std::memcpy(role.buf, name, len + 1);
        role.size = len;
        role.capacity = 0xF;
        return role;
    };
    uint8_t dummyResource[8] = {1, 2, 3, 4, 5, 6, 7, 8};
    {
        ResourceSubrectPair pair{nullptr, Subrect{0, 0, 0, 0}};
        RoleNameSso role = makeRole("Depth");
        uint32_t rc = WPWarpPulse_SanitizeResourceExtent(
            &core, reinterpret_cast<LaunchService*>(&svc), &pair, &role);
        CHECK(rc == 1, "[S1] null resource -> 1");
        CHECK(role.size == 0, "[S1] role cleared");
        CHECK(svc.calls == 0, "[S1] no extent query");
    }
    {
        ResourceSubrectPair pair{dummyResource, Subrect{0, 0, 0, 0}};
        RoleNameSso role = makeRole("Output");
        uint32_t rc = WPWarpPulse_SanitizeResourceExtent(
            &core, reinterpret_cast<LaunchService*>(&svc), &pair, &role);
        CHECK(rc == 1, "[S2] full-extent fill -> 1");
        CHECK(pair.subrect.width == 2048 && pair.subrect.height == 1024,
              "[S2] subrect filled with the extent");
        CHECK(pair.subrect.baseX == 0 && pair.subrect.baseY == 0,
              "[S2] base stays 0,0");
        CHECK(role.size == 0, "[S2] role cleared");
    }
    {
        ResourceSubrectPair pair{dummyResource, Subrect{10, 20, 100, 50}};
        RoleNameSso role = makeRole("Depth");
        uint32_t rc = WPWarpPulse_SanitizeResourceExtent(
            &core, reinterpret_cast<LaunchService*>(&svc), &pair, &role);
        CHECK(rc == 1, "[S3] in-bounds -> 1");
        CHECK(pair.subrect.width == 100 && pair.subrect.height == 50,
              "[S3] subrect unchanged");
    }
    {
        ResourceSubrectPair pair{dummyResource, Subrect{2000, 1000, 100, 50}};
        RoleNameSso role = makeRole("HudlessColor");
        uint32_t rc = WPWarpPulse_SanitizeResourceExtent(
            &core, reinterpret_cast<LaunchService*>(&svc), &pair, &role);
        CHECK(rc == static_cast<uint32_t>(WPResult::kResultFail05),
              "[S4] out of bounds -> 0xBAD00005");
        CHECK(role.size == 0, "[S4] role cleared");
    }
    {
        ResourceSubrectPair pair{dummyResource, Subrect{0, 0, 0, 5}};
        RoleNameSso role = makeRole("Depth");
        uint32_t rc = WPWarpPulse_SanitizeResourceExtent(
            &core, reinterpret_cast<LaunchService*>(&svc), &pair, &role);
        CHECK(rc == static_cast<uint32_t>(WPResult::kResultFail05),
              "[S5] partial subrect -> 0xBAD00005");
    }
    {
        ResourceSubrectPair pair{dummyResource, Subrect{0, 0, -1, 10}};
        RoleNameSso role = makeRole("Depth");
        uint32_t rc = WPWarpPulse_SanitizeResourceExtent(
            &core, reinterpret_cast<LaunchService*>(&svc), &pair, &role);
        CHECK(rc == static_cast<uint32_t>(WPResult::kResultFail05),
              "[S6] negative width -> 0xBAD00005");
    }
    {
        svc.rc = 1;
        ResourceSubrectPair pair{dummyResource, Subrect{0, 0, 0, 0}};
        RoleNameSso role = makeRole("Output");
        uint32_t rc = WPWarpPulse_SanitizeResourceExtent(
            &core, reinterpret_cast<LaunchService*>(&svc), &pair, &role);
        CHECK(rc == static_cast<uint32_t>(WPResult::kResultFail02),
              "[S7] extent query fail -> 0xBAD00002");
        svc.rc = 0;
    }
    {
        WPWarpPulseCore core2{};
        WPWarpPulseCore_ctor(&core2, 2);
        uint64_t zeroRes = 0;
        ResourceSubrectPair pair{&zeroRes, Subrect{0, 0, 0, 0}};
        RoleNameSso role = makeRole("Backbuffer");
        uint32_t rc = WPWarpPulse_SanitizeResourceExtent(
            &core2, reinterpret_cast<LaunchService*>(&svc), &pair, &role);
        CHECK(rc == static_cast<uint32_t>(WPResult::kResultFail00),
              "[S8] D3D12 null resource -> 0xBAD00000");
        CHECK(role.size == 0, "[S8] role cleared");
        FeatureRegistry_Destroy(CoreView(&core2));
    }
    FeatureRegistry_Destroy(CoreView(&core));
}
static void TestE1() {
    Section("[E1] EvaluateFeature invalid handle");
    EvalFixture f;
    f.Setup();
    FeatureRegistryKey bogus{0xBEEF, 15};
    uint32_t rc = WPWarpPulse_EvaluateFeature(&f.core, f.hostParams, &bogus,
                                              &f.params);
    CHECK(rc == static_cast<uint32_t>(WPResult::kResultFail04),
          "invalid handle -> 0xBAD00004");
    CHECK(f.svc.slot0Calls == 0, "service untouched (miss before startEvaluate)");
    f.Teardown();
}
static void TestE2() {
    Section("[E2] EvaluateFeature missing HudlessColor");
    EvalFixture f;
    f.Setup();
    f.params.entries.clear();
    f.params.setPtr("Output", f.resOutput);
    f.params.setPtr("Depth", f.resDepth);
    uint32_t rc = f.Evaluate();
    CHECK(rc == static_cast<uint32_t>(WPResult::kResultFail05),
          "missing HudlessColor -> 0xBAD00005");
    CHECK(f.svc.startEvalCalls == 1, "startEvaluate called once");
    CHECK(f.svc.slot1Calls == 1, "checkGpuObject called once");
    CHECK(f.svc.slot9Calls == 1, "endEvaluate exactly once (cleanup tail)");
    f.Teardown();
}
static void TestE3() {
    Section("[E3] EvaluateFeature checkGpuObject fail");
    EvalFixture f;
    f.Setup();
    f.svc.rcCheckGpu = 1;
    uint32_t rc = f.Evaluate();
    CHECK(rc == static_cast<uint32_t>(WPResult::kResultFail02),
          "checkGpuObject fail -> 0xBAD00002");
    CHECK(f.svc.startEvalCalls == 1, "startEvaluate once");
    CHECK(f.svc.slot9Calls == 1, "endEvaluate exactly once");
    f.Teardown();
}
static void TestE4() {
    Section("[E4] EvaluateFeature output extent query fail");
    EvalFixture f;
    f.Setup();
    f.svc.rcExtentEval = 1;
    uint32_t rc = f.Evaluate();
    CHECK(rc == static_cast<uint32_t>(WPResult::kResultFail02),
          "extent query fail -> 0xBAD00002");
    CHECK(f.svc.slot2Calls >= 1, "slot-2 queryExtent attempted");
    f.Teardown();
}
static void TestE5() {
    Section("[E5] EvaluateFeature MatrixBuffer GPU-VA path");
    {
        EvalFixture f;
        f.Setup();
        f.params.setU64(param_name::MatrixBuffer, 0x1234);
        uint32_t rc = f.Evaluate();
        CHECK(rc == 1, "GPU-VA path evaluates");
        CHECK(f.svc.setMatrixVaCalls == 1, "SetMatrixBufferVa called once");
        CHECK(f.svc.lastMatrixVaHandle == 0x1234,
              "SetMatrixBufferVa received the caller's MatrixBuffer handle");
        CHECK(f.entry->kernelBlock.matrixBufferVA == f.svc.programmedVa,
              "kernel block received the programmed GPU VA");
        CHECK(!f.params.wasQueried(param_name::WorldToViewMatrix),
              "matrix params NOT read on the GPU-VA path");
        CHECK(!f.params.wasQueried(param_name::ViewToClipMatrix),
              "V2C not read on the GPU-VA path");
        f.Teardown();
    }
    {
        EvalFixture f;
        f.Setup();
        uint32_t rc = f.Evaluate();
        CHECK(rc == 1, "pointer path evaluates");
        CHECK(f.params.wasQueried(param_name::WorldToViewMatrix),
              "W2V read on the pointer path");
        CHECK(f.params.wasQueried(param_name::ViewToClipMatrix),
              "V2C read on the pointer path");
        CHECK(f.params.wasQueried(param_name::PrevRenderedWorldToViewMatrix),
              "prevW2V read on the pointer path");
        CHECK(f.params.wasQueried(param_name::PrevRenderedViewToClipMatrix),
              "prevV2C read on the pointer path");
        CHECK(f.svc.setMatrixVaCalls == 0, "SetMatrixBufferVa not called");
        CHECK(f.entry->kernelBlock.matrixBufferVA == 0, "matrixBufferVA stays 0");
        f.Teardown();
    }
}
static void TestE6() {
    Section("[E6] EvaluateFeature implicit 1e-6f promotion");
    EvalFixture f;
    f.Setup();
    MatRotZ(f.mW2V, 30.0f);
    std::memcpy(f.mPrevW2V, f.mW2V, sizeof(f.mW2V));
    f.params.setF32("Jitter.Offset.X", 0.5f);
    std::memset(f.entry->cachedWorldToView, 0x7F,
                sizeof(f.entry->cachedWorldToView));
    uint32_t rc = f.Evaluate();
    CHECK(rc == 1, "promoted evaluate succeeds");
    CHECK(f.entry->kernelBlock.promotionFlag == 0,
          "promotionFlag forced 0 despite jitter");
    CHECK(MatEq(f.entry->kernelBlock.camRelMatrixA, kIdentityMatrix),
          "camRelA identity preserved (matrix path skipped)");
    CHECK(MatEq(f.entry->kernelBlock.camRelMatrixB, kIdentityMatrix),
          "camRelB identity preserved (matrix path skipped)");
    CHECK(f.svc.selectLaunchSlots.size() == 1 && f.svc.selectLaunchSlots[0] == f.svc.lp2,
          "single-gather launchParam2 path");
    CHECK(MatEq(f.entry->cachedWorldToView, f.mW2V),
          "cachedWorldToView refreshed from worldToView");
    CHECK(MatEq(f.entry->cachedViewToClip, f.mV2C),
          "cachedViewToClip refreshed from viewToClip");
    f.Teardown();
}
static void TestE7() {
    Section("[E7] EvaluateFeature 2-degree rotation promotion");
    EvalFixture f;
    f.Setup();
    MatRotZ(f.mPrevW2V, 0.0f);
    MatRotZ(f.mW2V, 1.0f);
    uint32_t rc = f.Evaluate();
    CHECK(rc == 1, "2-degree-promoted evaluate succeeds");
    CHECK(f.svc.selectLaunchSlots.size() == 1 &&
              f.svc.selectLaunchSlots[0] == f.svc.lp3,
          "single-gather launchParam3 path (2-degree promotion)");
    CHECK(!MatEq(f.entry->kernelBlock.camRelMatrixA, kIdentityMatrix),
          "camRelA overwritten (matrix path ran)");
    f.Teardown();
}
static void TestE8() {
    Section("[E8] EvaluateFeature no promotion (90-degree)");
    EvalFixture f;
    f.Setup();
    MatRotZ(f.mPrevW2V, 0.0f);
    MatRotZ(f.mW2V, 90.0f);
    uint32_t rc = f.Evaluate();
    CHECK(rc == 1, "full-path evaluate succeeds");
    CHECK(f.svc.selectLaunchSlots.size() == 2 &&
              f.svc.selectLaunchSlots[0] == f.svc.lp0 &&
              f.svc.selectLaunchSlots[1] == f.svc.lp1,
          "full multi-gather path launchParam0+1");
    CHECK(f.svc.slot3Calls == 2, "reportState x2 (scatter + output)");
    CHECK(f.svc.finalizeCalls == 2, "finalizeResource x2");
    CHECK(f.svc.bindSrvCalls == 12, "bindSrv x6 per PreLaunchStep x2");
    CHECK(f.svc.bindUavCalls == 4, "bindUav x2 per PreLaunchStep x2");
    f.Teardown();
}
static void TestE9() {
    Section("[E9] EvaluateFeature non-finite X fallback");
    EvalFixture f;
    f.Setup();
    MatZero(f.mV2C);
    MatRotZ(f.mPrevW2V, 0.0f);
    MatRotZ(f.mW2V, 90.0f);
    uint32_t rc = f.Evaluate();
    CHECK(rc == 1, "non-finite evaluate still succeeds");
    CHECK(MatEq(f.entry->kernelBlock.camRelMatrixA, kIdentityMatrix),
          "camRelA identity preserved (X non-finite)");
    CHECK(MatEq(f.entry->kernelBlock.camRelMatrixB, kIdentityMatrix),
          "camRelB identity preserved (X non-finite)");
    f.Teardown();
}
static void TestE10() {
    Section("[E10] EvaluateFeature telemetry record + callback consumer");
    g_telemetry = TelemetryCapture{};
    g_telemetryEvaluateCallback = &CaptureTelemetry;
    EvalFixture f;
    f.Setup();
    MatRotZ(f.mPrevW2V, 0.0f);
    MatRotZ(f.mW2V, 90.0f);
    uint32_t rc = f.Evaluate();
    CHECK(rc == 1, "evaluate succeeds");
    CHECK(g_telemetry.calls == 1, "telemetry callback called once");
    CHECK(g_telemetry.argKey == &f.key, "callback received the handle key");
    CHECK(g_telemetry.argRecord != nullptr, "callback received a record ptr");
    const uint8_t* rec = g_telemetry.record;
    CHECK(ReadI32(rec, 0) == -1, "rec+0 == -1");
    CHECK(ReadU32(rec, 4) == 1920, "rec+4 == hudless subrect width");
    CHECK(ReadU32(rec, 8) == 1080, "rec+8 == hudless subrect height");
    CHECK(ReadU32(rec, 24) == 1920, "rec+24 == outputWidth");
    CHECK(ReadU32(rec, 28) == 1080, "rec+28 == outputHeight");
    CHECK(ReadU32(rec, 80) == 4, "rec+80 == 4");
    CHECK(ReadU32(rec, 84) == 2, "rec+84 == 2");
    CHECK(ReadU32(rec, 124) == 1920, "rec+124 == hudless w");
    CHECK(ReadU32(rec, 128) == 1080, "rec+128 == hudless h");
    CHECK(ReadU32(rec, 132) == 0, "rec+132 == hudless baseX");
    CHECK(ReadU32(rec, 136) == 0, "rec+136 == hudless baseY");
    CHECK(ReadU32(rec, 140) == 0, "rec+140 == mv width (no MV param)");
    CHECK(ReadU32(rec, 176) == 5, "rec+176 == (int)seedA/1000000");
    CHECK(ReadU32(rec, 180) == 1920, "rec+180 == depth subrect width");
    CHECK(ReadU32(rec, 184) == 1080, "rec+184 == depth subrect height");
    CHECK(rec[189] == 0, "rec+189 == 0 (prevW2V != cachedW2V)");
    CHECK(f.svc.lastSeedScale == 10000.0, "querySeedScale received 10000.0");
    CHECK(f.svc.slot8Calls == 1, "querySeedPair called once");
    CHECK(f.svc.startEvalCalls == 1, "startEvaluate once");
    CHECK(f.svc.slot9Calls == 1, "endEvaluate exactly once");
    g_telemetryEvaluateCallback = nullptr;
    g_telemetry = TelemetryCapture{};
    f.Teardown();
}
namespace warppulse::wp {
extern TelemetryEvaluateFn* g_telemetryEvaluateCallbackSlot;
uint64_t NVSDK_WP_SetTelemetryEvaluateCallback(TelemetryEvaluateFn callback);
void     TelemetryEvaluateDispatch(const void* handleKey, const void* record);
void     ResetTelemetryEvaluateCallbackForTest();
int32_t  AppState_Teardown(void* appState);
}
static int g_cb1Calls = 0;
static int g_cb2Calls = 0;
static void MockTelemetryCb1(const void*, const void*) { ++g_cb1Calls; }
static void MockTelemetryCb2(const void*, const void*) { ++g_cb2Calls; }
struct MockDeletingService {
    void** vtable = nullptr;
    int    deleteCalls = 0;
    int    lastFlags = -1;
};
static void MockServiceDeletingDtor(void* self, int32_t flags) {
    auto* s = static_cast<MockDeletingService*>(self);
    ++s->deleteCalls;
    s->lastFlags = flags;
}
static void TestT1_Release1Tail() {
    Section("[T1] NVSDK_WP_SetTelemetryEvaluateCallback (0x87C0) & AppState_Teardown (0x1BB40)");
    ResetTelemetryEvaluateCallbackForTest();
    g_cb1Calls = 0;
    g_cb2Calls = 0;
    CHECK(NVSDK_WP_SetTelemetryEvaluateCallback(&MockTelemetryCb1) == 1u,
          "first SetTelemetryEvaluateCallback returns 1");
    CHECK(g_telemetryEvaluateCallbackSlot == &g_telemetryEvaluateCallback,
          "callback slot pointer published");
    CHECK(g_telemetryEvaluateCallback == &MockTelemetryCb1,
          "first callback stored");
    CHECK(NVSDK_WP_SetTelemetryEvaluateCallback(&MockTelemetryCb2) == 1u,
          "second SetTelemetryEvaluateCallback returns 1");
    CHECK(g_telemetryEvaluateCallback == &MockTelemetryCb1,
          "set-once guard preserves first callback");
    TelemetryEvaluateDispatch(nullptr, nullptr);
    CHECK(g_cb1Calls == 1 && g_cb2Calls == 0,
          "TelemetryEvaluateDispatch invokes registered callback");
    ResetTelemetryEvaluateCallbackForTest();
    alignas(16) uint8_t appState[0x80]{};
    CHECK(AppState_Teardown(appState) == 1,
          "empty AppState_Teardown returns 1");
    void* svcVt[1] = {reinterpret_cast<void*>(&MockServiceDeletingDtor)};
    MockDeletingService mockSvc;
    mockSvc.vtable = svcVt;
    *reinterpret_cast<void**>(appState + 0x68) = &mockSvc;
    CHECK(AppState_Teardown(appState) == 1, "AppState_Teardown with service returns 1");
    CHECK(mockSvc.deleteCalls == 1 && mockSvc.lastFlags == 1,
          "service deleting dtor called with flags=1");
    CHECK(*reinterpret_cast<void**>(appState + 0x68) == nullptr,
          "service slot zeroed");
    CHECK(AppState_Teardown(appState) == 1 && mockSvc.deleteCalls == 1,
          "second AppState_Teardown is idempotent");
}
int main() {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    std::printf("================================================================\n");
    std::printf("warppulse host_contract_tests — release-1 host contract (release 2)\n");
    std::printf("================================================================\n");
    TestR1();
    TestR2();
    TestR3();
    TestR4();
    TestR5();
    TestR6();
    TestC1();
    TestC2();
    TestC3();
    TestSanitize();
    TestE1();
    TestE2();
    TestE3();
    TestE4();
    TestE5();
    TestE6();
    TestE7();
    TestE8();
    TestE9();
    TestE10();
    TestT1_Release1Tail();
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
