#include <cstdint>
#include "warppulse_params.h"
namespace warppulse::wp {
uint32_t NVSDK_WP_GetDriverVersionEx(uint32_t* outVersions,
 uint32_t capacity,
 uint32_t* outCount) {
 if (outVersions == nullptr || capacity == 0u) {
 if (outCount == nullptr) {
 return static_cast<uint32_t>(WPResult::kResultFail05);
 }
 *outCount = 2u;
 if (outVersions == nullptr) {
 return 1u;
 }
 } else if (outCount != nullptr) {
 *outCount = 2u;
 }
 if (capacity != 0u) {
 outVersions[0] = 0x200u;
 }
 if (1u < capacity) {
 outVersions[1] = 0xFu;
 }
 return 1u;
}
}
