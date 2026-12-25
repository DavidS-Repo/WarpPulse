#include "warppulse_matrix.h"
namespace warppulse::wp {
float* CopyRowsFromFloat4(float* out, const float* r0, const float* r1,
 const float* r2, const float* r3) {
 out[0] = r0[0]; out[1] = r0[1]; out[2] = r0[2]; out[3] = r0[3];
 out[4] = r1[0]; out[5] = r1[1]; out[6] = r1[2]; out[7] = r1[3];
 out[8] = r2[0]; out[9] = r2[1]; out[10] = r2[2]; out[11] = r2[3];
 out[12] = r3[0]; out[13] = r3[1]; out[14] = r3[2]; out[15] = r3[3];
 return out;
}
}
