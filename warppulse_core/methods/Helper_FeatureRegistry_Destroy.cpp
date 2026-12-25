#include <cstdint>
#include <new>
#include <stdexcept>
#include "warppulse_registry.h"
namespace warppulse::wp {
[[noreturn]] static void FeatureRegistryDestroyThrowAlign() {
 throw std::length_error("invalid aligned bucket-vector allocation");
}
void FeatureRegistry_Destroy(RegistryBase* registry) {
 void* vecBegin = reinterpret_cast<void*>(registry->bucketVecBegin);
 void* rawToDelete = vecBegin;
 const uint64_t byteSpan =
 (registry->bucketVecEnd - registry->bucketVecBegin) & ~static_cast<uint64_t>(7);
 if (0xFFFull < byteSpan) {
 const uintptr_t beginAddr = reinterpret_cast<uintptr_t>(vecBegin);
 rawToDelete = *reinterpret_cast<void**>(beginAddr - 8);
 const uintptr_t rawAddr = reinterpret_cast<uintptr_t>(rawToDelete);
 if (0x1Full < static_cast<uint64_t>(beginAddr - 8 - rawAddr)) {
 FeatureRegistryDestroyThrowAlign();
 }
 }
 operator delete(rawToDelete);
 registry->bucketVecBegin = 0;
 registry->bucketVecEnd = 0;
 registry->bucketVecCap = 0;
 uint64_t* sentinel = reinterpret_cast<uint64_t*>(registry->listSentinel);
 *reinterpret_cast<uint64_t*>(sentinel[1]) = 0;
 uint64_t* cur = reinterpret_cast<uint64_t*>(sentinel[0]);
 while (cur != nullptr) {
 uint64_t* next = reinterpret_cast<uint64_t*>(cur[0]);
 operator delete(cur);
 cur = next;
 }
 operator delete(sentinel);
}
}
