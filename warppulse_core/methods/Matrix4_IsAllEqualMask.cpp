#include "warppulse_matrix.h"
namespace warppulse::wp {
uint8_t IsAllEqualMask(const bool* mask) {
 for (int i = 0; i < 16; ++i) {
 if (!mask[i]) return 0;
 }
 return 1;
}
}
