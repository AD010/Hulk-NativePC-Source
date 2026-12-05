#pragma once
#include <array>
#include <cmath>
#include <cstdint>
#include <stdexcept>

namespace hulk::eor::shared_anim {
using OriginalAnimationVector=std::array<float,3>;
using OriginalAnimationMatrix=std::array<float,16>;
// USA 822E5B20: row-vector affine transform. The first component's
// dependency order differs from the other two. Each mul/add is rounded
// separately and the fmadds instructions use an explicitly fused result.
inline OriginalAnimationVector TransformOriginalAnimationVector(
    const OriginalAnimationVector& v,const OriginalAnimationMatrix& m) noexcept {
  const auto x=v[0],y=v[1],z=v[2];
  const float xz=m[8]*z;
  const float yy=m[5]*y;
  const float zy=m[6]*y;
  const float a=std::fma(m[4],y,xz);
  const float b=std::fma(m[1],x,yy);
  const float c=std::fma(m[2],x,zy);
  const float rx=std::fma(x,m[0],a);
  const float ry=std::fma(m[9],z,b);
  const float rz=std::fma(m[10],z,c);
  return {rx+m[12],ry+m[13],rz+m[14]};
}
// USA 826BE640 / 826BE6D0 / 826BE770. The original sine/cosine owner
// (82A19AFC -> 82284A30) remains a separate dependency. Inputs here
// are its already-rounded FP32 results, not a replacement trig routine.
inline OriginalAnimationMatrix OriginalAnimationAxisMatrix(unsigned axis,float sine,float cosine) {
  OriginalAnimationMatrix m{};
  m[0]=m[5]=m[10]=m[15]=1.f;
  switch(axis) {
    case 0:m[5]=m[10]=cosine;m[6]=sine;m[9]=-sine;break;
    case 1:m[0]=m[10]=cosine;m[2]=-sine;m[8]=sine;break;
    case 2:m[0]=m[5]=cosine;m[1]=sine;m[4]=-sine;break;
    default:throw std::out_of_range("original animation rotation axis");
  }
  return m;
}
// USA 825EF340: the endpoints -pi and +pi are both retained. Do not
// substitute fmod/remainder: the original repeatedly rounds binary32
// addition/subtraction of its exact two-pi constant. Native malformed
// or nonprogressing input is rejected instead of looping indefinitely.
inline bool WrapOriginalAnimationAngles(OriginalAnimationVector& angles) noexcept {
  constexpr float pi=0x1.921fb6p+1f,tau=0x1.921fb6p+2f;
  for(auto& angle:angles) {
    if(!std::isfinite(angle))return false;
    while(angle< -pi) {
      const float next=angle+tau;
      if(!(next>angle))return false;
      angle=next;
    }
    while(angle>pi) {
      const float next=angle-tau;
      if(!(next<angle))return false;
      angle=next;
    }
  }
  return true;
}
} // namespace hulk::eor::shared_anim
