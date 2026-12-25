#pragma once
#include <cmath>
#include <cstdint>
namespace warppulse::wp {
namespace matrix_const {
inline constexpr uint32_t kAbsMask = 0x7fffffffu;
inline constexpr uint32_t kSignFlipMask = 0x80000000u;
inline constexpr float kHalf = 0.5f;
inline constexpr float kOne = 1.0f;
inline constexpr float kNegOne = -1.0f;
inline constexpr float kEpsilon = 1.0e-6f;
inline constexpr float kTwoDegrees = 2.0f;
inline constexpr float kRadToDeg = 57.295776f;
inline constexpr float k2160 = 2160.0f;
}
struct Matrix4 {
 float m[16];
 float& operator()(int r, int c) { return m[r * 4 + c]; }
 float operator()(int r, int c) const { return m[r * 4 + c]; }
 const float* data() const { return m; }
 float* data() { return m; }
};
static_assert(sizeof(Matrix4) == 64, "Matrix4 is 4x4 floats");
float* InverseRigid(float* out, const float* in);
float* MatrixMultiply(float* C, const float* A, const float* B);
float* MatrixTranspose(float* out, const float* in);
bool* BuildEqualityMask(bool* mask, const float* a, const float* b, float eps);
uint8_t IsAllEqualMask(const bool* mask);
float* CopyRowsFromFloat4(float* out, const float* r0, const float* r1,
 const float* r2, const float* r3);
float* ExtractProjectionScale_General(float* out, const float* v2c);
bool TryExtractProjectionScale_Fast(float* out, const float* v2c);
inline bool IsRotationWithinDegrees(float dot, float degrees = matrix_const::kTwoDegrees) {
 return acosf(dot) * matrix_const::kRadToDeg < degrees;
}
}
