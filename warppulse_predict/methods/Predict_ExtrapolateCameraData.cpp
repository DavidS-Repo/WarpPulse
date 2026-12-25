#include <cstring>
#include "warppulse_predict_plugin.h"
namespace sl::predict {
int32_t Predict_ExtrapolateCameraData(const PredictCameraData* curCamera,
 const Float4x4* prevWorldToView,
 uint32_t ,
 PredictPredictedCameraData* outPredicted) {
 const float* cur = curCamera->worldToView.m;
 const float* prev = prevWorldToView->m;
 float curRT[16] = {
 cur[0], cur[4], cur[8], 0.0f,
 cur[1], cur[5], cur[9], 0.0f,
 cur[2], cur[6], cur[10], 0.0f,
 0.0f, 0.0f, 0.0f, 1.0f,
 };
 const float curTx = cur[12], curTy = cur[13], curTz = cur[14];
 const float posCurX = -(curTx * curRT[0] + curTy * curRT[4] + curTz * curRT[8]);
 const float posCurY = -(curTx * curRT[1] + curTy * curRT[5] + curTz * curRT[9]);
 const float posCurZ = -(curTx * curRT[2] + curTy * curRT[6] + curTz * curRT[10]);
 float prevRT[16] = {
 prev[0], prev[4], prev[8], 0.0f,
 prev[1], prev[5], prev[9], 0.0f,
 prev[2], prev[6], prev[10], 0.0f,
 0.0f, 0.0f, 0.0f, 1.0f,
 };
 const float prevTx = prev[12], prevTy = prev[13], prevTz = prev[14];
 const float posPrevX = -(prevTx * prevRT[0] + prevTy * prevRT[4] + prevTz * prevRT[8]);
 const float posPrevY = -(prevTx * prevRT[1] + prevTy * prevRT[5] + prevTz * prevRT[9]);
 const float posPrevZ = -(prevTx * prevRT[2] + prevTy * prevRT[6] + prevTz * prevRT[10]);
 const float predPosX = (posCurX - posPrevX) + posCurX;
 const float predPosY = (posCurY - posPrevY) + posCurY;
 const float predPosZ = (posCurZ - posPrevZ) + posCurZ;
 float deltaR[16]{};
 Predict_MatrixMultiply4x4(deltaR, curRT, prevRT);
 Predict_MatrixMultiply4x4(outPredicted->predictedViewToWorld.m, deltaR, curRT);
 outPredicted->predictedViewToWorld.m[12] = predPosX;
 outPredicted->predictedViewToWorld.m[13] = predPosY;
 outPredicted->predictedViewToWorld.m[14] = predPosZ;
 outPredicted->predictedViewToWorld.m[15] = 1.0f;
 outPredicted->viewToClip = curCamera->viewToClip;
 return 0;
}
}
