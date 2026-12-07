#pragma once
#include "eor_original_vm_context_state_builders.h"
#include <array>
#include <cstdlib>
#include <vector>

inline void TestOriginalVmContextStateBuilders(){
  using U=std::uint32_t;using namespace hulk::eor::source_fields;
  struct Base{
    std::array<unsigned char,0x8000> m{};
    unsigned accesses=0;
    U ReadByte(U a){++accesses;return m.at(a);}
    U ReadWord(U a){U v=0;for(U i=0;i<4;++i)v=(v<<8u)|ReadByte(a+i);return v;}
    void WriteByte(U a,U v){++accesses;m.at(a)=static_cast<unsigned char>(v);}
    void WriteWord(U a,U v){for(U i=0;i<4;++i)WriteByte(a+i,v>>((3u-i)*8u));}
  };
  struct Full:Base{
    U metadata=0x82e4de64u,stat=0xffffffffu,mode=2u,slot_result=0x102u;
    bool mutate=false;
    std::vector<U> calls;
    U CallContextMetadata(U f,U p){if(f!=0x1208u||p!=0x2000u)std::abort();calls.push_back(f);if(mutate)WriteWord(0x1004u,0x4100u);return metadata;}
    U CallContextStatWord(U f,U p){if(p!=0x2390u||(f!=0x1210u&&f!=0x1218u&&f!=0x121cu))std::abort();calls.push_back(f);if(mutate)WriteWord(0x1004u,0x4200u);return stat;}
    U CallContextAttackWord(U f,U p){calls.push_back(f);if(f==0x1234u&&p==0x2000u)return mode?0x3000u:0u;if(f==0x1238u&&p==0x3000u)return mode==1u?0u:0x3100u;std::abort();}
    U CallContextMeleeSlot(U f,U p,U a){if(f!=0x123cu||p!=0x3100u||a!=0xabcdef01u)std::abort();calls.push_back(f);if(mutate)WriteWord(0x1004u,0x4200u);return slot_result;}
  };
  const auto check=[](bool b){if(!b)std::abort();};
  constexpr U f=0x1000u,o=0x2000u,a=0x4000u;
  constexpr U direct[]={0x821831b0u,0x82130e50u,0x8218d080u,0x8211ced0u,0x821655f0u,0x82115ef0u,0x8216a430u,0x821314d0u,0x8218bab0u,0x8215b210u,0x8215ae60u,0x82166ae0u};
  Base legacy;
  for(U method:direct)check(!TryBuildOriginalContextState(method,0u,legacy)&&legacy.accesses==0u);
  for(U method:{0x82189870u,0x82158580u,0x8216fba0u,0x821732c0u,0x8216d690u,0x8216c240u,0xffffffffu})check(!TryBuildOriginalContextState(method,0u,legacy)&&legacy.accesses==0u);
  Full s;
  s.WriteWord(f+4u,a);s.WriteWord(f+12u,o);s.WriteWord(o,0x5000u);s.WriteWord(o+912u,0x5200u);s.WriteWord(0x5008u,0x1208u);s.WriteWord(0x5210u,0x1210u);s.WriteWord(0x5218u,0x1218u);s.WriteWord(0x521cu,0x121cu);
  s.WriteWord(0x5198u,0x1234u);s.WriteWord(0x3000u,0x5300u);s.WriteWord(0x5360u,0x1238u);s.WriteWord(0x3100u,0x5400u);s.WriteWord(0x5420u,0x123cu);s.WriteWord(o+12u,0xabcdef01u);
  const auto run=[&](U method){s.calls.clear();s.WriteWord(f+4u,a);check(TryBuildOriginalContextState(method,f,s));};
  s.mutate=true;
  for(unsigned i=0;i<12;++i){s.stat=0xffffffffu-i;run(direct[i]);check(s.ReadWord(a+12u)==s.stat&&s.calls==std::vector<U>{i<8u?0x1210u:0x1218u});}
  s.metadata=0x5700u;s.WriteWord(0x5718u,0x82e4de64u);
  for(U special:{0u,1u,255u}){
    s.WriteByte(o+988u,special);run(0x82189870u);check(s.ReadWord(0x410cu)==s.stat&&s.calls==std::vector<U>{0x1208u,special?0x121cu:0x1218u});
    run(0x82158580u);check(s.calls==(special?std::vector<U>{0x1208u}:std::vector<U>{0x1208u,0x1218u}));check(s.ReadWord(special?0x410cu:0x420cu)==(special?100u:s.stat));
  }
  s.metadata=0x82e5f1ccu;s.WriteWord(o+1760u,0xffffffffu);run(0x8216fba0u);check(s.ReadByte(0x410cu)==1u);
  s.metadata=0x5700u;s.WriteWord(0x5718u,0x82e5f1ccu);run(0x8216fba0u);check(s.ReadByte(0x410cu)==0u);
  s.WriteByte(o+1468u,0u);
  for(U mode=0;mode<3;++mode){s.mode=mode;for(U method:{0x821732c0u,0x8216d690u,0x8216c240u}){run(method);check(s.ReadByte((method!=0x821732c0u&&mode==2u?0x4200u:a)+12u)==(mode==2u?2u:1u));check(s.calls.size()==(mode==0u?1u:mode==1u?3u:6u));}}
  s.WriteByte(o+1468u,255u);run(0x8216c240u);check(!s.ReadByte(a+12u)&&s.calls.empty());
  s.WriteWord(f+12u,0u);for(U method:{0x8216d690u,0x8216c240u}){run(method);check(s.ReadByte(a+12u)==1u&&s.calls.empty());}s.WriteWord(f+12u,o);
  // Configured source table: direct tagged address and indirect pointer.
  for(U indirect=0;indirect<2;++indirect){
    s.WriteWord(0x561cu,indirect?0x5800u:0x6001u);s.WriteWord(0x5800u,0x6000u);
    s.WriteWord(o+1380u,0x5600u);s.WriteWord(o+1384u,4u);s.WriteWord(0x6024u,0x3f800000u);
    for(U v:{0x3f7fffffu,0x3f800000u,0x3f800001u}){s.WriteWord(o+1408u,v);run(0x82164d60u);check(s.ReadByte(a+12u)==(v>0x3f800000u));}
    s.WriteWord(o+1376u,0x5600u);s.WriteWord(o+1380u,0u);s.WriteWord(0x6028u,0x3f800000u);s.WriteWord(0x602cu,0x3f800000u);
    s.WriteWord(o+1440u,0x5600u);s.WriteWord(o+1444u,0u);s.WriteWord(0x6074u,0x3f800000u);s.WriteWord(0x6060u,0x3f800000u);
    for(U b=0;b<4;++b){s.WriteWord(o+1404u,b&1u?0x40000000u:0u);s.WriteWord(o+1516u,b&2u?0x40000000u:0u);run(0x8212f930u);check(s.ReadByte(a+12u)==(b==3u));s.WriteWord(o+1524u,b&1u?0x40000000u:0u);run(0x8215ca10u);check(s.ReadByte(a+12u)==(b!=0u));}
    s.WriteWord(0x6068u,0x3f800000u);s.WriteWord(o+1528u,0x40000000u);
    for(U flag:{0u,1u,0xffffffffu}){s.WriteWord(0x6064u,flag);run(0x82144430u);check(s.ReadByte(a+12u)==(flag!=0u));run(0x82187080u);check(s.ReadByte(a+12u)==(flag!=0u));}
    for(U x:{0u,1u,0x7fffffffu,0x80000000u,0xffffffffu})for(U y:{0u,1u,0x7fffffffu,0x80000000u,0xffffffffu}){s.WriteWord(o+1444u,x);s.WriteWord(o+1448u,y);run(0x82118cc0u);check(s.ReadByte(a+12u)==((x^0x80000000u)>=(y^0x80000000u)));}
  }
  const auto before=s.accesses;check(!TryBuildOriginalContextState(0xffffffffu,0u,s)&&s.accesses==before);
}
