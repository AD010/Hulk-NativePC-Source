#pragma once
#include "eor_original_effect_bounds.h"
#include <cstdlib>
#include <map>

inline void TestOriginalEffectBounds(){
  using U=std::uint32_t;using namespace hulk::eor::source_fields;
  struct Ops{
    std::map<U,U> m;U animation=0,world=0;std::array<U,6> result{};
    static void Check(bool b){if(!b)std::abort();}
    U ReadWord(U a){return m.at(a);}
    void WriteWord(U a,U v){m[a]=v;}
    void QueryOriginalEffectAnimationBounds(U a,U b,U c,U d){Check(a==0x4000u&&b==0x2020u&&c==0x7000u&&!d);++animation;WriteWord(c+12u,0x40000000u);}
    void UpdateOriginalEffectWorldBounds(U a,U b,U c){Check(a==0x9000u&&b==0x2000u&&c==0x7010u);++world;for(U i=0;i<6u;++i)result[i]=ReadWord(c+4u*i);}
  };
  const auto check=Ops::Check;
  constexpr U p=0x2000u;
  const auto bits=[](float v){return std::bit_cast<U>(v);};
  for(U mode=0;mode<64u;++mode){
    Ops o;const bool resource=bool(mode&1u),anim=bool(mode&2u),emitter=bool(mode&4u),linked=bool(mode&8u),extreme=bool(mode&16u),suppressed=bool(mode&32u);
    const float x=extreme?-50001.0f:1.0f;
    o.m={{0x820005a0u,0u},{0x820692dcu,bits(-50000.0f)},{0x82068328u,bits(50000.0f)},{0x8201222cu,0xff7fffffu},{0x820006e4u,0x7f7fffffu},
      {p+80u,bits(x)},{p+84u,bits(2)},{p+88u,bits(3)},{p+220u,resource?0x3000u:0u},{p+228u,anim?0x4000u:0u},{p+224u,0x5000u},{0x5000u,emitter?0x6000u:0u},{0x600cu,0u},{p+16u,suppressed?0x40000000u:0u},{p+96u,linked?0x9000u:0u}};
    for(U i=0;i<6u;++i){o.WriteWord(0x6064u+4u*i,bits(i<3u?-5.0f:10.0f));o.WriteWord(p+128u+4u*i,0xababababu);}
    UpdateOriginalEffectBoundsNative(p,0x7000u,o);
    check(o.animation==U(resource&&anim)&&o.world==U(linked&&!suppressed));
    for(U i=0;i<6u;++i){
      const float pos=i%3u==0u?x:i%3u==1u?2.0f:3.0f;
      float v=pos;
      if(resource){if(anim)v+=i<3u?-2.0f:2.0f;if(emitter)v=i<3u?(v<-5.0f?v:-5.0f):(v>10.0f?v:10.0f);}
      const U expected=resource&&extreme?(i<3u?0xff7fffffu:0x7f7fffffu):bits(v);
      if(o.world){check(o.result[i]==expected&&o.ReadWord(p+128u+4u*i)==0xababababu);}else check(o.ReadWord(p+128u+4u*i)==expected);
    }
  }
}
