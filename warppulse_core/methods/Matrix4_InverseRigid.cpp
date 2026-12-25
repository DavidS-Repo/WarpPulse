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
float* InverseRigid(float* out, const float* in) {
 out[0] = in[0];
 out[1] = in[4];
 out[2] = in[8];
 out[4] = in[1];
 out[5] = in[5];
 out[6] = in[9];
 out[8] = in[2];
 out[9] = in[6];
 out[10] = in[10];
 out[12] = flipSign(in[13] * in[1] + in[12] * in[0] + in[2] * in[14]);
 out[13] = flipSign(in[4] * in[12] + in[5] * in[13] + in[14] * in[6]);
 out[14] = flipSign(in[9] * in[13] + in[12] * in[8] + in[10] * in[14]);
 out[3] = 0.0f;
 out[7] = 0.0f;
 out[11] = 0.0f;
 out[15] = 1.0f;
 return out;
}
}
