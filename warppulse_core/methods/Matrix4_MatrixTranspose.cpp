#include "warppulse_matrix.h"
#include <xmmintrin.h>
namespace warppulse::wp {
float* MatrixTranspose(float* out, const float* src) {
 __m128 r0 = _mm_loadu_ps(src + 0);
 __m128 r1 = _mm_loadu_ps(src + 4);
 __m128 r2 = _mm_loadu_ps(src + 8);
 __m128 r3 = _mm_loadu_ps(src + 12);
 _MM_TRANSPOSE4_PS(r0, r1, r2, r3);
 _mm_storeu_ps(out + 0, r0);
 _mm_storeu_ps(out + 4, r1);
 _mm_storeu_ps(out + 8, r2);
 _mm_storeu_ps(out + 12, r3);
 return out;
}
}
