#include "warppulse_matrix.h"
namespace warppulse::wp {
float* MatrixMultiply(float* C, const float* A, const float* B) {
 for (int i = 0; i < 16; ++i) C[i] = 0.0f;
 for (int i = 0; i < 4; ++i) {
 for (int j = 0; j < 4; ++j) {
 float acc = C[i * 4 + j];
 for (int k = 0; k < 4; ++k) {
 acc += A[i * 4 + k] * B[k * 4 + j];
 }
 C[i * 4 + j] = acc;
 }
 }
 return C;
}
}
