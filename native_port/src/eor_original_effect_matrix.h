#pragma once
#include <bit>
#include <cmath>
#include <cstdint>

namespace hulk::eor::source_fields {
struct OriginalEffectAxis {float x,y,z;};
// USA 821B8C28 / 82A5B5DC: same length calculation as 821C15D8.
// Source values are finite binary32, round-to-nearest-even, no fast math.
template<class Ops> OriginalEffectAxis NormalizeOriginalEffectAxis(OriginalEffectAxis v,Ops& ops){
  const auto zero=std::bit_cast<float>(ops.ReadWord(0x820005a0u));
  const float len=std::sqrt(std::fma(v.z,v.z,std::fma(v.x,v.x,v.y*v.y)));
  if(len!=zero){const float inv=std::bit_cast<float>(ops.ReadWord(0x82000428u))/len;v={v.x*inv,v.y*inv,v.z*inv};}
  return v;
}
// USA 8261EB30: copy the original global matrix first, then replace
// three basis rows and position. Preserve the source's repeated direction reads
// in the non-small-vector branch and its exact asymmetric FMA formulas.
// Matrix, direction and position are distinct live source regions.
// Finite binary32 values/intermediates; no fast-math or contraction.
template<class Ops> void BuildOriginalEffectMatrixNative(std::uint32_t out,std::uint32_t pos,std::uint32_t direction,Ops& ops){
  using U=std::uint32_t;
  const auto f=[&](U p){return std::bit_cast<float>(ops.ReadWord(p));};
  const auto w=[&](U p,float v){ops.WriteWord(p,std::bit_cast<U>(v));};
  const float y=f(direction+4u),x=f(direction),z=f(direction+8u);
  const float norm=std::fma(z,z,std::fma(x,x,y*y)),small=f(0x820037f0u);
  OriginalEffectAxis axis;
  if(norm<small){const float a=f(0x82e3109cu),b=f(0x82e310a0u),c=f(0x82e310a4u);axis={a,b,c};}
  else {const float a=f(direction+4u),c=f(direction+8u);axis={x,a,c};}
  for(U i=0;i<64u;i+=4u)w(out+i,f(0x82e67e90u+i));
  const auto mid=NormalizeOriginalEffectAxis(axis,ops);
  const float uz=f(0x82e310a4u),uy=f(0x82e310a0u),ux=f(0x82e3109cu),zero=f(0x820005a0u);
  const float dot=std::fma(ux,mid.x,std::fma(mid.y,uy,mid.z*uz));
  const float limit=f(0x820064b0u);
  const float a=mid.x,b=mid.y,c=mid.z;
  OriginalEffectAxis right,third;
  if((dot<zero?-dot:dot)>limit){
    const float vz=f(0x82e310b0u),vx=f(0x82e310a8u),vy=f(0x82e310acu);
    const float p=vz*a,q=b*vx,r=c*vy;
    const float ry=std::fma(c,vx,-p),rz=std::fma(vy,a,-q),rx=std::fma(b,vz,-r);
    right={rx,ry,rz};
    third={std::fma(ry,c,-(rz*b)),std::fma(rz,a,-(c*rx)),std::fma(b,rx,-(ry*a))};
  }else{
    const float p=uy*a,q=b*uz,r=c*ux;
    const float rz=std::fma(b,ux,-p),rx=std::fma(c,uy,-q),ry=std::fma(uz,a,-r);
    const float t=std::fma(ry,uy,rz*uz);
    const float qy=std::fma(c,rx,-(rz*a)),qz=std::fma(ry,a,-(b*rx)),qx=std::fma(rz,b,-(ry*c));
    const float d1=std::fma(rx,ux,t),d2=std::fma(qx,ux,std::fma(qy,uy,qz*uz));
    if((d1<zero?-d1:d1)<(d2<zero?-d2:d2))third=d2>zero?OriginalEffectAxis{qx,qy,qz}:OriginalEffectAxis{-qx,-qy,-qz};
    else third=d1>zero?OriginalEffectAxis{rx,ry,rz}:OriginalEffectAxis{-rx,-ry,-rz};
    right={std::fma(third.z,b,-(third.y*c)),std::fma(c,third.x,-(third.z*a)),std::fma(third.y,a,-(b*third.x))};
  }
  right=NormalizeOriginalEffectAxis(right,ops);third=NormalizeOriginalEffectAxis(third,ops);
  w(out,right.x);w(out+4u,right.y);w(out+8u,right.z);
  w(out+16u,a);w(out+20u,b);w(out+24u,c);
  w(out+32u,third.x);w(out+36u,third.y);w(out+40u,third.z);
  w(out+48u,f(pos));w(out+52u,f(pos+4u));const float pz=f(pos+8u),one=f(0x82000428u);w(out+56u,pz);w(out+60u,one);
}
} // namespace hulk::eor::source_fields
