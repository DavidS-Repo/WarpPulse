#include "warppulse_matrix.h"
#include "warppulse_types.h"
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
namespace {
using namespace warppulse::wp;
int g_checks   = 0;
int g_failures = 0;
#define CHECK(cond, msg)                                                        \
    do {                                                                        \
        ++g_checks;                                                             \
        if (!(cond)) {                                                          \
            ++g_failures;                                                       \
            std::printf("  FAIL %s:%d: %s\n", __FILE__, __LINE__, (msg));       \
        }                                                                       \
    } while (0)
bool floatNear(float a, float b, float tol) {
    return std::fabs(a - b) <= tol;
}
bool matNear(const float* a, const float* b, float tol) {
    for (int i = 0; i < 16; ++i) {
        if (!floatNear(a[i], b[i], tol)) return false;
    }
    return true;
}
void setIdentity(float* M) {
    for (int i = 0; i < 16; ++i) M[i] = 0.0f;
    M[0] = M[5] = M[10] = M[15] = 1.0f;
}
void makeRigidZ(float* M, float theta, float tx, float ty, float tz) {
    const float c = std::cos(theta);
    const float s = std::sin(theta);
    M[0] = c;  M[1] = s;  M[2] = 0.0f; M[3] = 0.0f;
    M[4] = -s; M[5] = c;  M[6] = 0.0f; M[7] = 0.0f;
    M[8] = 0.0f; M[9] = 0.0f; M[10] = 1.0f; M[11] = 0.0f;
    M[12] = tx; M[13] = ty; M[14] = tz; M[15] = 1.0f;
}
void fillA(float* M) {
    const float v[16] = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 17};
    std::memcpy(M, v, sizeof(v));
}
void fillB(float* M) {
    const float v[16] = {2, 0, 1, 0, 0, 3, 0, 1, 1, 0, 4, 0, 0, 1, 0, 5};
    std::memcpy(M, v, sizeof(v));
}
void fillC(float* M) {
    const float v[16] = {0.5f, 1.5f, 0.0f, 2.0f, 1.0f, 0.5f, 1.0f, 0.0f,
                         0.0f, 1.0f, 0.5f, 1.0f, 2.0f, 0.0f, 1.0f, 0.5f};
    std::memcpy(M, v, sizeof(v));
}
void fillStandardPerspective(float* V) {
    const float v[16] = {0.5f, 0.0f, 0.0f, 0.0f,
                         0.0f, 1.0f, 0.0f, 0.0f,
                         0.0f, 0.0f, 2.0f, 1.0f,
                         0.0f, 0.0f, -2.001f, 0.0f};
    std::memcpy(V, v, sizeof(v));
}
float makeQuietNaN() {
    const uint32_t bits = 0x7fc00000u;
    float r;
    std::memcpy(&r, &bits, sizeof(r));
    return r;
}
void test_InverseRigid() {
    std::printf("[1] InverseRigid ()\n");
    const float theta = 3.14159265358979323846f / 6.0f;
    const float tx = 1.5f, ty = -2.25f, tz = 3.75f;
    float M[16], inv[16], inv2[16], prod[16], I[16];
    makeRigidZ(M, theta, tx, ty, tz);
    InverseRigid(inv, M);
    const float c = std::cos(theta), s = std::sin(theta);
    CHECK(floatNear(inv[0],  c, 1e-5f), "inv[0] == cos(theta)");
    CHECK(floatNear(inv[1], -s, 1e-5f), "inv[1] == -sin(theta)  (inv row0 = (cos,-sin,0))");
    CHECK(floatNear(inv[2],  0.0f, 1e-5f), "inv[2] == 0");
    CHECK(floatNear(inv[4],  s, 1e-5f), "inv[4] == sin(theta)");
    CHECK(floatNear(inv[5],  c, 1e-5f), "inv[5] == cos(theta)");
    CHECK(floatNear(inv[6],  0.0f, 1e-5f), "inv[6] == 0");
    CHECK(floatNear(inv[8],  0.0f, 1e-5f), "inv[8] == 0");
    CHECK(floatNear(inv[9],  0.0f, 1e-5f), "inv[9] == 0");
    CHECK(floatNear(inv[10], 1.0f, 1e-5f), "inv[10] == 1");
    CHECK(floatNear(inv[12], -(c * tx + s * ty), 1e-5f), "inv[12] == -(R*t)[0]");
    CHECK(floatNear(inv[13], -(-s * tx + c * ty), 1e-5f), "inv[13] == -(R*t)[1]");
    CHECK(floatNear(inv[14], -tz, 1e-5f), "inv[14] == -(R*t)[2]");
    CHECK(floatNear(inv[3], 0.0f, 1e-5f) && floatNear(inv[7], 0.0f, 1e-5f) &&
          floatNear(inv[11], 0.0f, 1e-5f) && floatNear(inv[15], 1.0f, 1e-5f),
          "inv bottom row == (0,0,0,1)");
    MatrixMultiply(prod, M, inv);
    setIdentity(I);
    CHECK(matNear(prod, I, 1e-5f), "M * inv(M) == I");
    InverseRigid(inv2, inv);
    CHECK(matNear(inv2, M, 1e-5f), "inv(inv(M)) == M");
}
void test_MatrixMultiply() {
    std::printf("[2] MatrixMultiply ()\n");
    float A[16], B[16], C[16];
    fillA(A);
    setIdentity(B);
    MatrixMultiply(C, B, A);
    CHECK(matNear(C, A, 1e-6f), "I * A == A");
    MatrixMultiply(C, A, B);
    CHECK(matNear(C, A, 1e-6f), "A * I == A");
    float S[16], T[16], P[16];
    setIdentity(S);
    S[0] = 2.0f; S[5] = 3.0f; S[10] = 4.0f;
    setIdentity(T);
    T[12] = 5.0f; T[13] = 6.0f; T[14] = 7.0f;
    MatrixMultiply(P, S, T);
    const float expected[16] = {2, 0, 0, 0, 0, 3, 0, 0, 0, 0, 4, 0, 5, 6, 7, 1};
    CHECK(matNear(P, expected, 1e-6f), "S*T known product");
    float As[16], Bs[16], Cs[16], L[16], R[16], T1[16];
    fillA(As); fillB(Bs); fillC(Cs);
    MatrixMultiply(T1, As, Bs); MatrixMultiply(L, T1, Cs);
    MatrixMultiply(T1, Bs, Cs); MatrixMultiply(R, As, T1);
    CHECK(matNear(L, R, 1e-2f), "(A*B)*C == A*(B*C)");
    for (int i = 0; i < 16; ++i) C[i] = 12345.0f;
    MatrixMultiply(C, S, T);
    CHECK(matNear(C, expected, 1e-6f), "C zeroed before accumulate (no stale data)");
}
void test_MatrixTranspose() {
    std::printf("[3] MatrixTranspose ()\n");
    float A[16], T1[16], T2[16];
    fillA(A);
    MatrixTranspose(T1, A);
    const float expT[16] = {1, 5, 9, 13, 2, 6, 10, 14, 3, 7, 11, 15, 4, 8, 12, 17};
    CHECK(matNear(T1, expT, 1e-6f), "transpose of known asymmetric matrix");
    MatrixTranspose(T2, T1);
    CHECK(matNear(T2, A, 1e-6f), "transpose(transpose(A)) == A");
}
void test_BuildEqualityMask() {
    std::printf("[4] BuildEqualityMask + IsAllEqualMask ( / )\n");
    float a[16], b[16];
    bool mask[16];
    fillA(a);
    std::memcpy(b, a, sizeof(b));
    BuildEqualityMask(mask, a, b, matrix_const::kEpsilon);
    bool allTrue = true;
    for (int i = 0; i < 16; ++i) if (!mask[i]) allTrue = false;
    CHECK(allTrue, "identical matrices -> mask all true");
    CHECK(IsAllEqualMask(mask) == 1, "identical matrices -> IsAllEqualMask == 1");
    std::memcpy(b, a, sizeof(b));
    b[0] += 5e-7f;
    BuildEqualityMask(mask, a, b, matrix_const::kEpsilon);
    CHECK(IsAllEqualMask(mask) == 1, "diff 5e-7 -> equal");
    std::memcpy(b, a, sizeof(b));
    b[0] += 2e-6f;
    BuildEqualityMask(mask, a, b, matrix_const::kEpsilon);
    CHECK(IsAllEqualMask(mask) == 0, "diff 2e-6 -> not equal");
    float z[16] = {0.0f};
    float e[16] = {0.0f};
    e[0] = matrix_const::kEpsilon;
    BuildEqualityMask(mask, z, e, matrix_const::kEpsilon);
    CHECK(mask[0] == false, "diff == eps -> mask false (strict <)");
    CHECK(mask[1] == true, "equal elements still true");
    CHECK(IsAllEqualMask(mask) == 0, "diff == eps -> not all equal");
    std::memcpy(b, a, sizeof(b));
    a[0] = makeQuietNaN();
    BuildEqualityMask(mask, a, b, matrix_const::kEpsilon);
    CHECK(mask[0] == false, "NaN -> mask false");
    CHECK(IsAllEqualMask(mask) == 0, "NaN matrix -> not all equal");
}
void test_IsRotationWithinDegrees() {
    std::printf("[5] IsRotationWithinDegrees (2-degree rule)\n");
    const float degToRad = 3.14159265358979323846f / 180.0f;
    CHECK(IsRotationWithinDegrees(std::cos(1.0f * degToRad)) == true,
          "1 degree rotation -> within 2 degrees");
    CHECK(IsRotationWithinDegrees(std::cos(3.0f * degToRad)) == false,
          "3 degree rotation -> not within 2 degrees");
    CHECK(IsRotationWithinDegrees(std::cos(1.9f * degToRad)) == true,
          "1.9 degrees -> within (boundary-avoidance sample)");
    CHECK(IsRotationWithinDegrees(std::cos(2.1f * degToRad)) == false,
          "2.1 degrees -> not within (boundary-avoidance sample)");
}
void test_CopyRowsFromFloat4() {
    std::printf("[6] CopyRowsFromFloat4 ()\n");
    const float r0[4] = {1, 2, 3, 4};
    const float r1[4] = {5, 6, 7, 8};
    const float r2[4] = {9, 10, 11, 12};
    const float r3[4] = {13, 14, 15, 16};
    float out[16];
    const float* ret = CopyRowsFromFloat4(out, r0, r1, r2, r3);
    const float expected[16] = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16};
    CHECK(matNear(out, expected, 1e-6f), "four float4 rows assembled row-major");
    CHECK(ret == out, "returns out");
}
void test_TryExtractProjectionScale_Fast() {
    std::printf("[7] TryExtractProjectionScale_Fast (inline L972-996)\n");
    float V[16], P[16], PV[16], I[16];
    fillStandardPerspective(V);
    CHECK(TryExtractProjectionScale_Fast(P, V) == true,
          "standard perspective V -> true");
    CHECK(floatNear(P[0], 1.0f / 0.5f, 1e-6f), "P[0] == 1/V00");
    CHECK(floatNear(P[5], 1.0f / 1.0f, 1e-6f), "P[5] == 1/V11");
    CHECK(floatNear(P[11], 1.0f / -2.001f, 1e-6f), "P[11] == 1/V32");
    CHECK(floatNear(P[14], 1.0f, 1e-6f), "P[14] == 1.0");
    CHECK(floatNear(P[10], 0.0f, 1e-6f), "P[10] == 0 (P[2][2] slot stays 0)");
    MatrixMultiply(PV, P, V);
    setIdentity(I);
    CHECK(matNear(PV, I, 1e-5f), "P * V == I");
    float Vbad[16];
    std::memcpy(Vbad, V, sizeof(Vbad));
    Vbad[0 * 4 + 1] = 0.5f;
    CHECK(TryExtractProjectionScale_Fast(P, Vbad) == false, "[0][1] != 0 -> false");
    std::memcpy(Vbad, V, sizeof(Vbad));
    Vbad[2 * 4 + 3] = 0.5f;
    CHECK(TryExtractProjectionScale_Fast(P, Vbad) == false, "[2][3] != 1.0 -> false");
    std::memcpy(Vbad, V, sizeof(Vbad));
    Vbad[3 * 4 + 3] = 1.0f;
    CHECK(TryExtractProjectionScale_Fast(P, Vbad) == false, "[3][3] != 0 -> false");
}
void test_ExtractProjectionScale_General() {
    std::printf("[8] ExtractProjectionScale_General ()\n");
    float V[16], G[16], P[16], GV[16], I[16];
    fillStandardPerspective(V);
    ExtractProjectionScale_General(G, V);
    CHECK(TryExtractProjectionScale_Fast(P, V) == true, "fast path applies to this V");
    CHECK(matNear(G, P, 1e-4f), "general result ~= fast-path result");
    MatrixMultiply(GV, G, V);
    setIdentity(I);
    CHECK(matNear(GV, I, 1e-4f), "general result * V == I");
    float Vsing[16] = {0.0f, 0.0f, 0.0f, 0.0f,
                       0.0f, 1.0f, 0.0f, 0.0f,
                       0.0f, 0.0f, 1.0f, 0.0f,
                       0.0f, 0.0f, 0.0f, 1.0f};
    float Gs[16];
    ExtractProjectionScale_General(Gs, Vsing);
    bool allNanBits = true;
    for (int i = 0; i < 16; ++i) {
        uint32_t bits;
        std::memcpy(&bits, &Gs[i], sizeof(bits));
        if (bits != 0x7fc00000u) allNanBits = false;
    }
    CHECK(allNanBits, "singular V -> all 16 outputs bit pattern 0x7fc00000");
}
void test_FullChain() {
    std::printf("[9] Full chain M = inv(V2C)*inv(W2V)*PrevW2V*PrevV2C\n");
    float W2V[16], PrevW2V[16], V2C[16], PrevV2C[16];
    makeRigidZ(W2V, 0.3f, 1.0f, -2.0f, 3.0f);
    std::memcpy(PrevW2V, W2V, sizeof(PrevW2V));
    fillStandardPerspective(V2C);
    std::memcpy(PrevV2C, V2C, sizeof(PrevV2C));
    float invV2C[16], invW2V[16], T1[16], T2[16], M[16], I[16];
    ExtractProjectionScale_General(invV2C, V2C);
    InverseRigid(invW2V, W2V);
    MatrixMultiply(T1, invV2C, invW2V);
    MatrixMultiply(T2, T1, PrevW2V);
    MatrixMultiply(M, T2, PrevV2C);
    setIdentity(I);
    CHECK(matNear(M, I, 1e-4f), "stationary camera -> M == I");
    float PrevW2V2[16];
    makeRigidZ(PrevW2V2, 0.3f, 1.0f, -2.0f, 3.5f);
    MatrixMultiply(T2, T1, PrevW2V2);
    MatrixMultiply(M, T2, PrevV2C);
    bool differs = false;
    for (int i = 0; i < 16; ++i) {
        if (!floatNear(M[i], I[i], 1e-3f)) { differs = true; break; }
    }
    CHECK(differs, "moving camera -> M != I");
}
void test_NonFinitePropagation() {
    std::printf("[10] Non-finite / NaN propagation\n");
    const float nanVal = makeQuietNaN();
    float A[16], B[16], C[16];
    fillA(A); fillB(B);
    A[0] = nanVal;
    MatrixMultiply(C, A, B);
    bool hasNan = false;
    for (int i = 0; i < 16; ++i) if (std::isnan(C[i])) hasNan = true;
    CHECK(hasNan, "MatrixMultiply propagates NaN");
    float M[16], inv[16];
    makeRigidZ(M, 0.3f, 1.0f, -2.0f, 3.0f);
    M[12] = nanVal;
    InverseRigid(inv, M);
    hasNan = false;
    for (int i = 0; i < 16; ++i) if (std::isnan(inv[i])) hasNan = true;
    CHECK(hasNan, "InverseRigid propagates NaN");
    float a[16], b[16];
    bool mask[16];
    fillA(a);
    std::memcpy(b, a, sizeof(b));
    a[3] = nanVal;
    BuildEqualityMask(mask, a, b, matrix_const::kEpsilon);
    CHECK(mask[3] == false, "BuildEqualityMask NaN element -> false");
    CHECK(IsAllEqualMask(mask) == 0, "NaN matrix -> promotion gate says not-equal");
}
}
int main() {
    std::printf("warppulse matrix_math_tests — reconstructed matrix core (release 1)\n");
    std::printf("================================================================\n");
    test_InverseRigid();
    test_MatrixMultiply();
    test_MatrixTranspose();
    test_BuildEqualityMask();
    test_IsRotationWithinDegrees();
    test_CopyRowsFromFloat4();
    test_TryExtractProjectionScale_Fast();
    test_ExtractProjectionScale_General();
    test_FullChain();
    test_NonFinitePropagation();
    std::printf("================================================================\n");
    std::printf("%d checks, %d failures\n", g_checks, g_failures);
    if (g_failures == 0) {
        std::printf("ALL TESTS PASSED\n");
        return 0;
    }
    std::printf("TESTS FAILED\n");
    return 1;
}
