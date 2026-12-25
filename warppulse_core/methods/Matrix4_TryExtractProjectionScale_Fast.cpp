#include "warppulse_matrix.h"
#include <cstring>
namespace warppulse::wp {
namespace {
inline float flipSign(float x) {
 uint32_t bits;
 std::memcpy(&bits, &x, sizeof(bits));
 bits ^= matrix_const::kSignFlipMask;
 float r;
 std::memcpy(&r, &bits, sizeof(r));
 return r;
}
}
bool TryExtractProjectionScale_Fast(float* out, const float* v2c) {
 if (v2c[1 * 4 + 0] != 0.0f) return false;
 if (v2c[3 * 4 + 0] != 0.0f) return false;
 if (v2c[0 * 4 + 1] != 0.0f) return false;
 if (v2c[3 * 4 + 1] != 0.0f) return false;
 if (v2c[0 * 4 + 2] != 0.0f) return false;
 if (v2c[1 * 4 + 2] != 0.0f) return false;
 if (v2c[0 * 4 + 3] != 0.0f) return false;
 if (v2c[1 * 4 + 3] != 0.0f) return false;
 if (v2c[2 * 4 + 3] != 1.0f) return false;
 if (v2c[3 * 4 + 3] != 0.0f) return false;
 const float V00 = v2c[0];
 const float V11 = v2c[5];
 const float V20 = v2c[8];
 const float V21 = v2c[9];
 const float V22 = v2c[10];
 const float V32 = v2c[14];
 out[0] = matrix_const::kOne / V00;
 out[1] = 0.0f;
 out[2] = 0.0f;
 out[3] = 0.0f;
 out[4] = 0.0f;
 out[5] = matrix_const::kOne / V11;
 out[6] = 0.0f;
 out[7] = 0.0f;
 out[8] = 0.0f;
 out[9] = 0.0f;
 out[10] = 0.0f;
 out[11] = matrix_const::kOne / V32;
 out[12] = flipSign(V20) / V00;
 out[13] = flipSign(V21) / V11;
 out[14] = matrix_const::kOne;
 out[15] = flipSign(V22) / V32;
 return true;
}
}
