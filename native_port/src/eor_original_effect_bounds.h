#pragma once
#include <array>
#include <bit>
#include <cstdint>

namespace hulk::eor::source_fields {
// USA 8261CBF8, 826C5090, 82234D88 and 825B8700. Scratch is a
// disjoint 40-byte live region: animation output at +0, bounds +16.
// The animation query 825F3CE0 and linked-world update 825E40B0
// remain explicit original services. Finite binary32, acyclic emitters.
template<class Ops> void UpdateOriginalEffectBoundsNative(std::uint32_t p,std::uint32_t scratch,Ops& ops){
  using U=std::uint32_t;
  const auto f=[&](U a){return std::bit_cast<float>(ops.ReadWord(a));};
  const auto w=[&](U a,float v){ops.WriteWord(a,std::bit_cast<U>(v));};
  const auto b=scratch+16u;
  const float zero=f(0x820005a0u);
  const float z=f(p+88u),y=f(p+84u),x=f(p+80u);
  w(b+8u,z-zero);w(b+4u,y-zero);w(b,x-zero);
  const float z2=f(p+88u),y2=f(p+84u),x2=f(p+80u);
  w(b+20u,z2+zero);w(b+12u,x2+zero);w(b+16u,y2+zero);
  if(!ops.ReadWord(p+220u)){
    for(U i=0;i<12u;i+=4u){const auto v=f(p+80u+i);w(b+12u+i,v);w(b+i,v);}
  }else{
    if(const auto anim=ops.ReadWord(p+228u)){
      ops.QueryOriginalEffectAnimationBounds(anim,p+32u,scratch,0u);
      const auto radius=f(scratch+12u);
      for(U i=0;i<24u;i+=4u)w(b+i,i<12u?f(b+i)-radius:f(b+i)+radius);
    }
    for(auto node=ops.ReadWord(ops.ReadWord(p+224u));node;node=ops.ReadWord(node+12u)){
      std::array<float,6> e{};for(U i=0;i<6u;++i)e[i]=f(node+100u+4u*i);
      for(U i=0;i<6u;++i){const float old=f(b+4u*i);if(i<3u?e[i]<old:e[i]>old)w(b+4u*i,e[i]);else w(b+4u*i,old);}
    }
    const float low=f(b+4u)<f(b)?f(b+4u):f(b);
    const float min=f(b+8u)<low?f(b+8u):low;
    bool reset=min<f(0x820692dcu);
    if(!reset){const float high=f(b+16u)>f(b+12u)?f(b+16u):f(b+12u);const float max=f(b+20u)>high?f(b+20u):high;reset=max>f(0x82068328u);}
    if(reset){const float max=f(0x820006e4u);w(b+20u,max);w(b+16u,max);w(b+12u,max);const float min=f(0x8201222cu);w(b+4u,min);w(b,min);w(b+8u,min);}
  }
  if(!(ops.ReadWord(p+16u)&0x40000000u))if(const auto manager=ops.ReadWord(p+96u)){ops.UpdateOriginalEffectWorldBounds(manager,p,b);return;}
  for(U i=0;i<24u;i+=4u)w(p+128u+i,f(b+i));
}
} // namespace hulk::eor::source_fields
