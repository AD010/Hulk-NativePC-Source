#pragma once
#include <cmath>
#include <cfloat>
#include <cstring>
#include <string_view>
namespace hulkpc {
// CTAB describes a layout, not the shader's actual multiplication convention.
// Keep potentially camera-dependent originals when Hor+ is requested.
inline bool HasSceneProjectionBinding(bool hasView,bool hasWorld,unsigned matrixClass,bool originalFont,unsigned view) noexcept {
  return hasView && hasWorld && matrixClass==3 && !originalFont && view<=252;
}
inline bool ProtectOriginalVertexShader(bool fontCorrection,bool originalFont,bool sceneCorrection,bool hasSceneBinding) noexcept {
  return (fontCorrection && originalFont) || (sceneCorrection && hasSceneBinding);
}
constexpr unsigned NoSceneProjectionRegister=256;
// Pinned original PC ShaderEffects: 93 of 98 VS occurrences, 11 unique
// programs. Rigid, skinned, ribbons and world-space particles project with
// c11-c14; view-space billboards use c21-c24. Their first DP4 computes X.
// Font, ScreenRect/Renderer and TexturedRect/movie shaders are excluded.
inline unsigned OriginalSceneProjectionRegister(std::wstring_view sha) noexcept {
  constexpr std::wstring_view viewProj[]={
    L"12d41255064daef67ca5e571ff744fbf6806b428a730b20acf42e9357b7e3721",
    L"168c4e3eff7430c2c289dd5aa04c233863227462f41a82508c9f90d99129f0c3",
    L"5bba1d094f6a6bdb1d9d84d34135ecb2591931137b49d5150f6e38d8d55d8f51",
    L"8732b0ed645efaf72a6c188d39198fe8e8eb7a486f23683712ff575740e03602",
    L"b050fed7c007db3be11a630775214c2a4abb071c85b572c72f7fc409b959f93e",
    L"bc92733aba14002c58a608e087f2084982bc09fac586c7bf8edab97313b351a6",
    L"d1c342920dda11e5acfe8bbb764172ac1eeb0374214360a2158175283b0e09f2",
    L"074bb1340d58b6d638105acb480decdb685574dcd0327d6d20f12250f8585d02",
    L"ced6267847dd3a6c6924b74322de93fdeb25548ec8046b8f11c7d7a8e38b8516",
    L"74bd16fe2d16b4ad8144a0c1a703bd6c9d68bda3404d217db02aa8ece9663fd7"};
  for(const auto original:viewProj)if(sha==original)return 11;
  if(sha==L"d9cfd4ea1cd9f0fd280d63d02076394cba2bae3da7efd4a75b604b6335b43b54")return 21;
  return NoSceneProjectionRegister;
}
inline unsigned VerifiedSceneProjectionRegister(std::wstring_view sha,unsigned viewProj,unsigned proj) noexcept {
  const auto reg=OriginalSceneProjectionRegister(sha);
  if((reg==11 && viewProj==11 && proj==NoSceneProjectionRegister) ||
     (reg==21 && proj==21 && viewProj==NoSceneProjectionRegister))return reg;
  return NoSceneProjectionRegister;
}
// Each DP4 consumes a full constant register for ONE output component.
// Scale all four lanes of the X register, not one lane in each register.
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
