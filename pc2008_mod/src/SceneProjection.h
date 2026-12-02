#pragma once
#include <cmath>
#include <cfloat>
#include <cstring>
namespace hulkpc {
// Same eligibility rule for shader replacement protection and scoped draws.
inline bool HasSceneProjectionBinding(bool hasView,bool hasWorld,unsigned matrixClass,bool originalFont,unsigned view) noexcept {
  return hasView && hasWorld && matrixClass==3 && !originalFont && view<=252;
}
inline bool ProtectOriginalVertexShader(bool fontCorrection,bool originalFont,bool sceneCorrection,bool hasSceneBinding) noexcept {
  return (fontCorrection && originalFont) || (sceneCorrection && hasSceneBinding);
}
// Original CTAB matrix class 3: four float4 columns. Only clip X
// changes; depth and W are identical to the original engine matrix.
// Validate the whole candidate before modifying the output.
inline bool MakeHorPlusProjection(const float (&source)[16],double scale,float (&output)[16]) noexcept {
  if(!std::isfinite(scale)||scale<0.6||scale>1.8||std::abs(scale-1.0)<0.0001)return false;
  float result[16];
  for(unsigned i=0;i<16;++i) {
    const double v=double(source[i])*(i%4==0?scale:1.0);
    if(!std::isfinite(v)||std::abs(v)>double(FLT_MAX))return false;
    result[i]=static_cast<float>(v);
  }
  std::memcpy(output,result,sizeof(result));
  return true;
}
}
