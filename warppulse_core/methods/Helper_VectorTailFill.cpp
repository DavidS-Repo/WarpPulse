#include <cstdint>
namespace warppulse::wp {
void VectorTailFill(void* begin, void* end, const void* fillValue) {
 const uintptr_t b = reinterpret_cast<uintptr_t>(begin);
 const uintptr_t e = reinterpret_cast<uintptr_t>(end);
 uint64_t count = (e - b + 7) >> 3;
 if (e < b) {
 count = 0;
 }
 uintptr_t cur = b;
 if (count != 0 && count > 1) {
 const uint64_t fill = *reinterpret_cast<const uint64_t*>(fillValue);
 const uintptr_t fv = reinterpret_cast<uintptr_t>(fillValue);
 if (fv < b || (b + (count - 1) * 8) < fv) {
 const uint64_t fastCount = count & ~static_cast<uint64_t>(1);
 uint64_t* p = reinterpret_cast<uint64_t*>(cur);
 for (uint64_t i = 0; i < fastCount; ++i) {
 p[i] = fill;
 }
 cur = b + fastCount * 8;
 }
 }
 for (; cur != e; cur += 8) {
 *reinterpret_cast<uint64_t*>(cur) = *reinterpret_cast<const uint64_t*>(fillValue);
 }
}
}
