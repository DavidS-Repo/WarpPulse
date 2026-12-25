#include <cstddef>
#include <cstdint>
#include <cmath>
#include <cstring>
#include "warppulse_types.h"
#include "warppulse_params.h"
#include "warppulse_interfaces.h"
#include "warppulse_registry.h"
#include "warppulse_matrix.h"
namespace warppulse::wp {
void String_ClearFree(void* s);
struct ResourceSubrectPair;
FeatureLookupResult* FeatureRegistry_LookupOrCreate(WPWarpPulseCore* core,
 FeatureLookupResult* out,
 const FeatureRegistryKey* key);
uint32_t WPWarpPulse_SanitizeResourceExtent(WPWarpPulseCore* core,
 LaunchService* service,
 ResourceSubrectPair* resourceSubrect,
 RoleNameSso* roleName);
int32_t ReleaseFeatureResources(void* launchParamBlock);
int32_t PreLaunchStep(void* launchStruct, void* const* launchParamSlot);
using TelemetryEvaluateFn = void (*)(const void* handleKey, const void* record);
TelemetryEvaluateFn g_telemetryEvaluateCallback = nullptr;
void TelemetryEvaluateDispatch(const void* handleKey, const void* record) {
 if (g_telemetryEvaluateCallback != nullptr) {
 g_telemetryEvaluateCallback(handleKey, record);
 }
}
namespace {
constexpr const char* kRoleNameOutput = "Output";
constexpr const char* kRoleNameHudlessColor = "HudlessColor";
constexpr const char* kRoleNameDepth = "Depth";
constexpr const char* kRoleNameBackbuffer = "Backbuffer";
constexpr const char* kRoleNameUIColorAlpha = "UIColorAlpha";
constexpr const char* kRoleNameMotionVectors = "MotionVectors";
constexpr const char* kRoleNameNoWarpMask = "NoWarpMask";
constexpr const char* kEvalName = "nv.wp.warppulse.Evaluate";
constexpr uint64_t kTelemetryOpaqueDescriptor[4] = {0, 0, 0, 0};
void StoreTelemetryU32(uint8_t* rec, size_t offset, uint32_t val) {
 std::memcpy(rec + offset, &val, sizeof(val));
}
void StoreTelemetryI32(uint8_t* rec, size_t offset, int32_t val) {
 std::memcpy(rec + offset, &val, sizeof(val));
}
void StoreTelemetryPtr(uint8_t* rec, size_t offset, const void* ptr) {
 std::memcpy(rec + offset, &ptr, sizeof(ptr));
}
void RoleNameSso_SetLiteral(RoleNameSso* s, const char* name) {
 const size_t len = std::strlen(name);
 std::memcpy(s->buf, name, len + 1);
 std::memset(s->buf + len + 1, 0, sizeof(s->buf) - (len + 1));
 s->size = len;
 s->capacity = 0xF;
}
float ClearSignBit(float v) {
 uint32_t bits = 0;
 std::memcpy(&bits, &v, sizeof(bits));
 bits &= matrix_const::kAbsMask;
 std::memcpy(&v, &bits, sizeof(v));
 return v;
}
float ComputeRotationSimilarity(const float* prevW2V, const float* w2vCopy) {
 float acc = 0.0f;
 for (int r = 0; r < 3; ++r) {
 const int base = r * 4;
 acc += prevW2V[base + 0] * w2vCopy[base + 0]
 + prevW2V[base + 1] * w2vCopy[base + 1]
 + prevW2V[base + 2] * w2vCopy[base + 2];
 }
 return acc;
}
}
namespace eval_detail {
struct ServiceVtable {
 int (*startEvaluate)(void* service, void* hostParams, uint32_t flag,
 const char* evalName);
 int (*checkGpuObject)(void* service, void* hostParams, int32_t flag,
 void* gpuObject);
 int (*queryExtent)(void* service, void* resource, void* outExtent);
 int (*reportState)(void* service, void* field268, void* hostParams,
 int32_t count, int32_t arg5, int32_t arg6);
 int (*finalizeResource)(void* service, void* hostParams, void* resource,
 uint32_t zero);
 int (*prepareScatterLaunch)(void* service, void* hostParams,
 void* scatterBuffer, void* out);
 int (*queryCachedMatrices)(void* service, void* outFlag);
 int (*querySeedScale)(void* service, double scale);
 int (*querySeedPair)(void* service, uint64_t* outA, uint64_t* outB);
 int (*endEvaluate)(void* service, void* hostParams);
};
struct LaunchParamBlock {
 void* core;
 void* stateField;
 void* kernelBlock;
};
static_assert(sizeof(LaunchParamBlock) == 24, "LaunchParamBlock is 24 bytes");
struct LaunchStruct {
 void* core;
 void* paramBlock;
};
static_assert(sizeof(LaunchStruct) == 16, "LaunchStruct is 16 bytes");
}
uint32_t WPWarpPulse_EvaluateFeature(WPWarpPulseCore* core, void* hostParams,
 const FeatureRegistryKey* handleKey,
 WPParameter* params) {
 if (hostParams == nullptr) {
 return 1;
 }
 const uint64_t keyQword = *reinterpret_cast<const uint64_t*>(handleKey);
 const int32_t featureId = static_cast<int32_t>(keyQword >> 32);
 const int32_t counter = static_cast<int32_t>(static_cast<uint32_t>(keyQword));
 const uint64_t bucket =
 static_cast<uint64_t>(static_cast<uint32_t>(featureId * 0x100 + counter)) &
 core->bucketMask;
 auto* sentinel = reinterpret_cast<WarpPulseFeatureEntry*>(core->listSentinel);
 auto* buckets = reinterpret_cast<BucketHeader*>(core->bucketVecBegin);
 WarpPulseFeatureEntry* foundEntry = nullptr;
 auto* walk = reinterpret_cast<WarpPulseFeatureEntry*>(buckets[bucket].field08);
 if (walk != sentinel) {
 while (true) {
 if (featureId == static_cast<int32_t>(walk->featureId) &&
 counter == static_cast<int32_t>(walk->appInstanceId)) {
 foundEntry = walk;
 break;
 }
 if (reinterpret_cast<uint64_t>(walk) == buckets[bucket].field00) {
 break;
 }
 walk = reinterpret_cast<WarpPulseFeatureEntry*>(walk->listLinkB);
 }
 }
 if (foundEntry == nullptr) {
 return static_cast<uint32_t>(WPResult::kResultFail04);
 }
 FeatureLookupResult lookup{};
 FeatureRegistryKey evalKey{static_cast<uint32_t>(counter),
 static_cast<uint32_t>(featureId)};
 FeatureLookupResult* plVar27 =
 FeatureRegistry_LookupOrCreate(core, &lookup, &evalKey);
 WarpPulseFeatureEntry* entry = plVar27->entry;
 uint32_t result = 1;
 auto* serviceVtable =
 *reinterpret_cast<eval_detail::ServiceVtable**>(core->service);
 serviceVtable->startEvaluate(core->service, hostParams, 1, kEvalName);
 uint32_t evaluateStarted = 1;
 (void)evaluateStarted;
 auto readIntParam = [&](const char* name, int32_t* dest) {
 if (params->GetByName(name, dest) != 1) {
 *dest = 0;
 }
 };
 if (serviceVtable->checkGpuObject(
 core->service, hostParams, entry->flag1B0, entry->gpuObject) != 0) {
 result = static_cast<uint32_t>(WPResult::kResultFail02);
 goto LAB_1800198b0;
 }
 if (params->GetByName(kRoleNameOutput, &entry->output) == 1 &&
 entry->output != nullptr) {
 readIntParam("WarpPulse.Output.Subrect.Base.X", &entry->outputSubrect.baseX);
 readIntParam("WarpPulse.Output.Subrect.Base.Y", &entry->outputSubrect.baseY);
 readIntParam("WarpPulse.Output.Subrect.Width", &entry->outputSubrect.width);
 readIntParam("WarpPulse.Output.Subrect.Height", &entry->outputSubrect.height);
 }
 {
 const uint32_t r = static_cast<uint32_t>(
 params->GetByName(kRoleNameHudlessColor, &entry->hudlessColor));
 if (r != 1 || entry->hudlessColor == nullptr) {
 goto LAB_1800173fc;
 }
 readIntParam("WarpPulse.HudlessColor.Subrect.Base.X", &entry->hudlessSubrect.baseX);
 readIntParam("WarpPulse.HudlessColor.Subrect.Base.Y", &entry->hudlessSubrect.baseY);
 readIntParam("WarpPulse.HudlessColor.Subrect.Width", &entry->hudlessSubrect.width);
 readIntParam("WarpPulse.HudlessColor.Subrect.Height", &entry->hudlessSubrect.height);
 }
 {
 const uint32_t r = static_cast<uint32_t>(
 params->GetByName(kRoleNameDepth, &entry->depth));
 if (r != 1 || entry->depth == nullptr) {
 goto LAB_1800173fc;
 }
 readIntParam("WarpPulse.Depth.Subrect.Base.X", &entry->depthSubrect.baseX);
 readIntParam("WarpPulse.Depth.Subrect.Base.Y", &entry->depthSubrect.baseY);
 readIntParam("WarpPulse.Depth.Subrect.Width", &entry->depthSubrect.width);
 readIntParam("WarpPulse.Depth.Subrect.Height", &entry->depthSubrect.height);
 }
 {
 const uint32_t r = static_cast<uint32_t>(
 params->GetByName(kRoleNameBackbuffer, &entry->backbuffer));
 if ((r & 0xFFF00000u) == 0xBAD00000u) {
 entry->backbuffer = nullptr;
 } else {
 readIntParam("WarpPulse.Backbuffer.Subrect.Base.X", &entry->backbufferSubrect.baseX);
 readIntParam("WarpPulse.Backbuffer.Subrect.Base.Y", &entry->backbufferSubrect.baseY);
 readIntParam("WarpPulse.Backbuffer.Subrect.Width", &entry->backbufferSubrect.width);
 readIntParam("WarpPulse.Backbuffer.Subrect.Height", &entry->backbufferSubrect.height);
 }
 }
 {
 const uint32_t r = static_cast<uint32_t>(
 params->GetByName(kRoleNameUIColorAlpha, &entry->uiColorAlpha));
 if ((r & 0xFFF00000u) == 0xBAD00000u) {
 entry->uiColorAlpha = nullptr;
 } else {
 readIntParam("WarpPulse.UIColorAlpha.Subrect.Base.X", &entry->uiSubrect.baseX);
 readIntParam("WarpPulse.UIColorAlpha.Subrect.Base.Y", &entry->uiSubrect.baseY);
 readIntParam("WarpPulse.UIColorAlpha.Subrect.Width", &entry->uiSubrect.width);
 readIntParam("WarpPulse.UIColorAlpha.Subrect.Height", &entry->uiSubrect.height);
 }
 }
 {
 const uint32_t r = static_cast<uint32_t>(
 params->GetByName(kRoleNameMotionVectors, &entry->motionVectors));
 if ((r & 0xFFF00000u) == 0xBAD00000u) {
 entry->motionVectors = nullptr;
 } else {
 readIntParam("WarpPulse.MV.Subrect.Base.X", &entry->mvSubrect.baseX);
 readIntParam("WarpPulse.MV.Subrect.Base.Y", &entry->mvSubrect.baseY);
 readIntParam("WarpPulse.MV.Subrect.Width", &entry->mvSubrect.width);
 readIntParam("WarpPulse.MV.Subrect.Height", &entry->mvSubrect.height);
 }
 }
 {
 const uint32_t r = static_cast<uint32_t>(
 params->GetByName(kRoleNameNoWarpMask, &entry->noWarpMask));
 if ((r & 0xFFF00000u) == 0xBAD00000u) {
 entry->noWarpMask = nullptr;
 } else {
 readIntParam("WarpPulse.NoWarpMask.Subrect.Base.X", &entry->noWarpSubrect.baseX);
 readIntParam("WarpPulse.NoWarpMask.Subrect.Base.Y", &entry->noWarpSubrect.baseY);
 readIntParam("WarpPulse.NoWarpMask.Subrect.Width", &entry->noWarpSubrect.width);
 readIntParam("WarpPulse.NoWarpMask.Subrect.Height", &entry->noWarpSubrect.height);
 }
 }
 {
 RoleNameSso role{};
 ResourceSubrectPair* pair;
 RoleNameSso_SetLiteral(&role, kRoleNameOutput);
 pair = reinterpret_cast<ResourceSubrectPair*>(&entry->output);
 if (WPWarpPulse_SanitizeResourceExtent(core, core->service, pair, &role) != 1) {
 entry->output = nullptr;
 }
 RoleNameSso_SetLiteral(&role, kRoleNameHudlessColor);
 pair = reinterpret_cast<ResourceSubrectPair*>(&entry->hudlessColor);
 if (WPWarpPulse_SanitizeResourceExtent(core, core->service, pair, &role) != 1) {
 entry->hudlessColor = nullptr;
 }
 RoleNameSso_SetLiteral(&role, kRoleNameDepth);
 pair = reinterpret_cast<ResourceSubrectPair*>(&entry->depth);
 if (WPWarpPulse_SanitizeResourceExtent(core, core->service, pair, &role) != 1) {
 entry->depth = nullptr;
 }
 }
 {
 RoleNameSso role{};
 RoleNameSso_SetLiteral(&role, kRoleNameBackbuffer);
 D3D12Resource* bbRes = entry->backbuffer;
 if (bbRes == nullptr) {
 String_ClearFree(&role);
 goto LAB_180017e27;
 }
 if (core->deviceType == 2 &&
 *reinterpret_cast<uint64_t*>(bbRes) == 0) {
 LAB_180017e0f:
 String_ClearFree(&role);
 entry->backbuffer = nullptr;
 } else {
 uint64_t extent = 0;
 if (serviceVtable->queryExtent(core->service, bbRes, &extent) != 0) {
 goto LAB_180017e0f;
 }
 const int32_t extentW = static_cast<int32_t>(static_cast<uint32_t>(extent));
 const int32_t extentH = static_cast<int32_t>(static_cast<uint32_t>(extent >> 32));
 const int32_t bbW = entry->backbufferSubrect.width;
 const int32_t bbH = entry->backbufferSubrect.height;
 if (bbW == 0) {
 if (entry->backbufferSubrect.height != 0 ||
 entry->backbufferSubrect.baseX != 0 ||
 entry->backbufferSubrect.baseY != 0) {
 goto LAB_180017df6;
 }
 entry->backbufferSubrect.width = extentW;
 entry->backbufferSubrect.height = extentH;
 String_ClearFree(&role);
 } else {
 if (bbW < 1 || bbH < 1 ||
 entry->backbufferSubrect.baseX < 0 ||
 entry->backbufferSubrect.baseY < 0) {
 LAB_180017df6:
 goto LAB_180017e0f;
 }
 if (extentW < entry->backbufferSubrect.baseX + bbW ||
 extentH < entry->backbufferSubrect.baseY + bbH) {
 goto LAB_180017e0f;
 }
 String_ClearFree(&role);
 }
 }
 LAB_180017e27:
 ;
 }
 {
 RoleNameSso role{};
 RoleNameSso_SetLiteral(&role, kRoleNameUIColorAlpha);
 D3D12Resource* uiRes = entry->uiColorAlpha;
 if (uiRes == nullptr) {
 String_ClearFree(&role);
 goto LAB_18001805e;
 }
 if (core->deviceType == 2 &&
 *reinterpret_cast<uint64_t*>(uiRes) == 0) {
 LAB_18001804f:
 String_ClearFree(&role);
 entry->uiColorAlpha = nullptr;
 } else {
 uint64_t extent = 0;
 if (serviceVtable->queryExtent(core->service, uiRes, &extent) != 0) {
 goto LAB_18001804f;
 }
 const int32_t extentW = static_cast<int32_t>(static_cast<uint32_t>(extent));
 const int32_t extentH = static_cast<int32_t>(static_cast<uint32_t>(extent >> 32));
 const int32_t uiW = entry->uiSubrect.width;
 const int32_t uiH = entry->uiSubrect.height;
 if (uiW == 0) {
 if (entry->uiSubrect.height != 0 ||
 entry->uiSubrect.baseX != 0 ||
 entry->uiSubrect.baseY != 0) {
 goto LAB_180018036;
 }
 entry->uiSubrect.width = extentW;
 entry->uiSubrect.height = extentH;
 String_ClearFree(&role);
 } else {
 if (uiW < 1 || uiH < 1 ||
 entry->uiSubrect.baseX < 0 ||
 entry->uiSubrect.baseY < 0) {
 LAB_180018036:
 goto LAB_18001804f;
 }
 if (extentW < entry->uiSubrect.baseX + uiW ||
 extentH < entry->uiSubrect.baseY + uiH) {
 goto LAB_18001804f;
 }
 String_ClearFree(&role);
 }
 }
 LAB_18001805e:
 ;
 }
 {
 RoleNameSso role{};
 ResourceSubrectPair* pair;
 RoleNameSso_SetLiteral(&role, kRoleNameMotionVectors);
 pair = reinterpret_cast<ResourceSubrectPair*>(&entry->motionVectors);
 if (WPWarpPulse_SanitizeResourceExtent(core, core->service, pair, &role) != 1) {
 entry->motionVectors = nullptr;
 }
 RoleNameSso_SetLiteral(&role, kRoleNameNoWarpMask);
 pair = reinterpret_cast<ResourceSubrectPair*>(&entry->noWarpMask);
 if (WPWarpPulse_SanitizeResourceExtent(core, core->service, pair, &role) != 1) {
 entry->noWarpMask = nullptr;
 }
 }
 uint32_t alreadyRendered;
 uint64_t outExtent;
 float jitterX;
 float jitterY;
 int32_t depthInverted;
 int32_t isRenderedFrame;
 int32_t frameId;
 int32_t usePremultiplyUIAlpha;
 uint32_t twoDegreePromotion;
 eval_detail::LaunchParamBlock launchParamBlock;
 eval_detail::LaunchStruct launchStruct;
 uint64_t scatterLaunchOut;
 uint32_t cachedMatricesFlag;
 uint64_t seedA;
 uint64_t seedB;
 uint8_t telemetryRecord[600];
 {
 uint32_t evalFlags = 0;
 const uint32_t rEvalFlags = static_cast<uint32_t>(
 params->GetByName("WarpPulse.EvalFlags", &evalFlags));
 alreadyRendered = 0;
 if ((rEvalFlags & 0xFFF00000u) != 0xBAD00000u) {
 alreadyRendered = evalFlags & 1;
 }
 }
 (void)alreadyRendered;
 if (serviceVtable->queryExtent(core->service, entry->output, &outExtent) != 0) {
 result = static_cast<uint32_t>(WPResult::kResultFail02);
 goto LAB_1800198b0;
 }
 if (entry->outputSubrect.width > entry->outputWidth ||
 entry->outputSubrect.height > entry->outputHeight) {
 goto LAB_1800173fc;
 }
 jitterX = 0.0f;
 if (params->GetByName("Jitter.Offset.X", &jitterX) != 1) { jitterX = 0.0f; }
 jitterY = 0.0f;
 if (params->GetByName("Jitter.Offset.Y", &jitterY) != 1) { jitterY = 0.0f; }
 depthInverted = 1;
 if (params->GetByName("WarpPulse.DepthInverted", &depthInverted) != 1) {
 depthInverted = 1;
 }
 isRenderedFrame = 0;
 if (params->GetByName("WarpPulse.IsRenderedFrame", &isRenderedFrame) != 1) {
 isRenderedFrame = 0;
 }
 frameId = 0;
 if (params->GetByName("WarpPulse.FrameID", &frameId) != 1) { frameId = 0; }
 usePremultiplyUIAlpha = 0;
 if (params->GetByName("WarpPulse.UsePremultiplyUIAlpha", &usePremultiplyUIAlpha) != 1) {
 usePremultiplyUIAlpha = 0;
 }
 (void)isRenderedFrame;
 {
 auto* blk = &entry->kernelBlock;
 std::memset(blk, 0, sizeof(*blk));
 blk->reserved16C[0] = 1;
 blk->jitterX = jitterX;
 blk->jitterY = jitterY;
 blk->flag3D0 = (depthInverted != 0);
 blk->backbufferFlag =
 (entry->backbuffer != nullptr && core->flagD1 != 0) ? 1 : 0;
 blk->outDimA = static_cast<uint32_t>(static_cast<uint32_t>(outExtent));
 blk->outDimB = static_cast<uint32_t>(static_cast<uint32_t>(outExtent >> 32));
 blk->outputSubrect[0] = entry->outputSubrect.baseX;
 blk->outputSubrect[1] = entry->outputSubrect.baseY;
 blk->outputSubrect[2] = entry->outputSubrect.width;
 blk->outputSubrect[3] = entry->outputSubrect.height;
 blk->zero3BC = 0;
 blk->one3C0 = 1;
 blk->frameId = static_cast<uint32_t>(frameId);
 {
 const uint32_t mipShift =
 (static_cast<int8_t>(core->mipLevel) + 2) & 0x1f;
 blk->radiusR = (static_cast<float>(static_cast<uint32_t>(entry->outputSubrect.width)) *
 static_cast<float>(1u << mipShift)) / 2160.0f;
 }
 blk->backbufferSubrect[0] = entry->backbufferSubrect.baseX;
 blk->backbufferSubrect[1] = entry->backbufferSubrect.baseY;
 blk->backbufferSubrect[2] = entry->backbufferSubrect.width;
 blk->backbufferSubrect[3] = entry->backbufferSubrect.height;
 blk->hudlessSubrect[0] = entry->hudlessSubrect.baseX;
 blk->hudlessSubrect[1] = entry->hudlessSubrect.baseY;
 blk->hudlessSubrect[2] = entry->hudlessSubrect.width;
 blk->hudlessSubrect[3] = entry->hudlessSubrect.height;
 blk->uiSubrect[0] = entry->uiSubrect.baseX;
 blk->uiSubrect[1] = entry->uiSubrect.baseY;
 blk->uiSubrect[2] = entry->uiSubrect.width;
 blk->uiSubrect[3] = entry->uiSubrect.height;
 blk->depthSubrect[0] = entry->depthSubrect.baseX;
 blk->depthSubrect[1] = entry->depthSubrect.baseY;
 blk->depthSubrect[2] = entry->depthSubrect.width;
 blk->depthSubrect[3] = entry->depthSubrect.height;
 blk->mvSubrect[0] = entry->mvSubrect.baseX;
 blk->mvSubrect[1] = entry->mvSubrect.baseY;
 blk->mvSubrect[2] = entry->mvSubrect.width;
 blk->mvSubrect[3] = entry->mvSubrect.height;
 blk->noWarpSubrect[0] = entry->noWarpSubrect.baseX;
 blk->noWarpSubrect[1] = entry->noWarpSubrect.baseY;
 blk->noWarpSubrect[2] = entry->noWarpSubrect.width;
 blk->noWarpSubrect[3] = entry->noWarpSubrect.height;
 blk->flag3E6 = (usePremultiplyUIAlpha != 0);
 blk->depthDimDup[0] = static_cast<uint32_t>(entry->depthSubrect.width);
 blk->depthDimDup[1] = static_cast<uint32_t>(entry->depthSubrect.height);
 blk->seed = entry->seedCounter;
 entry->seedCounter += 0x101;
 twoDegreePromotion = 0;
 blk->promotionFlag = (jitterX != 0.0f || jitterY != 0.0f) ? 1 : 0;
 }
 (void)twoDegreePromotion;
 if (entry->scatterBuffer == nullptr) {
 ScatterBufferDesc desc{};
 desc.width = static_cast<uint32_t>(entry->outputWidth);
 desc.height = static_cast<uint32_t>(entry->outputHeight);
 desc.field08 = 0xFFFFFFFFu;
 desc.field0C = 8u;
 desc.field10 = 1u;
 desc.field14 = 0u;
 desc.field18 = 1u;
 desc.field1C = 0u;
 desc.field20 = 0u;
 const int32_t createR = core->service->CreateScatterBuffer(
 &desc, reinterpret_cast<void**>(&entry->scatterBuffer), "scatterBuffer64");
 if (createR != 0) {
 result = static_cast<uint32_t>(WPResult::kResultFail02);
 goto LAB_1800198b0;
 }
 const int32_t finalizeR = core->service->FinalizeScatterBuffer(
 hostParams, entry->scatterBuffer);
 if (finalizeR != 0) {
 core->service->ResizeScatterBuffer(hostParams, entry->scatterBuffer, 0x400);
 }
 }
 std::memcpy(entry->kernelBlock.camRelMatrixA, kIdentityMatrix,
 sizeof(kIdentityMatrix));
 std::memcpy(entry->kernelBlock.camRelMatrixB, kIdentityMatrix,
 sizeof(kIdentityMatrix));
 if (isRenderedFrame == 0) {
 uint64_t matrixBuffer = 0;
 const uint32_t mbRet = static_cast<uint32_t>(
 params->GetByName(param_name::MatrixBuffer, &matrixBuffer));
 if ((mbRet & 0xFFF00000u) != 0xBAD00000u && matrixBuffer != 0) {
 const int32_t vaRet = core->service->SetMatrixBufferVa(
 reinterpret_cast<void*>(static_cast<uintptr_t>(matrixBuffer)),
 reinterpret_cast<uint64_t>(&entry->kernelBlock.matrixBufferVA));
 if (vaRet != 0) {
 result = static_cast<uint32_t>(WPResult::kResultFail02);
 goto LAB_1800198b0;
 }
 } else {
 const float* w2vPtr = nullptr;
 const float* v2cPtr = nullptr;
 const float* prevW2vPtr = nullptr;
 const float* prevV2cPtr = nullptr;
 bool matricesOk = false;
 if (params->GetByName(param_name::WorldToViewMatrix, &w2vPtr) == 1) {
 std::memcpy(entry->worldToView, w2vPtr, sizeof(entry->worldToView));
 if (params->GetByName(param_name::ViewToClipMatrix, &v2cPtr) == 1) {
 std::memcpy(entry->viewToClip, v2cPtr, sizeof(entry->viewToClip));
 if (params->GetByName(param_name::PrevRenderedWorldToViewMatrix,
 &prevW2vPtr) == 1) {
 std::memcpy(entry->prevRenderedWorldToView, prevW2vPtr,
 sizeof(entry->prevRenderedWorldToView));
 if (params->GetByName(param_name::PrevRenderedViewToClipMatrix,
 &prevV2cPtr) == 1) {
 std::memcpy(entry->prevRenderedViewToClip, prevV2cPtr,
 sizeof(entry->prevRenderedViewToClip));
 matricesOk = true;
 }
 }
 }
 }
 if (!matricesOk) {
 result = static_cast<uint32_t>(WPResult::kResultFail05);
 goto LAB_1800198b0;
 }
 float w2vCopy[16];
 std::memcpy(w2vCopy, entry->worldToView, sizeof(w2vCopy));
 bool eqMask[16];
 BuildEqualityMask(eqMask, w2vCopy, entry->prevRenderedWorldToView,
 matrix_const::kEpsilon);
 if (IsAllEqualMask(eqMask) != 0) {
 BuildEqualityMask(eqMask, entry->viewToClip, entry->viewToClip,
 matrix_const::kEpsilon);
 if (IsAllEqualMask(eqMask) != 0) {
 entry->kernelBlock.promotionFlag = 0;
 isRenderedFrame = 1;
 goto LAB_18001931b;
 }
 }
 float invW2V[16];
 InverseRigid(invW2V, w2vCopy);
 float projScale[16];
 if (!TryExtractProjectionScale_Fast(projScale, entry->viewToClip)) {
 ExtractProjectionScale_General(projScale, entry->viewToClip);
 }
 float packedP[16];
 std::memcpy(packedP, projScale, sizeof(packedP));
 float invPrevW2V[16];
 InverseRigid(invPrevW2V, entry->prevRenderedWorldToView);
 const float firstR0[4] = {invW2V[0], invW2V[1], invW2V[2], 0.0f};
 const float firstR1[4] = {invW2V[4], invW2V[5], invW2V[6], 0.0f};
 const float firstR2[4] = {invW2V[8], invW2V[9], invW2V[10], 0.0f};
 const float firstR3[4] = {0.0f, 0.0f, 0.0f, 1.0f};
 float firstChain[16];
 CopyRowsFromFloat4(firstChain, firstR0, firstR1, firstR2, firstR3);
 const float secondR0[4] = {invPrevW2V[0], invPrevW2V[1], invPrevW2V[2], 0.0f};
 const float secondR1[4] = {invPrevW2V[4], invPrevW2V[5], invPrevW2V[6], 0.0f};
 const float secondR2[4] = {invPrevW2V[8], invPrevW2V[9], invPrevW2V[10], 0.0f};
 const float secondR3[4] = {
 invPrevW2V[12] - invW2V[12],
 invPrevW2V[13] - invW2V[13],
 invPrevW2V[14] - invW2V[14],
 1.0f,
 };
 float secondChain[16];
 CopyRowsFromFloat4(secondChain, secondR0, secondR1, secondR2, secondR3);
 float invSecondChain[16];
 InverseRigid(invSecondChain, secondChain);
 float chain[16];
 MatrixMultiply(chain, firstChain, invSecondChain);
 float m1[16];
 MatrixMultiply(m1, packedP, chain);
 float matM[16];
 MatrixMultiply(matM, m1, entry->prevRenderedViewToClip);
 float matX[16];
 std::memcpy(matX, matM, sizeof(matX));
 float invX[16];
 ExtractProjectionScale_General(invX, matX);
 bool finiteMask[16];
 for (int i = 0; i < 16; ++i) {
 uint32_t bits = 0;
 std::memcpy(&bits, &matX[i], sizeof(bits));
 finiteMask[i] = ((bits & 0x7F800000u) != 0x7F800000u);
 }
 if (IsAllEqualMask(finiteMask) != 0) {
 MatrixTranspose(entry->kernelBlock.camRelMatrixA, matX);
 MatrixTranspose(entry->kernelBlock.camRelMatrixB, invX);
 }
 const float similarity = ComputeRotationSimilarity(
 entry->prevRenderedWorldToView, w2vCopy);
 const float cosTheta =
 (similarity - matrix_const::kOne) * matrix_const::kHalf;
 const float upperClamped =
 (matrix_const::kOne <= cosTheta) ? matrix_const::kOne : cosTheta;
 const float clampedCos =
 (matrix_const::kNegOne < upperClamped) ? upperClamped
 : matrix_const::kNegOne;
 const float angleRad = std::acosf(clampedCos);
 const float degrees = angleRad * matrix_const::kRadToDeg;
 constexpr float kProjProbe[4] = {0.0f, 0.0f, 0.5f, 1.0f};
 constexpr float kDivGuard = 1.0e-8f;
 float projX = 0.0f;
 float projY = 0.0f;
 float projW = 0.0f;
 for (int k = 0; k < 4; ++k) {
 const float c = kProjProbe[k];
 projX += c * matX[4 * k + 0];
 projY += c * matX[4 * k + 1];
 projW += c * matX[4 * k + 3];
 }
 const float invProjW = matrix_const::kOne / (projW + kDivGuard);
 const float absProjY = ClearSignBit(projY * invProjW);
 const float absProjX = ClearSignBit(invProjW * projX);
 const float maxProj = (absProjY <= absProjX) ? absProjX : absProjY;
 if (degrees < matrix_const::kTwoDegrees) {
 twoDegreePromotion &= 0xFFu;
 if (maxProj <= matrix_const::kOne && maxProj != matrix_const::kOne) {
 twoDegreePromotion = 1;
 }
 }
 goto LAB_18001931b;
 }
 }
LAB_18001931b:
 launchParamBlock.core = core;
 launchParamBlock.stateField = &entry->stateField0;
 launchParamBlock.kernelBlock = &entry->kernelBlock;
 launchStruct.core = core;
 launchStruct.paramBlock = &launchParamBlock;
 if (core->deviceType == 0 ||
 ReleaseFeatureResources(&launchParamBlock) == 0) {
 if (isRenderedFrame == 0 &&
 (alreadyRendered != 0 ||
 (static_cast<int32_t>(entry->kernelBlock.outDimA) ==
 entry->kernelBlock.outputSubrect[2] &&
 static_cast<int32_t>(entry->kernelBlock.outDimB) ==
 entry->kernelBlock.outputSubrect[3]))) {
LAB_180019414:
 const uint32_t depthDupW = entry->kernelBlock.depthDimDup[0];
 const float depthTilesY = static_cast<float>(
 (entry->kernelBlock.depthDimDup[1] + 14u) / 15u);
 (void)depthTilesY;
 const uint32_t outSubW = static_cast<uint32_t>(
 entry->kernelBlock.outputSubrect[2]);
 scatterLaunchOut = 0;
 if (serviceVtable->prepareScatterLaunch(
 core->service, hostParams, entry->scatterBuffer,
 &scatterLaunchOut) == 0) {
 if (static_cast<uint8_t>(twoDegreePromotion) == 0) {
 if (PreLaunchStep(&launchStruct, &core->launchParam0) != 0 ||
 serviceVtable->reportState(
 core->service, &entry->stateVtable, hostParams,
 static_cast<int32_t>((depthDupW + 14u) / 15u),
 0, 0) != 0 ||
 serviceVtable->finalizeResource(
 core->service, hostParams, entry->scatterBuffer,
 0) != 0 ||
 PreLaunchStep(&launchStruct, &core->launchParam1) != 0) {
 goto LAB_180019581;
 }
 } else {
 if (PreLaunchStep(&launchStruct, &core->launchParam3) != 0) {
 result = static_cast<uint32_t>(WPResult::kResultFail02);
 goto LAB_1800198b0;
 }
 }
 if (serviceVtable->reportState(
 core->service, &entry->stateVtable, hostParams,
 static_cast<int32_t>((outSubW + 15u) >> 4),
 0, 0) == 0) {
 if (serviceVtable->finalizeResource(
 core->service, hostParams, entry->output, 0) != 0) {
 result = static_cast<uint32_t>(WPResult::kResultFail02);
 goto LAB_1800198b0;
 }
 goto LAB_1800195bd;
 }
 }
 } else {
 if (PreLaunchStep(&launchStruct, &core->launchParam2) == 0 &&
 serviceVtable->reportState(
 core->service, &entry->stateVtable, hostParams,
 static_cast<int32_t>((entry->kernelBlock.outDimA + 15u) >> 4),
 0, 0) == 0 &&
 serviceVtable->finalizeResource(
 core->service, hostParams, entry->output, 0) == 0) {
 if (isRenderedFrame == 0) {
 goto LAB_180019414;
 }
LAB_1800195bd:
 cachedMatricesFlag = 0;
 if (serviceVtable->queryCachedMatrices(
 core->service, &cachedMatricesFlag) == 0) {
 std::memcpy(entry->cachedWorldToView, entry->worldToView,
 sizeof(entry->cachedWorldToView));
 std::memcpy(entry->cachedViewToClip, entry->viewToClip,
 sizeof(entry->cachedViewToClip));
 if (serviceVtable->querySeedScale(
 core->service, rdata::kSeedDivisor) == 0) {
 const auto& kb = entry->kernelBlock;
 std::memset(telemetryRecord, 0, sizeof(telemetryRecord));
 StoreTelemetryI32(telemetryRecord, 0, -1);
 StoreTelemetryU32(telemetryRecord, 4,
 static_cast<uint32_t>(kb.hudlessSubrect[2]));
 StoreTelemetryU32(telemetryRecord, 8,
 static_cast<uint32_t>(kb.hudlessSubrect[3]));
 StoreTelemetryU32(telemetryRecord, 24,
 static_cast<uint32_t>(entry->outputWidth));
 StoreTelemetryU32(telemetryRecord, 28,
 static_cast<uint32_t>(entry->outputHeight));
 StoreTelemetryPtr(telemetryRecord, 48, kTelemetryOpaqueDescriptor);
 StoreTelemetryPtr(telemetryRecord, 56, kTelemetryOpaqueDescriptor);
 StoreTelemetryU32(telemetryRecord, 80, 4u);
 StoreTelemetryU32(telemetryRecord, 84, 2u);
 StoreTelemetryU32(telemetryRecord, 124,
 static_cast<uint32_t>(kb.hudlessSubrect[2]));
 StoreTelemetryU32(telemetryRecord, 128,
 static_cast<uint32_t>(kb.hudlessSubrect[3]));
 StoreTelemetryU32(telemetryRecord, 132,
 static_cast<uint32_t>(kb.hudlessSubrect[0]));
 StoreTelemetryU32(telemetryRecord, 136,
 static_cast<uint32_t>(kb.hudlessSubrect[1]));
 StoreTelemetryU32(telemetryRecord, 140,
 static_cast<uint32_t>(kb.mvSubrect[2]));
 StoreTelemetryU32(telemetryRecord, 144,
 static_cast<uint32_t>(kb.mvSubrect[3]));
 StoreTelemetryU32(telemetryRecord, 148,
 static_cast<uint32_t>(kb.mvSubrect[0]));
 StoreTelemetryU32(telemetryRecord, 152,
 static_cast<uint32_t>(kb.mvSubrect[1]));
 StoreTelemetryU32(telemetryRecord, 156,
 static_cast<uint32_t>(kb.mvSubrect[3]));
 StoreTelemetryU32(telemetryRecord, 160,
 static_cast<uint32_t>(kb.mvSubrect[2]));
 seedA = 0;
 seedB = 0;
 serviceVtable->querySeedPair(core->service, &seedA, &seedB);
 StoreTelemetryI32(telemetryRecord, 176,
 static_cast<int32_t>(seedA) / 1000000);
 StoreTelemetryU32(telemetryRecord, 180,
 static_cast<uint32_t>(kb.depthSubrect[2]));
 StoreTelemetryU32(telemetryRecord, 184,
 static_cast<uint32_t>(kb.depthSubrect[3]));
 telemetryRecord[189] =
 (std::memcmp(entry->prevRenderedWorldToView,
 entry->cachedWorldToView, 0x40) == 0)
 ? 1u
 : 0u;
 TelemetryEvaluateDispatch(handleKey, telemetryRecord);
 evaluateStarted = 0;
 serviceVtable->endEvaluate(core->service, hostParams);
 } else {
 result = static_cast<uint32_t>(WPResult::kResultFail02);
 }
 } else {
 result = static_cast<uint32_t>(WPResult::kResultFail02);
 }
 goto LAB_1800198b0;
 }
 }
 }
LAB_180019581:
 result = static_cast<uint32_t>(WPResult::kResultFail02);
 goto LAB_1800198b0;
LAB_1800173fc:
 result = static_cast<uint32_t>(WPResult::kResultFail05);
LAB_1800198b0:
 if (evaluateStarted != 0) {
 serviceVtable->endEvaluate(core->service, hostParams);
 }
 return result;
}
}
