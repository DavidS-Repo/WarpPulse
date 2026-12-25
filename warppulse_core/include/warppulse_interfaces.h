#pragma once
#include <cstdint>
namespace warppulse::wp {
struct D3D12Resource;
struct LaunchService;
using FeatureHandle = void*;
struct WPParameter {
 virtual ~WPParameter() = default;
 virtual int GetByName(const char* name, void* dest) = 0;
};
struct LaunchService {
 virtual ~LaunchService() = default;
 virtual int OnCreateParameters(void* pParams) = 0;
 virtual int EnsureFeatureGpuObject(void** gpuObject) = 0;
 virtual int CreateScatterBuffer(const void* desc, void** outDesc,
 const char* name) = 0;
 virtual int FinalizeScatterBuffer(void* a, void* scatterDesc) = 0;
 virtual int ResizeScatterBuffer(void* a, void* scatterDesc, uint64_t size) = 0;
 virtual int SetMatrixBufferVa(void* a, uint64_t matrixBufferVa) = 0;
};
struct ScatterBufferDesc {
 uint32_t width;
 uint32_t height;
 uint32_t field08;
 uint32_t field0C;
 uint32_t field10;
 uint32_t field14;
 uint32_t field18;
 uint32_t field1C;
 uint32_t field20;
};
static_assert(sizeof(ScatterBufferDesc) == 36, "scatter desc 36 bytes");
struct RoleNameSso {
 char buf[16];
 uint64_t size;
 uint64_t capacity;
};
static_assert(sizeof(RoleNameSso) == 32, "MSVC std::string is 32 bytes");
enum RoleTypeCode : int {
 kRoleMotionVectors = 0,
 kRoleNoWarpMask = 0,
 kRoleDepth = 5,
 kRoleOutput = 6,
 kRoleBackbuffer = 10,
 kRoleHudless = 12,
 kRoleUiColorAlpha = 12,
};
void WP_LogError(const char* fmt, ...);
void WP_LogWarn(const char* fmt, ...);
}
