#pragma once
#include <cmath>
#include <cfloat>
#include <cstring>
#include <string_view>
namespace hulkpc {
// CTAB describes a layout, not the shader's actual multiplication convention.
// Keep potentially camera-dependent originals when Hor+ is requested, but
// only apply the correction to the audited original PC shader identities.
inline bool HasSceneProjectionBinding(bool hasView,bool hasWorld,unsigned matrixClass,bool originalFont,unsigned view) noexcept {
  return hasView && hasWorld && matrixClass==3 && !originalFont && view<=252;
}
inline bool ProtectOriginalVertexShader(bool fontCorrection,bool originalFont,bool sceneCorrection,bool hasSceneBinding) noexcept {
  return (fontCorrection && originalFont) || (sceneCorrection && hasSceneBinding);
}
// 81 World+ViewProj programs (7 unique SHA-256 values) in the pinned original
// PC ShaderEffects archive. All compute projected X from DP4 with c11, Y
// with c12, Z with c13 and W with c14. No Xenos bytecode is used here.
inline bool IsOriginalSceneProjectionShader(std::wstring_view sha) noexcept {
  constexpr std::wstring_view originals[]={
    L"12d41255064daef67ca5e571ff744fbf6806b428a730b20acf42e9357b7e3721",
    L"168c4e3eff7430c2c289dd5aa04c233863227462f41a82508c9f90d99129f0c3",
    L"5bba1d094f6a6bdb1d9d84d34135ecb2591931137b49d5150f6e38d8d55d8f51",
    L"8732b0ed645efaf72a6c188d39198fe8e8eb7a486f23683712ff575740e03602",
    L"b050fed7c007db3be11a630775214c2a4abb071c85b572c72f7fc409b959f93e",
    L"bc92733aba14002c58a608e087f2084982bc09fac586c7bf8edab97313b351a6",
    L"d1c342920dda11e5acfe8bbb764172ac1eeb0374214360a2158175283b0e09f2"};
  for(const auto original:originals)if(sha==original)return true;
  return false;
}
inline bool HasVerifiedSceneProjection(bool candidateBinding,unsigned view,unsigned world,bool originalShader) noexcept {
  return candidateBinding && view==11 && world==7 && originalShader;
}
// Each DP4 consumes a full constant register for ONE output component.
// Scale all four lanes of c11, not the X lane of c11,c12,c13,c14. The latter
// would change Y, depth and clip W for a general transformed position.
// The original half-pixel correction (separate c0 * W) stays untouched.
inline bool MakeHorPlusProjection(const float (&source)[16],double scale,float (&output)[16]) noexcept {
  if(!std::isfinite(scale)||scale<0.6||scale>1.8||std::abs(scale-1.0)<0.0001)return false;
  float result[16];
  for(unsigned i=0;i<16;++i) {
    const double v=double(source[i])*(i<4?scale:1.0);
    if(!std::isfinite(v)||std::abs(v)>double(FLT_MAX))return false;
    result[i]=static_cast<float>(v);
  }
  std::memcpy(output,result,sizeof(result));
  return true;
}
}
