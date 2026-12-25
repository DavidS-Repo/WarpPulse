#include <cstdint>
#include "warppulse_warp_plugin.h"
#include "warppulse_warp_stubs.h"
namespace sl::warppulse {
namespace {
constexpr const char kSourceFile[] =
 "C:\\JF141tB-J\\0\\warplink\\sdk\\source\\plugins\\wp.warppulse\\warppulseEntry.cpp";
}
Result slIsSupported(const void* adapterInfo) {
 WarpPulseContext* core = gCore;
 void* fnPtr = nullptr;
 if (gPluginContext->parameters->getPointerParam("wp.param.common.findAdapter", &fnPtr) &&
 fnPtr != nullptr) {
 using PFunFindAdapter = Result (*)(const void*, uint32_t);
 auto findAdapter = reinterpret_cast<PFunFindAdapter>(fnPtr);
 return findAdapter(adapterInfo, core->supportedAdaptersMask);
 }
 SlLogEmit(ConsoleForeground::eRed, kSourceFile, 0x589u, "slIsSupported",
 LogType::eError, 1u, "wp.common not loaded");
 return Result::eErrorFeatureMissing;
}
}
