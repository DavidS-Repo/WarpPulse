#include "warppulse_predict_plugin.h"
namespace sl::predict {
Result slPredictGetState(PredictState* state) {
 return wpGetData(nullptr, state != nullptr ? &state->base : nullptr, nullptr);
}
}
