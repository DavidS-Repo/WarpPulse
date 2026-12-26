#include "warppulse_predict_plugin.h"
#include <xmmintrin.h>
namespace sl::predict {
void Predict_MatrixMultiply4x4(float out[16], const float a[16], const float b[16]) {
 const __m128 b0 = _mm_loadu_ps(b + 0);
 const __m128 b1 = _mm_loadu_ps(b + 4);
 const __m128 b2 = _mm_loadu_ps(b + 8);
 const __m128 b3 = _mm_loadu_ps(b + 12);
 for (int r = 0; r < 4; ++r) {
  const float* ar = a + r * 4;
  __m128 acc = _mm_mul_ps(_mm_set1_ps(ar[0]), b0);
  acc = _mm_add_ps(acc, _mm_mul_ps(_mm_set1_ps(ar[1]), b1));
  acc = _mm_add_ps(acc, _mm_mul_ps(_mm_set1_ps(ar[2]), b2));
  acc = _mm_add_ps(acc, _mm_mul_ps(_mm_set1_ps(ar[3]), b3));
  _mm_storeu_ps(out + r * 4, acc);
 }
}
}
