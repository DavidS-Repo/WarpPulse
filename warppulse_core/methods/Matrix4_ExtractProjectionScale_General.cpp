#include "warppulse_matrix.h"
#include "warppulse_types.h"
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
inline float flipSign(float x) {
 uint32_t bits;
 std::memcpy(&bits, &x, sizeof(bits));
 bits ^= matrix_const::kSignFlipMask;
 float r;
 std::memcpy(&r, &bits, sizeof(r));
 return r;
}
inline float nanQuiet() {
 uint32_t bits = 0x7fc00000u;
 float r;
 std::memcpy(&r, &bits, sizeof(r));
 return r;
}
}
float* ExtractProjectionScale_General(float* out, const float* v2c) {
 float A[16];
 float I[16];
 std::memcpy(A, v2c, sizeof(A));
 std::memcpy(I, kIdentityMatrix, sizeof(I));
 for (int k = 0; k < 4; ++k) {
 int pivot = k;
 if (k < 3) {
 for (int r = k + 1; r < 4; ++r) {
 if (absBitsAsFloat(A[r * 4 + k]) > absBitsAsFloat(A[pivot * 4 + k])) {
 pivot = r;
 }
 }
 }
 if (absBitsAsFloat(A[pivot * 4 + k]) < matrix_const::kEpsilon) {
 for (int i = 0; i < 16; ++i) out[i] = nanQuiet();
 return out;
 }
 if (pivot != k) {
 for (int c = 0; c < 4; ++c) {
 float t = A[k * 4 + c]; A[k * 4 + c] = A[pivot * 4 + c]; A[pivot * 4 + c] = t;
 t = I[k * 4 + c]; I[k * 4 + c] = I[pivot * 4 + c]; I[pivot * 4 + c] = t;
 }
 }
 float d = A[k * 4 + k];
 if (d != 1.0f) {
 for (int c = 0; c < 4; ++c) {
 A[k * 4 + c] /= d;
 I[k * 4 + c] /= d;
 }
 }
 for (int r = 0; r < 4; ++r) {
 if (r == k) continue;
 if (matrix_const::kEpsilon < absBitsAsFloat(A[r * 4 + k])) {
 float mult = flipSign(A[r * 4 + k]);
 for (int c = 0; c < 4; ++c) {
 A[r * 4 + c] += mult * A[k * 4 + c];
 I[r * 4 + c] += mult * I[k * 4 + c];
 }
 }
 }
 }
 std::memcpy(out, I, sizeof(I));
 return out;
}
}
