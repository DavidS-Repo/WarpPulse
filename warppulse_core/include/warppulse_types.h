#pragma once
#include <cstddef>
#include <cstdint>
#include "warppulse_params.h"
namespace warppulse::wp {
struct WPParameter;
struct LaunchService;
struct D3D12Resource;
struct ScatterBufferDesc;
namespace rdata {
inline constexpr const char* kNaLabel = "n/a";
inline constexpr double kFpsThreshold = 144.0;
inline constexpr double kSeedDivisor = 10000.0;
}
inline constexpr float kIdentityMatrix[16] = {
 1.0f, 0.0f, 0.0f, 0.0f,
 0.0f, 1.0f, 0.0f, 0.0f,
 0.0f, 0.0f, 1.0f, 0.0f,
 0.0f, 0.0f, 0.0f, 1.0f,
};
struct WPWarpPulseCore {
 const char* label;
 uint64_t f08;
 uint32_t f10;
 uint64_t f18;
 uint32_t f20;
 uint64_t f28;
 uint32_t f30;
 uint64_t f38;
 uint64_t f40;
 void* launchParam0;
 void* launchParam1;
 void* launchParam2;
 void* launchParam3;
 uint8_t f68;
 uint8_t pad069[7];
 float f70;
 uint32_t pad074;
 void* listSentinel;
 uint64_t liveCount;
 uint64_t bucketVecBegin;
 uint64_t bucketVecEnd;
 uint64_t bucketVecCap;
 uint64_t bucketMask;
 uint64_t bucketCount;
 LaunchService* service;
 uint64_t fB8;
 uint64_t fC0;
 uint32_t fC8;
 uint32_t mipLevel;
 uint8_t flagD0;
 uint8_t flagD1;
 uint32_t fD4;
 uint32_t deviceType;
};
static_assert(offsetof(WPWarpPulseCore, deviceType) == 0xD8, "core layout");
static_assert(sizeof(WPWarpPulseCore) == 0xE0, "core is 0xE0 bytes");
struct Subrect;
struct WarpPulseKernelParamsBlock {
 uint8_t reserved000[0x040];
 uint32_t outDimA;
 uint32_t outDimB;
 int32_t outputSubrect[4];
 int32_t backbufferSubrect[4];
 int32_t hudlessSubrect[4];
 int32_t uiSubrect[4];
 int32_t depthSubrect[4];
 int32_t mvSubrect[4];
 int32_t noWarpSubrect[4];
 uint32_t depthDimDup[2];
 uint32_t seed;
 float radiusR;
 float camRelMatrixA[16];
 float camRelMatrixB[16];
 uint8_t reserved148[4];
 uint32_t zero3BC;
 uint32_t one3C0;
 uint32_t frameId;
 float jitterX;
 float jitterY;
 bool flag3D0;
 bool backbufferFlag;
 uint8_t reserved162[6];
 uint32_t promotionFlag;
 uint8_t reserved16C[10];
 uint8_t flag3E6;
 uint8_t reserved177[5];
 uint32_t watchdogField;
 uint8_t reserved180[0x10];
 uint64_t matrixBufferVA;
};
static_assert(offsetof(WarpPulseKernelParamsBlock, seed) == 0x0C0, "seed @192");
static_assert(offsetof(WarpPulseKernelParamsBlock, radiusR) == 0x0C4, "R @196");
static_assert(offsetof(WarpPulseKernelParamsBlock, camRelMatrixA) == 0x0C8, "camRelA @200");
static_assert(offsetof(WarpPulseKernelParamsBlock, camRelMatrixB) == 0x108, "camRelB @264");
static_assert(offsetof(WarpPulseKernelParamsBlock, frameId) == 0x154, "FrameID @340");
static_assert(offsetof(WarpPulseKernelParamsBlock, jitterX) == 0x158, "jitterX");
static_assert(offsetof(WarpPulseKernelParamsBlock, promotionFlag) == 0x168, "promotion @360");
static_assert(offsetof(WarpPulseKernelParamsBlock, watchdogField) == 0x17C, "watchdog @380");
static_assert(offsetof(WarpPulseKernelParamsBlock, matrixBufferVA) == 0x190, "MatrixBuffer @400");
static_assert(sizeof(WarpPulseKernelParamsBlock) == 0x198,
 "kernel block is 408 bytes (ctor memset 0x198)");
struct MatrixBufferGpu {
 float m[16];
 float invM[16];
};
static_assert(sizeof(MatrixBufferGpu) == 128, "MatrixBuffer is 128 bytes");
struct WarpPulseFeatureEntry {
 uint64_t listLinkA;
 uint64_t listLinkB;
 uint32_t appInstanceId;
 uint32_t featureId;
 uint32_t stateField0;
 int32_t outputWidth;
 int32_t outputHeight;
 uint32_t seedCounter;
 float cachedWorldToView[16];
 float cachedViewToClip[16];
 float prevRenderedWorldToView[16];
 float prevRenderedViewToClip[16];
 float worldToView[16];
 float viewToClip[16];
 void* gpuObject;
 int32_t flag1B0;
 D3D12Resource* backbuffer;
 Subrect backbufferSubrect;
 D3D12Resource* hudlessColor;
 Subrect hudlessSubrect;
 D3D12Resource* uiColorAlpha;
 Subrect uiSubrect;
 D3D12Resource* motionVectors;
 Subrect mvSubrect;
 D3D12Resource* depth;
 Subrect depthSubrect;
 D3D12Resource* noWarpMask;
 Subrect noWarpSubrect;
 D3D12Resource* output;
 Subrect outputSubrect;
 ScatterBufferDesc* scatterBuffer;
 void* stateVtable;
 WarpPulseKernelParamsBlock kernelBlock;
};
static_assert(offsetof(WarpPulseFeatureEntry, appInstanceId) == 0x010, "entry key");
static_assert(offsetof(WarpPulseFeatureEntry, seedCounter) == 0x024, "seed");
static_assert(offsetof(WarpPulseFeatureEntry, cachedWorldToView) == 0x028, "cached W2V");
static_assert(offsetof(WarpPulseFeatureEntry, prevRenderedWorldToView) == 0x0A8, "prevW2V");
static_assert(offsetof(WarpPulseFeatureEntry, worldToView) == 0x128, "W2V");
static_assert(offsetof(WarpPulseFeatureEntry, viewToClip) == 0x168, "V2C");
static_assert(offsetof(WarpPulseFeatureEntry, gpuObject) == 0x1A8, "gpu obj");
static_assert(offsetof(WarpPulseFeatureEntry, backbuffer) == 0x1B8, "backbuffer");
static_assert(offsetof(WarpPulseFeatureEntry, output) == 0x248, "output");
static_assert(offsetof(WarpPulseFeatureEntry, scatterBuffer) == 0x260, "scatter");
static_assert(offsetof(WarpPulseFeatureEntry, stateVtable) == 0x268, "vtable");
static_assert(offsetof(WarpPulseFeatureEntry, kernelBlock) == 0x270, "kernel block");
static_assert(sizeof(WarpPulseFeatureEntry) == 0x408, "entry is 0x408 bytes");
struct HandleRegistryEntry {
 uint32_t keyHash;
 uint32_t f04;
 uint64_t f08;
 uint64_t f10;
 uint32_t f18;
 uint32_t f1C;
};
static_assert(sizeof(HandleRegistryEntry) == 0x20, "handle entry 0x20 bytes");
}
