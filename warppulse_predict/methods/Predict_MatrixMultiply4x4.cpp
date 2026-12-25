#include "warppulse_predict_plugin.h"
namespace sl::predict {
void Predict_MatrixMultiply4x4(float out[16], const float a[16], const float b[16]) {
 for (int r = 0; r < 4; ++r) {
 const float a0 = a[r * 4 + 0];
 const float a1 = a[r * 4 + 1];
 const float a2 = a[r * 4 + 2];
 const float a3 = a[r * 4 + 3];
 for (int c = 0; c < 4; ++c) {
 out[r * 4 + c] = a0 * b[0 * 4 + c] +
 a1 * b[1 * 4 + c] +
 a2 * b[2 * 4 + c] +
 a3 * b[3 * 4 + c];
 }
 }
}
}
