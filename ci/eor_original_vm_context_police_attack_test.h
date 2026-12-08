#pragma once
#include "eor_original_vm_context_police_attack.h"
#include <cstdlib>
#include <map>

inline void TestOriginalVmContextPoliceAttack(){
  using U=std::uint32_t;using namespace hulk::eor::source_fields;
  struct Ops{
    std::map<U,U> m;U rays=0,sockets=0,targets=0,reads=0,reserved=0,released=0,mode=0;
    bool available=true;
    static void Check(bool b){if(!b)std::abort();}
    U ReadWord(U a){++reads;return m.at(a);}
    U ReadByte(U a){return ReadWord(a)&255u;}
    void WriteWord(U a,U v){m[a]=v;}
    void WriteByte(U a,U v){m[a]=v&255u;}
    void CallOriginalPoliceSocket(U f,U p,U id,U matrix){Check(f==0x1111u&&p==0x5000u&&id==0x105f122du&&matrix==0x9000u);++sockets;WriteWord(matrix+48u,0u);WriteWord(matrix+52u,0x3f800000u);WriteWord(matrix+56u,0u);}
    U CallOriginalPoliceRay(U f,U p,U filter,U start,U end,U hit){
      Check(f==0x2222u&&p==0x3008u&&filter==0x9300u&&start==0x9100u&&end==0x9200u&&hit==0x9400u);
      Check(ReadWord(filter)==0x00180005u&&ReadWord(filter+16u)==0x3000u&&!ReadWord(filter+4u)&&!ReadWord(filter+8u)&&ReadByte(filter+12u)==1u&&ReadByte(filter+13u)==1u&&!ReadByte(filter+14u)&&ReadByte(filter+15u)==0xabu);
      Check(!ReadWord(start)&&ReadWord(start+4u)==0x3f800000u&&!ReadWord(start+8u)&&ReadWord(end)==0x40000000u&&!ReadWord(end+4u)&&!ReadWord(end+8u));
      for(U i=0;i<=60u;i+=4u)Check(!ReadWord(hit+i));
      Check(ReadWord(hit+64u)==0xffffffffu&&!ReadByte(hit+68u)&&!ReadWord(hit+72u)&&ReadByte(hit+69u)==0xcdu);
      ++rays;WriteWord(hit+56u,mode==1u?0x7777u:0x8888u);WriteWord(0x1004u,0x2100u);return mode?0x101u:0x100u;
    }
    U CallOriginalPoliceAttackTarget(U f,U p){Check(f==0x3333u&&p==0x3000u);++targets;return 0x7777u;}
    std::optional<OriginalPoliceAttackScratch> AcquireOriginalPoliceAttackScratch(){if(!available)return std::nullopt;++reserved;return OriginalPoliceAttackScratch{0x9000u,0x9100u,0x9200u,0x9300u,0x9400u};}
    void ReleaseOriginalPoliceAttackScratch(OriginalPoliceAttackScratch s){Check(s.matrix==0x9000u&&s.start==0x9100u&&s.end==0x9200u&&s.filter==0x9300u&&s.hit==0x9400u);++released;}
  } o;
  const auto check=Ops::Check;
  constexpr U owner=0x3000u,frame=0x1000u;
  o.m={{frame+4u,0x2000u},{frame+12u,owner},{0x200cu,0xffu},{0x210cu,0x55u},
    {owner,0x4000u},{owner+8u,0x4100u},{0x4000u+408u,0x3333u},{0x4104u,0x2222u},
    {owner+1020u,0x5000u},{0x5000u,0x6000u},{0x6000u+372u,0x1111u},
    {owner+64u,0x3f800000u},{owner+68u,0u},{owner+72u,0u},{owner+80u,0u},{owner+84u,0u},{owner+88u,0u},
    {owner+216u,2u},{owner+756u,0x40000000u},{owner+760u,0u},{owner+764u,0u},
    {owner+1376u,0x3f800000u},{owner+1408u,0u},{0x820005a0u,0u},{0x82000428u,0x3f800000u},
    {0x930fu,0xabu},{0x9445u,0xcdu}};
  check(TryBuildOriginalContextPoliceAttack(0x8217d5d0u,frame,o)&&!o.ReadByte(0x200cu)&&!o.rays);
  o.m[owner+1376u]=0u;o.m[owner+1408u]=0x3f800000u;
  check(TryBuildOriginalContextPoliceAttack(0x82463ce8u,frame,o)&&!o.ReadByte(0x200cu)&&!o.rays);
  o.m[owner+1408u]=0u;
  for(U mode=0;mode<3u;++mode){o.mode=mode;o.m[frame+4u]=0x2000u;
    check(TryBuildOriginalContextPoliceAttack(mode&1u?0x8217d5d0u:0x82463ce8u,frame,o)&&o.ReadByte(0x210cu)==(mode==2u?0u:1u));}
  check(o.rays==3u&&o.sockets==3u&&o.targets==2u&&o.reserved==5u&&o.released==5u);
  o.available=false;const auto reads=o.reads;
  check(!TryBuildOriginalContextPoliceAttack(0x8217d5d0u,frame,o)&&!TryBuildOriginalContextPoliceAttack(0x82463cecu,frame,o)&&o.reads==reads);
  struct Missing{U ReadWord(U){std::abort();}}missing;
  check(!TryBuildOriginalContextPoliceAttack(0x82463ce8u,frame,missing));
}
