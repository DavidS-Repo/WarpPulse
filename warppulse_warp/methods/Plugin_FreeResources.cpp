#include "warppulse_warp_plugin.h"
#include "warppulse_warp_stubs.h"
namespace sl::warppulse {
Result slFreeResources() {
 WarpPulseContext* core = gCore;
 int lockErr = MtxLock(&core->resourceMutex);
 if (lockErr != 0) {
 ThrowCError(lockErr);
 }
 lockErr = MtxLock(&core->evalMutex);
 if (lockErr != 0) {
 ThrowCError(lockErr);
 }
 if (core->wpFeatureHandle != nullptr) {
 if (core->gameCmdCtx != nullptr) {
 core->gameCmdCtx->flushAll();
 }
 if (core->evalCmdCtx != nullptr) {
 core->evalCmdCtx->flushAll();
 }
 if (core->presentCmdCtx != nullptr) {
 core->presentCmdCtx->flushAll();
 }
 core->wpContext->releaseFeature(core->wpFeatureHandle, "wp.warppulse");
 core->wpFeatureHandle = nullptr;
 }
 MtxUnlock(&core->evalMutex);
 MtxUnlock(&core->resourceMutex);
 return Result::eOk;
}
}
