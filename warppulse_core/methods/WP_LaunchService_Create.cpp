#include <cstdint>
#include <new>
#include "warppulse_interfaces.h"
namespace warppulse::wp {
LaunchService* LaunchService_CtorOpaque(void* raw);
LaunchService* WP_LaunchService_Create() {
 void* raw = operator new(0x5D0);
 if (raw == nullptr) {
 return nullptr;
 }
 return LaunchService_CtorOpaque(raw);
}
}
