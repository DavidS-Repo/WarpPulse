#include "warppulse_matrix.h"
#include <xmmintrin.h>
namespace warppulse::wp {
float* MatrixMultiply(float* C, const float* A, const float* B) {
 const __m128 b0 = _mm_loadu_ps(B + 0);
 const __m128 b1 = _mm_loadu_ps(B + 4);
 const __m128 b2 = _mm_loadu_ps(B + 8);
 const __m128 b3 = _mm_loadu_ps(B + 12);
 for (int i = 0; i < 4; ++i) {
  const float* ar = A + i * 4;
  __m128 acc = _mm_mul_ps(_mm_set1_ps(ar[0]), b0);
  acc = _mm_add_ps(acc, _mm_mul_ps(_mm_set1_ps(ar[1]), b1));
  acc = _mm_add_ps(acc, _mm_mul_ps(_mm_set1_ps(ar[2]), b2));
  acc = _mm_add_ps(acc, _mm_mul_ps(_mm_set1_ps(ar[3]), b3));
  _mm_storeu_ps(C + i * 4, acc);
 }
 return C;
}
}
