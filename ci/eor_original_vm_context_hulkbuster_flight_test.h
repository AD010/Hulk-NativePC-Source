#pragma once
#include "eor_original_vm_context_flight_builders.h"
#include "eor_original_vm_context_vapor_builders.h"
#include <array>
#include <cstdlib>
#include <map>

inline void TestOriginalVmContextHulkBusterFlight(){
  using U=std::uint32_t;using namespace hulk::eor::source_fields;
  struct Ops{
    std::map<U,U> bytes,refs,live;U next=0x10000u,physics=0u,starts=0u,stops=0u,creates=0u,attaches=0u;
    static void Check(bool b){if(!b)std::abort();}
    U ReadByte(U a){return bytes[a];}
    U ReadWord(U a){U v=0;for(U i=0;i<4u;++i)v=(v<<8)|ReadByte(a+i);return v;}
    void WriteByte(U a,U v){bytes[a]=v&255u;}
    void WriteWord(U a,U v){for(U i=0;i<4u;++i)WriteByte(a+i,v>>(24u-8u*i));}
    U AllocateVmValue(U n,U b){Check(n==b&&(n==12u||n==16u));const auto p=next;next+=64u;live[p]=n;return p;}
    void ReleaseVmValue(U p,U n,U b){Check(n==b&&live.at(p)==n);live.erase(p);}
    void ResetOwnerReference(U a){const auto v=ReadWord(a);if(v)Check(refs.at(a)==v);refs.erase(a);WriteWord(a,0u);}
    void SetOwnerReference(U a,U v){ResetOwnerReference(a);if(v)refs[a]=v;WriteWord(a,v);}
    U CreateOriginalEffect(U r){Check(r==0x7200u&&ReadWord(r)==0x1234u&&ReadWord(r+32u)==0x2000u&&!ReadByte(r+48u)&&ReadByte(r+49u)==1u&&!ReadByte(r+50u));const auto i=creates++%3u;Check(ReadWord(r+36u)==0xabc0u+i);return 0x8000u+0x200u*i;}
    void AttachOriginalEffect(U h,U r){const auto i=attaches++%3u;Check(h==0x7100u&&r==0x7200u&&ReadWord(h+4u)==0x8000u+0x200u*i);WriteWord(h+8u,0x12345678u+i);}
    U FindOriginalTeleportSound(U id,U flag){Check(id==0x42u&&!flag);return 0x9000u;}
    void PlayOriginalTeleportSound(U p,U owner,U flag){Check(p==0x9000u&&owner==0x2000u&&flag==0xffffffffu);++starts;}
    void CommitOriginalTeleportSound(U p){Check(p==0x9000u);}
    void StopOriginalFlightSoundResource(U p){Check(p==0x9000u);++stops;}
    void CallOriginalFlightState(U f,U p,U v){Check(p==0x5000u&&(f==0x1111u||f==0x2222u)&&v==(ReadByte(0x120cu)?0u:1u));++physics;}
    std::optional<OriginalEffectScratch> AcquireOriginalEffectScratch(){return OriginalEffectScratch{0x7000u,0x7100u,0x7200u};}
    void ReleaseOriginalEffectScratch(OriginalEffectScratch s){Check(!ReadWord(s.result+4u)&&!ReadWord(s.temp+4u));}
  } o;
  const auto check=Ops::Check;
  constexpr U owner=0x2000u,frame=0x1000u,manager=0xa000u;
  o.WriteWord(frame,0x1100u);o.WriteWord(frame+12u,owner);o.WriteWord(0x1100u,0x1200u);
  o.WriteWord(owner+324u,0x4000u);o.WriteWord(owner+332u,0x5000u);o.WriteWord(0x5000u,0x5100u);o.WriteWord(0x5144u,0x1111u);o.WriteWord(0x513cu,0x2222u);
  o.WriteWord(owner+1424u,0x3000u);o.WriteWord(0x301cu,0x3101u);o.WriteWord(owner+1472u,0x1234u);
  o.WriteWord(owner+1512u,0x42u);o.WriteWord(owner+1568u,0x41200000u);o.WriteWord(owner+1572u,0x40a00000u);
  o.WriteWord(0x82e67fb8u,0x6000u);o.WriteWord(0x602cu,0x6100u);o.WriteWord(0x6114u,0x55u);o.WriteWord(0x6118u,0x9000u);o.WriteWord(0x9000u,0x55u);
  o.WriteWord(0x82e5aa94u,manager);o.WriteWord(0x82000428u,0x3f800000u);o.WriteWord(0x82e310a0u,0x3f800000u);
  for(U i=0;i<3u;++i){o.WriteWord(0x3100u+84u+4u*i,0xabc0u+i);o.WriteWord(0x80ccu+0x200u*i,0x3f000000u+i);o.WriteWord(0x80e0u+0x200u*i,0xb000u);}
  const auto toggle=[&](bool on){o.WriteByte(0x120cu,on?255u:0u);check(TryBuildOriginalContextFlight<OriginalEffectScratch>(on?0x8244b948u:0x8214f8f0u,frame,o));check(o.ReadWord(owner+984u)==(on?0x41200000u:0x40a00000u)&&o.ReadByte(0x408au)==(on?0u:1u));};
  o.WriteWord(0x3160u,0x80000000u);toggle(true);toggle(false);
  check(o.physics==2u&&!o.creates&&!o.starts&&!o.stops&&!o.ReadByte(owner+1464u));o.WriteWord(0x3160u,0u);
  for(U cycle=0;cycle<4u;++cycle){
    toggle(true);toggle(true);check(o.ReadByte(owner+1464u)==1u&&o.ReadWord(owner+1516u)==0x55u);
    check(o.refs.size()==3u&&o.starts==cycle+1u&&o.creates==3u*(cycle+1u)&&o.attaches==o.creates);
    for(U i=0;i<3u;++i){const auto slot=owner+1480u+12u*i;check(o.refs.at(slot)==0x8000u+0x200u*i&&o.ReadWord(slot+4u)==0x12345678u+i);}
    toggle(false);check(!o.ReadByte(owner+1464u)&&!o.ReadWord(owner+1516u)&&o.refs.empty()&&o.stops==cycle+1u&&o.live.size()==6u);
    for(U i=0;i<3u;++i){
      check(!o.ReadWord(owner+1480u+12u*i)&&o.ReadWord(0x80d0u+0x200u*i)==0x3f000000u+i);
      const auto n=o.ReadWord(manager+4u),p=o.ReadWord(n);
      check(o.ReadWord(p+4u)==0x12345678u+i&&o.ReadByte(p+12u)==1u);
      RemoveOriginalScriptFrame(manager+4u,n,o);o.ReleaseVmValue(p,16u,16u);
    }
    check(o.live.empty()&&!o.ReadWord(manager+4u));
  }
  check(o.physics==26u);
}
