#include <cstdint>
#include <new>
#include "warppulse_registry.h"
namespace warppulse::wp {
void VectorTailFill(void* begin, void* end, const void* fillValue);
void FeatureRegistry_Clear(RegistryBase* registry) {
 if (registry->liveCount != 0) {
 uint64_t* sentinel = reinterpret_cast<uint64_t*>(registry->listSentinel);
 *reinterpret_cast<uint64_t*>(sentinel[1]) = 0;
 uint64_t* cur = reinterpret_cast<uint64_t*>(sentinel[0]);
 while (cur != nullptr) {
 uint64_t* next = reinterpret_cast<uint64_t*>(cur[0]);
 operator delete(cur);
 cur = next;
 }
 sentinel[0] = registry->listSentinel;
 sentinel[1] = registry->listSentinel;
 registry->liveCount = 0;
 const uint64_t fillVal = registry->listSentinel;
 VectorTailFill(reinterpret_cast<void*>(registry->bucketVecBegin),
 reinterpret_cast<void*>(registry->bucketVecEnd),
 &fillVal);
 }
}
}
