#pragma once
#include <cstddef>
#include <cstdint>
namespace sl::warppulse {
struct IParameters;
struct ICompute;
struct ICommandListContext;
struct NgxContext;
struct ImGuiInterface;
struct WorkerThread;
struct JsonValue;
struct RefCountControlBlock;
enum class Result : uint32_t {
 eOk = 0x00,
 eErrorInvalidParameter = 0x14,
 eErrorFeatureMissing = 0x1F,
 eErrorWPFailed = 0x22,
 eErrorInvalidIntegration = 0x26,
};
enum class ComputeStatus : int32_t {
 eOk = 0,
 eError = 1,
 eNoImplementation = 2,
 eInvalidArgument = 3,
 eInvalidPointer = 4,
 eNotSupported = 5,
 eInvalidCall = 6,
 eNotReady = 7,
};
enum class RenderAPI : uint32_t {
 eD3D11 = 0,
 eD3D12 = 1,
 eVulkan = 2,
};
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
inline constexpr uint32_t kFeatureWarpPulse = 6u;
inline constexpr uint32_t kAsyncMatrixBufferSize = 0x80u;
inline constexpr int64_t kAsyncMatrixWatchdogStaleMs = 100;
struct StructType {
 uint64_t lo;
 uint64_t hi;
 constexpr bool operator==(const StructType& other) const noexcept = default;
};
static_assert(sizeof(StructType) == 0x10, "StructType must be 16 bytes");
inline constexpr StructType kWarpPulseOptionsGuid{
 0x4C443EBCF9147248ULL,
 0xF1056C5EEE8DE99BULL,
};
inline constexpr StructType kViewportHandleGuid{
 0x4FC89B3C171B6435ULL,
 0xA4AA6925E5FB9499ULL,
};
inline constexpr StructType kVkCommandQueueMagicGuid{
 0x4B7224183A9D70CFULL,
 0x61721C72F8139183ULL,
};
inline constexpr StructType kPredictInternalSharedDataGuid{
 0x44D8B6B69FB3064EULL,
 0x5189F4729470D882ULL,
};
struct BaseStructure {
 const BaseStructure* next;
 StructType structType;
 uint64_t structVersion;
};
static_assert(sizeof(BaseStructure) == 0x20, "BaseStructure must be 0x20 bytes");
static_assert(offsetof(BaseStructure, next) == 0x00);
static_assert(offsetof(BaseStructure, structType) == 0x08);
static_assert(offsetof(BaseStructure, structVersion) == 0x18);
struct ViewportHandle {
 BaseStructure base;
 uint32_t value;
 uint32_t padding24;
};
static_assert(sizeof(ViewportHandle) == 0x28, "ViewportHandle must be 0x28 bytes");
static_assert(offsetof(ViewportHandle, value) == 0x20);
struct WarpPulseOptions {
 BaseStructure base;
 uint32_t reserved20;
 uint8_t warppulseActive;
 uint8_t padding25[3];
 uint64_t optionV2Field28;
 uint8_t optionV3Field30;
 uint8_t padding31[7];
};
static_assert(sizeof(WarpPulseOptions) == 0x38, "WarpPulseOptions must be 0x38 bytes");
static_assert(offsetof(WarpPulseOptions, warppulseActive) == 0x24);
static_assert(offsetof(WarpPulseOptions, optionV2Field28) == 0x28);
static_assert(offsetof(WarpPulseOptions, optionV3Field30) == 0x30);
struct RefCountControlBlock {
 const void* vftable;
 int32_t uses;
 int32_t weaks;
};
static_assert(sizeof(RefCountControlBlock) == 0x10);
struct RefCountedViewportHandle {
 RefCountControlBlock control;
 ViewportHandle storage;
};
static_assert(sizeof(RefCountedViewportHandle) == 0x38,
 "RefCountedViewportHandle must be 0x38 bytes");
static_assert(offsetof(RefCountedViewportHandle, storage) == 0x10);
struct SharedViewportPtr {
 ViewportHandle* ptr;
 RefCountControlBlock* rep;
};
static_assert(sizeof(SharedViewportPtr) == 0x10);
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
static_assert(sizeof(MsvcSsoString) == 0x20, "MSVC std::string must be 32 bytes");
template <typename T>
struct MsvcVector {
 T* first;
 T* last;
 T* end;
};
static_assert(sizeof(MsvcVector<void*>) == 0x18);
struct alignas(8) MtxStorage {
 uint8_t opaque[0x50];
};
static_assert(sizeof(MtxStorage) == 0x50, "MSVC std::mutex storage is 0x50 bytes");
struct VirtKey {
 uint32_t mainKey;
 uint8_t bShift;
 uint8_t bControl;
 uint8_t bAlt;
 uint8_t pad07;
};
static_assert(sizeof(VirtKey) == 0x08);
struct DebugHotkeyEntry {
 const char* keyName;
 const char* description;
 uint8_t* toggleFlag;
 VirtKey key;
};
static_assert(sizeof(DebugHotkeyEntry) == 0x20, "DebugHotkeyEntry must be 32 bytes");
struct Float4 {
 float x;
 float y;
 float z;
 float w;
};
static_assert(sizeof(Float4) == 0x10);
struct VkQueueFamilyInfo {
 uint32_t flags00;
 uint32_t queueFamilyIndex;
 uint32_t queueIndex;
 uint32_t reserved0C;
 uint32_t reserved10;
};
static_assert(sizeof(VkQueueFamilyInfo) == 0x14);
struct VkCommandQueueDesc {
 BaseStructure base;
 uint8_t queueType;
 uint8_t pad21[7];
 void* nativeQueue;
 uint64_t field30;
 uint64_t field38;
 uint32_t field40;
 uint32_t field44;
 uint64_t field48;
 uint64_t field50;
 uint64_t field58;
 uint64_t field60;
 uint64_t field68;
 uint32_t invertedFlag00;
 uint32_t queueFamilyIndex;
 uint32_t queueIndex;
 uint32_t pad7C;
};
static_assert(sizeof(VkCommandQueueDesc) == 0x80, "VkCommandQueueDesc must be 0x80 bytes");
static_assert(offsetof(VkCommandQueueDesc, base) == 0x00);
static_assert(offsetof(VkCommandQueueDesc, queueType) == 0x20);
static_assert(offsetof(VkCommandQueueDesc, nativeQueue) == 0x28);
static_assert(offsetof(VkCommandQueueDesc, field40) == 0x40);
static_assert(offsetof(VkCommandQueueDesc, invertedFlag00) == 0x70);
static_assert(offsetof(VkCommandQueueDesc, queueFamilyIndex) == 0x74);
static_assert(offsetof(VkCommandQueueDesc, queueIndex) == 0x78);
struct ResourceDescription {
 uint32_t width;
 uint32_t height;
 uint32_t nativeFormat;
 uint32_t format;
 uint32_t mips;
 uint32_t depth;
 uint32_t heapType;
 uint32_t creationMask;
 uint32_t visibilityMask;
 uint32_t state;
 uint64_t reserved28;
 uint32_t flags;
 uint32_t pad34;
 MsvcSsoString debugName;
};
static_assert(sizeof(ResourceDescription) == 0x58, "ResourceDescription must be 0x58 bytes");
static_assert(offsetof(ResourceDescription, width) == 0x00);
static_assert(offsetof(ResourceDescription, heapType) == 0x18);
static_assert(offsetof(ResourceDescription, flags) == 0x30);
static_assert(offsetof(ResourceDescription, debugName) == 0x38);
struct SourceLocation {
 const char* file;
 uint32_t line;
 uint32_t padC;
};
static_assert(sizeof(SourceLocation) == 0x10);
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
static_assert(sizeof(PluginContext) == 0x80, "PluginContext must be 0x80 bytes");
static_assert(offsetof(PluginContext, pluginName) == 0x00);
static_assert(offsetof(PluginContext, exportedJson) == 0x20);
static_assert(offsetof(PluginContext, apiVersionMajor) == 0x40);
static_assert(offsetof(PluginContext, versionFlags54) == 0x54);
static_assert(offsetof(PluginContext, device) == 0x58);
static_assert(offsetof(PluginContext, parameters) == 0x60);
static_assert(offsetof(PluginContext, extConfig) == 0x68);
static_assert(offsetof(PluginContext, loaderJSON) == 0x70);
static_assert(offsetof(PluginContext, pluginJSON) == 0x78);
using PFunBeginEvaluate = uint32_t (*)(void* cmdList, const void* frameToken, const void* params);
using PFunEndEvaluate = uint32_t (*)(void* cmdList, const void* frameToken, const void* params,
 uint32_t flags);
using PFunRegisterEvaluateCallbacks = void (*)(uint32_t featureId,
 PFunBeginEvaluate beginCallback,
 PFunEndEvaluate endCallback);
using PFunViewportHook = void (*)(ViewportHandle* viewport, void* a, void* b, void* c);
struct WarpPulseContext {
 uint64_t reserved00[2];
 NgxContext* wpContext;
 PFunRegisterEvaluateCallbacks registerEvaluateCallbacks;
 void* field20;
 void* setPclStatsMarker;
 MtxStorage evalMutex;
 void* computeObject80;
 uint8_t opaque0088[0xE88];
 RenderAPI deviceType;
 uint32_t padF14;
 ICompute* compute;
 uint8_t opaque0F20[0x3C];
 uint32_t supportedAdaptersMask;
 uint32_t fieldF60;
 int32_t fieldF64;
 SharedViewportPtr currentViewport;
 uint8_t opaque0F78[0x10];
 MtxStorage resourceMutex;
 uint8_t opaque0FD8[0x81];
 uint8_t showDebugUi;
 uint8_t opaque105A[0x06];
 void* wpFeatureHandle;
 uint32_t wpOutputWidth;
 uint32_t wpOutputHeight;
 uint64_t optionV2Field28;
 ICommandListContext* gameCmdCtx;
 void* gameCmdQueue;
 ICommandListContext* evalCmdCtx;
 void* evalCmdQueue;
 ICommandListContext* presentCmdCtx;
 void* presentCmdQueue;
 void* predictSharedFnA8;
 PFunViewportHook viewportHook;
 void* predictRegisterCameraCb;
 WarpPulseOptions options;
 WorkerThread* evalThread;
 WorkerThread* presentThread;
 uint32_t reserved1108;
 uint32_t activeFlag110C;
 uint32_t field1110;
 uint32_t field1114;
 int32_t field1118;
 uint32_t pad111C;
 MsvcVector<void*> buffers1120;
 MsvcVector<void*> buffers1138;
 void* outputResource1150;
 void* fence1158;
 void* asyncMatrixBuffer;
 void* asyncMatrixMappedPtr;
 void* asyncMatrixFence;
 int32_t asyncMatrixWatchdogPending;
 uint32_t pad117C;
 int64_t asyncMatrixSignalTimestampMs;
 WorkerThread* asyncMatrixWatcher;
 MtxStorage asyncMatrixMutex;
 uint8_t asyncMatrixFencePending;
 uint8_t pad11E1[7];
 uint64_t asyncMatrixFenceValue;
 uint8_t warppulseActive;
 uint8_t presentRender;
 uint8_t pad11F2[2];
 uint32_t field11F4;
 ImGuiInterface* ui;
 uint8_t opaque1200[0x68];
 MsvcVector<DebugHotkeyEntry> hotkeys;
};
static_assert(sizeof(WarpPulseContext) == 0x1280, "WarpPulseContext must be 0x1280 bytes");
static_assert(offsetof(WarpPulseContext, wpContext) == 0x0010);
static_assert(offsetof(WarpPulseContext, registerEvaluateCallbacks) == 0x0018);
static_assert(offsetof(WarpPulseContext, field20) == 0x0020);
static_assert(offsetof(WarpPulseContext, setPclStatsMarker) == 0x0028);
static_assert(offsetof(WarpPulseContext, evalMutex) == 0x0030);
static_assert(offsetof(WarpPulseContext, computeObject80) == 0x0080);
static_assert(offsetof(WarpPulseContext, deviceType) == 0x0F10);
static_assert(offsetof(WarpPulseContext, compute) == 0x0F18);
static_assert(offsetof(WarpPulseContext, supportedAdaptersMask) == 0x0F5C);
static_assert(offsetof(WarpPulseContext, currentViewport) == 0x0F68);
static_assert(offsetof(WarpPulseContext, resourceMutex) == 0x0F88);
static_assert(offsetof(WarpPulseContext, showDebugUi) == 0x1059);
static_assert(offsetof(WarpPulseContext, wpFeatureHandle) == 0x1060);
static_assert(offsetof(WarpPulseContext, optionV2Field28) == 0x1070);
static_assert(offsetof(WarpPulseContext, gameCmdCtx) == 0x1078);
static_assert(offsetof(WarpPulseContext, gameCmdQueue) == 0x1080);
static_assert(offsetof(WarpPulseContext, evalCmdCtx) == 0x1088);
static_assert(offsetof(WarpPulseContext, evalCmdQueue) == 0x1090);
static_assert(offsetof(WarpPulseContext, presentCmdCtx) == 0x1098);
static_assert(offsetof(WarpPulseContext, presentCmdQueue) == 0x10A0);
static_assert(offsetof(WarpPulseContext, viewportHook) == 0x10B0);
static_assert(offsetof(WarpPulseContext, options) == 0x10C0);
static_assert(offsetof(WarpPulseContext, options) +
 offsetof(WarpPulseOptions, warppulseActive) == 0x10E4);
static_assert(offsetof(WarpPulseContext, options) +
 offsetof(WarpPulseOptions, optionV3Field30) == 0x10F0);
static_assert(offsetof(WarpPulseContext, evalThread) == 0x10F8);
static_assert(offsetof(WarpPulseContext, presentThread) == 0x1100);
static_assert(offsetof(WarpPulseContext, activeFlag110C) == 0x110C);
static_assert(offsetof(WarpPulseContext, buffers1120) == 0x1120);
static_assert(offsetof(WarpPulseContext, buffers1138) == 0x1138);
static_assert(offsetof(WarpPulseContext, fence1158) == 0x1158);
static_assert(offsetof(WarpPulseContext, asyncMatrixBuffer) == 0x1160);
static_assert(offsetof(WarpPulseContext, asyncMatrixMappedPtr) == 0x1168);
static_assert(offsetof(WarpPulseContext, asyncMatrixFence) == 0x1170);
static_assert(offsetof(WarpPulseContext, asyncMatrixWatchdogPending) == 0x1178);
static_assert(offsetof(WarpPulseContext, asyncMatrixSignalTimestampMs) == 0x1180);
static_assert(offsetof(WarpPulseContext, asyncMatrixWatcher) == 0x1188);
static_assert(offsetof(WarpPulseContext, asyncMatrixMutex) == 0x1190);
static_assert(offsetof(WarpPulseContext, asyncMatrixFencePending) == 0x11E0);
static_assert(offsetof(WarpPulseContext, asyncMatrixFenceValue) == 0x11E8);
static_assert(offsetof(WarpPulseContext, warppulseActive) == 0x11F0);
static_assert(offsetof(WarpPulseContext, presentRender) == 0x11F1);
static_assert(offsetof(WarpPulseContext, field11F4) == 0x11F4);
static_assert(offsetof(WarpPulseContext, ui) == 0x11F8);
static_assert(offsetof(WarpPulseContext, hotkeys) == 0x1268);
}
