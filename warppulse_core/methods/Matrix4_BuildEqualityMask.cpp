#include "warppulse_matrix.h"
#include <cstring>
namespace warppulse::wp {
namespace {
inline float absBitsAsFloat(float x) {
 uint32_t bits;
 std::memcpy(&bits, &x, sizeof(bits));
 bits &= matrix_const::kAbsMask;
 float r;
 std::memcpy(&r, &bits, sizeof(r));
 return r;
}
}
bool* BuildEqualityMask(bool* mask, const float* a, const float* b, float eps) {
 for (int i = 0; i < 16; ++i) {
 mask[i] = (absBitsAsFloat(b[i] - a[i]) < eps) ? true : false;
 }
 return mask;
}
}
