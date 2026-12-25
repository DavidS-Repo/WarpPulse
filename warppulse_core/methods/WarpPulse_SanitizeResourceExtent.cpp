#include <cstddef>
#include <cstdint>
#include "warppulse_types.h"
#include "warppulse_interfaces.h"
namespace warppulse::wp {
void String_ClearFree(void* s);
struct ResourceSubrectPair {
 void* resource;
 Subrect subrect;
};
static_assert(sizeof(ResourceSubrectPair) == 24, "resource+subrect pair is 24 bytes");
static_assert(offsetof(ResourceSubrectPair, subrect) == 8, "subrect @ +0x08");
namespace sanitize_detail {
struct ServiceVtable {
 int (*queryExtent)(void* service, void* resource, void* outExtent);
};
}
uint32_t WPWarpPulse_SanitizeResourceExtent(WPWarpPulseCore* core,
 LaunchService* service,
 ResourceSubrectPair* resourceSubrect,
 RoleNameSso* roleName) {
 auto failExtent = [&]() -> uint32_t {
 String_ClearFree(roleName);
 return static_cast<uint32_t>(WPResult::kResultFail05);
 };
 void* resource = resourceSubrect->resource;
 if (resource == nullptr) {
 String_ClearFree(roleName);
 return 1;
 }
 if (core->deviceType == 2 && *reinterpret_cast<uint64_t*>(resource) == 0) {
 String_ClearFree(roleName);
 return static_cast<uint32_t>(WPResult::kResultFail00);
 }
 uint64_t extent = 0;
 auto* vtable = *reinterpret_cast<sanitize_detail::ServiceVtable**>(service);
 if (vtable->queryExtent(service, resource, &extent) != 0) {
 String_ClearFree(roleName);
 return static_cast<uint32_t>(WPResult::kResultFail02);
 }
 const int32_t extentW = static_cast<int32_t>(static_cast<uint32_t>(extent));
 const int32_t extentH = static_cast<int32_t>(static_cast<uint32_t>(extent >> 32));
 const int32_t baseX = resourceSubrect->subrect.baseX;
 const int32_t baseY = resourceSubrect->subrect.baseY;
 const int32_t width = resourceSubrect->subrect.width;
 const int32_t height = resourceSubrect->subrect.height;
 if (width == 0) {
 if (height == 0 && baseX == 0 && baseY == 0) {
 resourceSubrect->subrect.width = extentW;
 resourceSubrect->subrect.height = extentH;
 String_ClearFree(roleName);
 return 1;
 }
 return failExtent();
 }
 if (width < 1 || height < 1) {
 return failExtent();
 }
 if (baseX >= 0 && baseY >= 0) {
 if (baseX + width <= extentW && baseY + height <= extentH) {
 String_ClearFree(roleName);
 return 1;
 }
 return failExtent();
 }
 return failExtent();
}
}
