#pragma once
#include "eor_original_vm_context_action_builders.h"
#include "eor_original_vm_context_boss_range_builders.h"
#include <array>
#include <cstdlib>

inline void TestOriginalVmContextActionBuilders(){
  using U=std::uint32_t;using namespace hulk::eor::source_fields;
  const auto check=[](bool b){if(!b)std::abort();};
  struct Base{
    std::array<unsigned char,0x8000> m{};U reads=0,writes=0,last=0;
    U ReadByte(U a){++reads;return m.at(a);}
    U ReadWord(U a){++reads;switch(a){case 0x82e71760u:return 0x7000u;case 0x82e61188u:return last;case 0x820139c8u:return 0x43480000u;case 0x820005a0u:return 0u;case 0x82001228u:return 0x40000000u;case 0x82000428u:return 0x3f800000u;default:break;}U v=0;for(U i=0;i<4u;++i)v=(v<<8u)|m.at(a+i);return v;}
    void WriteByte(U a,U v){++writes;m.at(a)=static_cast<unsigned char>(v);}
    void Word(U a,U v){for(U i=0;i<4u;++i)m.at(a+i)=static_cast<unsigned char>(v>>((3u-i)*8u));}
    void F(U a,float v){Word(a,std::bit_cast<U>(v));}
  };
  struct Ops:Base{
    U probes=0,clock_calls=0,carry_calls=0,boss_calls=0;
    float now=10.f;
    U CallContextMeleeObject(U f,U p){if(f!=0x1234u||p!=0x2000u)std::abort();++probes;return 0u;}
    U CallContextMeleeRadiusBits(U,U){std::abort();}
    U CallContextBackupClockBits(U f,U p,U k){if(f!=0x4444u||p!=0x7000u||k!=0x82e67e60u)std::abort();++clock_calls;return std::bit_cast<U>(now);}
    void WriteWord(U a,U v){if(a!=0x82e61188u)std::abort();++writes;last=v;}
    void CallContextCarryEnd(U f,U p){if(f!=0x5555u||p!=0x2000u||carry_calls++)std::abort();Word(p,0x5400u);}
    void CallContextCarryFloat(U f,U p,U v){if(f!=0x7777u||p!=0x2000u||v!=0x43480000u||carry_calls++!=1u)std::abort();}
    U CallContextBossFloatBits(U f,U p){if(p!=0x2000u)std::abort();++boss_calls;if(boss_calls==1u){if(f!=0x8888u)std::abort();Word(p,0x5400u);Word(0x1004u,0x4100u);return 0xc0400000u;}if(f!=0xaaa2u||boss_calls>3u)std::abort();return boss_calls==2u?0x40a00000u:0x41200000u;}
  } ops;
  constexpr U f=0x1000u,o=0x2000u,a=0x4000u;
  ops.Word(f+4u,a);ops.Word(f+12u,o);ops.Word(o,0x5000u);ops.Word(0x5000u+408u,0x1234u);
  ops.F(o+1224u,3.f);ops.F(o+1232u,4.f);ops.Word(a+12u,0x12345678u);
  ops.F(o+1360u,6.f);check(TryBuildOriginalContextAction(0x8212ef60u,f,ops)&&ops.probes==2u&&ops.ReadWord(a+12u)==0x01345678u);
  ops.Word(o+1476u,1u);ops.F(o+1364u,5.f);check(TryBuildOriginalContextAction(0x8242b2c0u,f,ops)&&!ops.ReadByte(a+12u));
  ops.Word(o+1476u,2u);ops.F(o+1460u,6.f);check(TryBuildOriginalContextAction(0x8242b2c0u,f,ops)&&ops.ReadByte(a+12u)==1u);
  for(U mode:{3u,4u,0xffffffffu}){ops.Word(o+1476u,mode);const auto count=ops.writes;check(TryBuildOriginalContextAction(0x8242b2c0u,f,ops)&&ops.writes==count);}
  ops.WriteByte(o+216u,2u);ops.F(o+756u,3.f);ops.F(o+760u,3.f);ops.F(o+764u,4.f);
  ops.F(o+1372u,5.f);ops.F(o+1472u,6.f);check(TryBuildOriginalContextAction(0x82178b80u,f,ops)&&ops.ReadByte(a+12u)==1u);
  ops.F(o+1372u,6.f);ops.F(o+1472u,5.f);check(TryBuildOriginalContextAction(0x82459ce8u,f,ops)&&ops.ReadByte(a+12u)==1u);
  ops.Word(0x7000u,0x7400u);ops.Word(0x7410u,0x4444u);ops.F(o+1452u,10.f);
  check(TryBuildOriginalContextAction(0x82463810u,f,ops)&&ops.clock_calls==0u&&!ops.ReadByte(a+12u));
  ops.WriteByte(o+1448u,1u);check(TryBuildOriginalContextAction(0x82145090u,f,ops)&&ops.clock_calls==1u&&ops.ReadByte(a+12u)==1u);
  check(TryBuildOriginalContextAction(0x82146110u,f,ops)&&ops.last==0x41200000u&&ops.clock_calls==2u);
  check(TryBuildOriginalContextAction(0x82463810u,f,ops)&&ops.clock_calls==3u&&!ops.ReadByte(a+12u));
  ops.Word(0x5000u+524u,0x5555u);ops.Word(0x5400u+452u,0x7777u);check(TryBuildOriginalContextAction(0x821267b0u,f,ops)&&ops.carry_calls==2u);
  ops.Word(o,0x5000u);ops.Word(0x5000u+580u,0x8888u);ops.Word(0x5400u+576u,0xaaa2u);ops.Word(0x410cu,0xdeadbeefu);
  check(TryBuildOriginalContextBossRange(0x8214aaf0u,f,ops)&&ops.boss_calls==3u&&ops.ReadWord(0x410cu)==0x01adbeefu);
  ops.Word(f+4u,a);ops.F(o+1420u,1.f);const auto reads=ops.reads;check(TryBuildOriginalContextBossRange(0x824858e8u,f,ops)&&ops.reads==reads+4u&&!ops.ReadByte(a+12u));
  ops.F(o+1420u,0.f);ops.F(o+64u,1.f);ops.F(o+1416u,0.f);check(TryBuildOriginalContextBossRange(0x82161ea0u,f,ops)&&ops.ReadByte(a+12u)==1u);
  ops.F(o+756u,0.f);ops.F(o+760u,0.f);ops.F(o+764u,0.f);check(TryBuildOriginalContextBossRange(0x8249afa8u,f,ops)&&!ops.ReadByte(a+12u));
  Base restricted;for(U method:{0x8212ef60u,0x82145090u,0x82146110u,0x821267b0u})check(!TryBuildOriginalContextAction(method,0u,restricted));
  check(!TryBuildOriginalContextBossRange(0x8214aaf0u,0u,restricted)&&!restricted.reads&&!restricted.writes);
}
