#pragma once
#include "eor_original_civilian_resource_command.h"
#include <array>
#include <cstdlib>
#include <map>

inline void TestOriginalCivilianResourceCommand(){
  using U=std::uint32_t;using namespace hulk::eor::source_fields;
  struct Ops{
    std::map<U,U> m,live;U ready=0,gates=0,clocks=0;bool gate=false,fail=false;
    static void Check(bool b){if(!b)std::abort();}
    U ReadWord(U a){return m.at(a);}
    void WriteWord(U a,U v){m[a]=v;}
    U AllocateVmValue(U n,U b){Check(n==b&&(n==12u||n==52u));if(n==12u&&fail)return 0u;const U p=n==52u?0x60000u:0x60100u;Check(!live.contains(p));live[p]=n;return p;}
    void CallOriginalCivilianResourceReady(U f,U p){Check(f==0x1111u&&p==0x20000u);++ready;}
    U CallCivilianComponentGate(U p){Check(p==0x41000u&&ready==gates+1u);++gates;return gate?0x101u:0x100u;}
    U CallOriginalCivilianResourceClock(U f,U p,U context){Check(f==0x2222u&&p==0x42000u&&context==0x50020u);++clocks;return 0x3fa00000u;}
  };
  const auto check=Ops::Check;
  constexpr U p=0x20000u,cmd=0x60000u,node=0x60100u,list=0x50004u,one=0x3f800000u,neg=0xbf800000u;
  for(U axis=0;axis<4u;++axis)for(U mode=0;mode<8u;++mode){
    Ops o;o.gate=(mode&1u)!=0u;o.fail=(mode&2u)!=0u;
    o.m={{0x820005a0u,0u},{0x82000428u,one},{0x82000a44u,0x3f000000u},{0x82e31118u,1u},{0x82e3111cu,2u},{0x82e31120u,0u},
         {p,0x40000u},{0x4007cu,0x1111u},{p+212u,0x1357u},{0x82e680c0u,0x41000u},{0x82e5aa94u,0x50000u},
         {0x82e71760u,0x42000u},{0x42000u,0x43000u},{0x43010u,0x2222u},{list,0u}};
    for(U i=0;i<16u;++i)o.WriteWord(p+32u+i*4u,0u);
    for(U i=0;i<3u;++i)o.WriteWord(p+32u+20u*i,axis==3u||axis==i?one:neg);
    o.WriteWord(p+92u,one);const std::array<U,3> position{0x40000000u,0xc0400000u,0x40800000u};
    for(U i=0;i<3u;++i)o.WriteWord(p+80u+4u*i,position[i]);
    for(U i=1036u;i<1092u;i+=4u)o.WriteWord(p+i,0xababababu);
    const U id=mode&4u?0u:0x12345678u;
    FinishOriginalCivilianResource(p,id,o);
    check(o.ready==1u&&o.gates==1u);
    if(o.gate){check(!o.clocks&&o.live.empty()&&!o.ReadWord(list)&&o.ReadWord(p+1036u)==0xababababu);continue;}
    check(o.clocks==1u&&o.live.at(cmd)==52u&&o.live.size()==(o.fail?1u:2u));
    check(o.ReadWord(cmd)==0x820050e0u&&o.ReadWord(cmd+4u)==0x1357u&&!o.ReadWord(cmd+8u)&&!o.ReadWord(cmd+12u)&&o.ReadWord(cmd+16u)==id&&o.ReadWord(cmd+48u)==0x3fa00000u);
    for(U i=0;i<3u;++i)check(o.ReadWord(p+1036u+4u*i)==position[i]&&o.ReadWord(p+1064u+4u*i)==position[i]&&o.ReadWord(cmd+20u+4u*i)==position[i]);
    for(U i=0;i<4u;++i){const U expected=axis==i?one:0u;check(o.ReadWord(p+1076u+4u*i)==expected&&o.ReadWord(p+1048u+4u*i)==expected&&o.ReadWord(cmd+32u+4u*i)==expected);}
    if(o.fail)check(!o.ReadWord(list));else check(o.ReadWord(list)==node&&o.ReadWord(node)==cmd&&o.ReadWord(node+4u)==node&&!o.ReadWord(node+8u));
  }
}
