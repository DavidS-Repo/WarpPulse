#pragma once
#include <cstddef>
#include <cstdint>
namespace sl::predict {
struct IParameters;
struct ICompute;
struct IFrameToken;
struct JsonValue;
enum class Result : uint32_t {
 eOk = 0x00,
 eErrorInvalidCall = 0x13,
 eErrorInvalidParameter = 0x14,
 eErrorNotInitialized = 0x15,
 eErrorInvalidKey = 0x19,
 eErrorInvalidIntegration = 0x26,
};
inline constexpr uint32_t kFeaturePredict = 3u;
inline constexpr size_t kCameraRingSize = 6u;
inline constexpr size_t kSimStartRingSize = 120u;
struct StructType {
 uint64_t lo;
 uint64_t hi;
 constexpr bool operator==(const StructType& other) const noexcept = default;
};
static_assert(sizeof(StructType) == 0x10);
inline constexpr StructType kFrameTokenGuid{
 0x4171DB84830A0F35ULL, 0x189B4906B25904A8ULL,
};
inline constexpr StructType kPclMarkerGuid{
 0x420E023CCFA32F9BULL, 0xB6894FB732685690ULL,
};
inline constexpr StructType kPredictMarkerGuid{
 0x4C37F963E268B3DCULL, 0x2126138E04AF7697ULL,
};
inline constexpr StructType kPredictOptionsGuid{
 0x49026D0BF03AF81AULL, 0x3454215E96C451A6ULL,
};
inline constexpr StructType kPredictInternalSharedDataGuid{
 0x44D8B6B69FB3064EULL, 0x5189F4729470D882ULL,
};
inline constexpr StructType kPredictStateGuid{
 0x4728DAF9F0BB5985ULL, 0x8979BDA280AEFDB2ULL,
};
inline constexpr StructType kPclOptionsGuid{
 0x420E023CCFA32F9BULL, 0xB4894FB732685690ULL,
};
inline constexpr StructType kPclStateGuid{
 0x420E023CCFA32F9BULL, 0xB5894FB732685690ULL,
};
inline constexpr StructType kPredictPredictedCameraDataGuid{
 0x4C85A8078B960090ULL, 0x6C060D9569102FB0ULL,
};
inline constexpr StructType kPredictCameraDataGuid{
 0x00000000C83CBB02ULL, 0x0000000000000000ULL,
};
struct BaseStructure {
 const BaseStructure* next;
 StructType structType;
 uint64_t structVersion;
};
static_assert(sizeof(BaseStructure) == 0x20);
struct Float4x4 {
 float m[16];
};
static_assert(sizeof(Float4x4) == 0x40);
struct MsvcSsoString {
 union {
 char buf[16];
 char* ptr;
 };
 uint64_t size;
 uint64_t capacity;
 const char* c_str() const noexcept {
 return capacity > 0x0Fu ? ptr : buf;
 }
};
static_assert(sizeof(MsvcSsoString) == 0x20);
struct alignas(8) MtxStorage {
 uint8_t opaque[0x50];
};
static_assert(sizeof(MtxStorage) == 0x50);
struct alignas(8) CndStorage {
 uint8_t opaque[0x48];
};
static_assert(sizeof(CndStorage) == 0x48);
struct PredictOptions {
 BaseStructure base;
 uint32_t mode;
 uint32_t frameLimitUs;
 uint8_t useMarkersToOptimize;
 uint8_t pad29;
 uint16_t virtualKey;
 uint32_t idThread;
};
static_assert(sizeof(PredictOptions) == 0x30);
static_assert(offsetof(PredictOptions, mode) == 0x20);
static_assert(offsetof(PredictOptions, frameLimitUs) == 0x24);
static_assert(offsetof(PredictOptions, useMarkersToOptimize) == 0x28);
static_assert(offsetof(PredictOptions, virtualKey) == 0x2A);
static_assert(offsetof(PredictOptions, idThread) == 0x2C);
struct PredictMarkerStruct {
 BaseStructure base;
 uint32_t marker;
 uint32_t pad24;
};
static_assert(sizeof(PredictMarkerStruct) == 0x28);
struct PredictState {
 BaseStructure base;
 uint8_t lowLatencyAvailable;
 uint8_t latencyReportAvailable;
 uint16_t pad22;
 uint32_t statsWindowMessage;
 uint8_t frameReports[0x2600];
 uint8_t flashIndicatorDriverControlled;
 uint8_t pad2629[7];
};
static_assert(offsetof(PredictState, lowLatencyAvailable) == 0x0020);
static_assert(offsetof(PredictState, latencyReportAvailable) == 0x0021);
static_assert(offsetof(PredictState, statsWindowMessage) == 0x0024);
static_assert(offsetof(PredictState, flashIndicatorDriverControlled) == 0x2628);
struct PredictCameraData {
 BaseStructure base;
 Float4x4 worldToView;
 Float4x4 viewToClip;
 Float4x4 prevWorldToView;
 Float4x4 prevViewToClip;
};
static_assert(sizeof(PredictCameraData) == 0x120);
static_assert(offsetof(PredictCameraData, worldToView) == 0x20);
static_assert(offsetof(PredictCameraData, viewToClip) == 0x60);
static_assert(offsetof(PredictCameraData, prevWorldToView) == 0xA0);
static_assert(offsetof(PredictCameraData, prevViewToClip) == 0xE0);
struct PredictPredictedCameraData {
 BaseStructure base;
 Float4x4 predictedViewToWorld;
 Float4x4 viewToClip;
};
static_assert(sizeof(PredictPredictedCameraData) == 0xA0);
static_assert(offsetof(PredictPredictedCameraData, predictedViewToWorld) == 0x20);
static_assert(offsetof(PredictPredictedCameraData, viewToClip) == 0x60);
struct PredictedCameraLookupResult {
 PredictPredictedCameraData data;
 uint8_t valid;
 uint8_t padA1[7];
};
static_assert(offsetof(PredictedCameraLookupResult, valid) == 0xA0);
struct CameraLookupResult {
 PredictCameraData data;
 uint8_t valid;
 uint8_t pad121[7];
};
static_assert(offsetof(CameraLookupResult, valid) == 0x120);
template <typename T>
struct CameraRingEntry {
 uint32_t frameId;
 uint32_t pad04;
 T data;
};
static_assert(sizeof(CameraRingEntry<PredictCameraData>) == 0x128);
static_assert(sizeof(CameraRingEntry<PredictPredictedCameraData>) == 0xA8);
template <typename T>
struct CameraRingBuffer {
 CameraRingEntry<T>* first;
 CameraRingEntry<T>* last;
 CameraRingEntry<T>* end;
 MtxStorage mtx;
 uint32_t lastFrameId;
 uint32_t pad6C;
 CndStorage cnd;
};
static_assert(sizeof(CameraRingBuffer<PredictCameraData>) == 0xB8);
static_assert(offsetof(CameraRingBuffer<PredictCameraData>, mtx) == 0x18);
static_assert(offsetof(CameraRingBuffer<PredictCameraData>, lastFrameId) == 0x68);
static_assert(offsetof(CameraRingBuffer<PredictCameraData>, cnd) == 0x70);
struct SimStartTimestampEntry {
 uint32_t frameId;
 uint32_t pad04;
 int64_t timestampNs;
};
static_assert(sizeof(SimStartTimestampEntry) == 0x10);
struct PredictInternalSharedData {
 BaseStructure base;
 void* fnSlot20;
 void* fnSlot28;
 void* fnSlot30;
 void* fnSlot38;
 void* fnSlot40;
 void* fnSlot48;
};
static_assert(sizeof(PredictInternalSharedData) == 0x50);
struct PluginContext {
 MsvcSsoString pluginName;
 MsvcSsoString exportedJson;
 uint32_t apiVersionMajor;
 uint32_t apiVersionMinor;
 uint32_t apiVersionBuild;
 uint32_t reserved4C;
 uint32_t reserved50;
 uint32_t versionFlags54;
 void* device;
 IParameters* parameters;
 JsonValue* extConfig;
 JsonValue* loaderJSON;
 JsonValue* pluginJSON;
};
static_assert(sizeof(PluginContext) == 0x80);
using PFunRegisterEvaluateCallbacks = void (*)(uint32_t featureId, void* beginCb, void* endCb);
using PFunPclGetData = int32_t (*)(void* cmdList, BaseStructure* outputs, void* params);
using PFunPclSetData = int32_t (*)(const BaseStructure* inputs, void* cmdList);
using PFunSetPclStatsMarker = void (*)(uint32_t marker, uint32_t frameId);
using PFunCameraDataCallback = void (*)(uint32_t frameId, const PredictCameraData* data);
struct PredictContext {
 PFunRegisterEvaluateCallbacks registerEvaluateCallbacks;
 uint32_t deviceType;
 uint32_t pad0C;
 ICompute* compute;
 PFunPclGetData pclGetData;
 PFunPclSetData pclSetData;
 uint8_t opaque0028[0x0F0];
 uint32_t engineType;
 uint32_t pad11C;
 PredictOptions constants;
 CameraRingBuffer<PredictCameraData> cameraRing;
 CameraRingBuffer<PredictPredictedCameraData> predictedCameraRing;
 Float4x4 lastWorldToView;
 Float4x4 lastViewToClip;
 uint8_t predictedCameraRequested;
 uint8_t opaque0341[0x3F];
 PFunCameraDataCallback cameraDataCallback;
 uint32_t jsonFrameLimitUs;
 uint8_t hasJsonUseMarkersToOptimize;
 uint8_t jsonUseMarkersToOptimize;
 uint8_t lowLatencyAvailable;
 uint8_t latencyReportAvailable;
 uint8_t flashIndicatorDriverControlled;
 uint8_t opaque0391[0x400];
 uint8_t lowLatencyActive;
 uint8_t pad792[6];
 PFunSetPclStatsMarker setPclStatsMarker;
 void* sleepFence;
 uint32_t sleepFenceValue;
 uint32_t pad7AC;
 void* sleepFenceOwner;
 SimStartTimestampEntry simStartRing[kSimStartRingSize];
 MtxStorage simStartMutex;
 MtxStorage cameraCallbackMutex;
};
static_assert(sizeof(PredictContext) == 0xFD8, "PredictContext must be 0xFD8 bytes");
static_assert(offsetof(PredictContext, registerEvaluateCallbacks) == 0x000);
static_assert(offsetof(PredictContext, deviceType) == 0x008);
static_assert(offsetof(PredictContext, compute) == 0x010);
static_assert(offsetof(PredictContext, pclGetData) == 0x018);
static_assert(offsetof(PredictContext, pclSetData) == 0x020);
static_assert(offsetof(PredictContext, engineType) == 0x118);
static_assert(offsetof(PredictContext, constants) == 0x120);
static_assert(offsetof(PredictContext, cameraRing) == 0x150);
static_assert(offsetof(PredictContext, predictedCameraRing) == 0x208);
static_assert(offsetof(PredictContext, lastWorldToView) == 0x2C0);
static_assert(offsetof(PredictContext, lastViewToClip) == 0x300);
static_assert(offsetof(PredictContext, predictedCameraRequested) == 0x340);
static_assert(offsetof(PredictContext, cameraDataCallback) == 0x380);
static_assert(offsetof(PredictContext, jsonFrameLimitUs) == 0x388);
static_assert(offsetof(PredictContext, hasJsonUseMarkersToOptimize) == 0x38C);
static_assert(offsetof(PredictContext, jsonUseMarkersToOptimize) == 0x38D);
static_assert(offsetof(PredictContext, lowLatencyAvailable) == 0x38E);
static_assert(offsetof(PredictContext, latencyReportAvailable) == 0x38F);
static_assert(offsetof(PredictContext, flashIndicatorDriverControlled) == 0x390);
static_assert(offsetof(PredictContext, lowLatencyActive) == 0x791);
static_assert(offsetof(PredictContext, setPclStatsMarker) == 0x798);
static_assert(offsetof(PredictContext, sleepFence) == 0x7A0);
static_assert(offsetof(PredictContext, sleepFenceValue) == 0x7A8);
static_assert(offsetof(PredictContext, sleepFenceOwner) == 0x7B0);
static_assert(offsetof(PredictContext, simStartRing) == 0x7B8);
static_assert(offsetof(PredictContext, simStartMutex) == 0xF38);
static_assert(offsetof(PredictContext, cameraCallbackMutex) == 0xF88);
}
