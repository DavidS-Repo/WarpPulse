#include "warppulse_matrix.h"
namespace warppulse::wp {
float* MatrixTranspose(float* out, const float* in) {
 for (int r = 0; r < 4; ++r) {
 for (int c = 0; c < 4; ++c) {
 out[r * 4 + c] = in[c * 4 + r];
 }
 }
 return out;
}
}
