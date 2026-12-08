#pragma once
#include "eor_original_civilian_constructor.h"
#include <cstdlib>
#include <map>

inline void TestOriginalCivilianConstructor(){
  using U=std::uint32_t;using namespace hulk::eor::source_fields;
  struct Ops {
    std::map<U,U> m;U mode=0,allocs=0,gates=0,resolves=0,notifications=0;
    static void Check(bool ok){if(!ok)std::abort();}
    U ReadWord(U a){return m.at(a);}
    U ReadByte(U a){return ReadWord(a)&255u;}
    U ReadHalf(U a){return ReadWord(a)>>16u;}
    void WriteWord(U a,U v){m[a]=v;}
    void WriteByte(U a,U v){m[a]=v&255u;}
    U CallCivilianComponentGate(U p){Check(p==0x8000u);++gates;return mode&1u;}
    U ResolveCivilianComponentService(U p){Check(p==0x9000u);++resolves;return mode&2u?0x5000u:0u;}
    void CallCivilianComponentVirtual(U f,U p,U a){Check(f==0x1111u&&p==0x5000u&&a==0x30d0u);++notifications;}
    U AllocateVmValue(U n,U b){Check(n==56u&&b==3u&&!allocs);++allocs;return 0x10000u;}
  };
  const auto check=Ops::Check;
  for(U mode=0;mode<8u;++mode){
    Ops o;o.mode=mode;
    o.m={{0x820005a0u,0u},{0x82000428u,0x3f800000u},{0x82001538u,0x3ecccccdu},
         {0x8204aa44u,0x38000000u},{0x82e67b50u,0xffffffffu},{0x82e31088u,0x12345678u},
         {0x82e680c0u,0x8000u},{0x82e5aa94u,mode&4u?0x9000u:0u},
         {0x5000u,0x6000u},{0x6018u,0x1111u},{0x82076e44u,0x82715810u},{0x82075538u,0x827086a8u}};
    constexpr U p=0x3000u;
    // Poison every original word and byte, then verify uninitialized fields.
    for(U i=0;i<1104u;++i)o.m[p+i]=0xa5a5a5a5u;
    for(U i=0;i<56u;++i)o.m[0x10000u+i]=0xababababu;
    for(U i=0;i<5u;++i){o.m[0x82e4fce0u+i]=(i==1u||i==2u)?2u:9u;o.m[0x82e4fcd8u+i]=255u;}
    for(U i=0;i<3u;++i)o.m[0x82e4fcd0u+i]=3u-i;
    check(InitializeOriginalCivilian(p,o)==p);
    check(o.gates==1u&&o.resolves==((!(mode&1u)&&(mode&4u))?1u:0u));
    check(o.notifications==(mode==6u?1u:0u));
    check(o.allocs==1u&&o.ReadWord(0x82e67b50u)==0u&&o.ReadWord(p)==0x82008cc0u);
    check(o.ReadWord(p+32u)==0x3f800000u&&!o.ReadWord(p+36u)&&o.ReadWord(p+156u)==0xffffffffu);
    check(o.ReadWord(p+256u)==0x82075508u&&o.ReadWord(p+260u)==p&&o.ReadWord(p+472u)==0u);
    check(o.ReadWord(p+580u)==0x82076e30u&&o.ReadWord(p+592u)==p+256u&&o.ReadWord(p+620u)==0x3f800000u&&o.ReadWord(p+624u)==0x10000u);
    check(o.ReadWord(0x10000u)==0x82068d14u&&o.ReadWord(0x10000u+36u)==0xababababu);
    check(o.ReadWord(p+840u)==1u&&o.ReadWord(p+844u)==0u&&o.ReadWord(p+848u)==2u);
    check(o.ReadByte(0x82e4fce1u)==3u&&o.ReadByte(0x82e4fce2u)==2u&&!o.ReadByte(0x82e4fcd8u)&&o.ReadByte(0x82e4fcd2u)==2u);
    U seed=0x12345678u;for(U i=0;i<3u;++i)seed=seed*0x41c64e6fu+0x303bu;
    check(o.ReadWord(0x82e31088u)==seed&&o.ReadWord(p+172u)==0xa5a5a5a5u);
    check(o.ReadWord(p+220u)==o.ReadWord(0x82001538u)&&o.ReadWord(p+1060u)==0x3f800000u&&o.ReadWord(p+1088u)==0x3f800000u);
  }
}
