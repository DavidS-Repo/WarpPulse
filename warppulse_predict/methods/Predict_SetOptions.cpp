#include "warppulse_predict_plugin.h"
namespace sl::predict {
Result slPredictSetOptions(const PredictOptions* options) {
 return slSetData(options != nullptr ? &options->base : nullptr, nullptr);
}
}
