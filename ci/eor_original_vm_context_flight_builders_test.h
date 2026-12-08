#pragma once
#include "eor_original_vm_context_flight_builders.h"
#include "eor_original_vm_context_vapor_builders.h"
#include <cstdlib>
#include <map>

inline void TestOriginalVmContextEnclaveLeaderFlight(){
  using U=std::uint32_t;using namespace hulk::eor::source_fields;
  struct Ops{
    std::map<U,U> bytes,refs,live;U next=0x10000u,physics=0u,starts=0u,stops=0u,creates=0u,attaches=0u,reads=0u,acquired=0u,released=0u;
    bool available=true;
    static void Check(bool b){if(!b)std::abort();}
    U ReadByte(U a){++reads;return bytes[a];}
    U ReadWord(U a){U v=0;for(U i=0;i<4u;++i)v=(v<<8)|ReadByte(a+i);return v;}
    void WriteByte(U a,U v){bytes[a]=v&255u;}
    void WriteWord(U a,U v){for(U i=0;i<4u;++i)WriteByte(a+i,v>>(24u-8u*i));}
    U AllocateVmValue(U n,U b){Check(n==b&&(n==12u||n==16u));const auto p=next;next+=64u;live[p]=n;return p;}
    void ReleaseVmValue(U p,U n,U b){Check(n==b&&live.at(p)==n);live.erase(p);}
    void ResetOwnerReference(U a){const auto v=ReadWord(a);if(v)Check(refs.at(a)==v);refs.erase(a);WriteWord(a,0u);}
    void SetOwnerReference(U a,U v){ResetOwnerReference(a);if(v)refs[a]=v;WriteWord(a,v);}
    U CreateOriginalEffect(U r){Check(r==0x7200u&&ReadWord(r)==0x1234u&&ReadWord(r+32u)==0x2000u&&ReadWord(r+36u)==0x6f1e6b16u&&!ReadByte(r+48u)&&ReadByte(r+49u)==1u&&!ReadByte(r+50u));++creates;return 0x8000u;}
    void AttachOriginalEffect(U h,U r){Check(h==0x7100u&&r==0x7200u&&ReadWord(h+4u)==0x8000u);WriteWord(h+8u,0x12345678u);++attaches;}
    U FindOriginalTeleportSound(U id,U flag){Check(id==0x42u&&!flag);return 0x9000u;}
    void PlayOriginalTeleportSound(U p,U owner,U flag){Check(p==0x9000u&&owner==0x2000u&&flag==0xffffffffu);++starts;}
    void CommitOriginalTeleportSound(U p){Check(p==0x9000u);}
    void StopOriginalFlightSoundResource(U p){Check(p==0x9000u);++stops;}
    void CallOriginalFlightState(U f,U p,U v){Check(p==0x5000u&&(f==0x1111u||f==0x2222u)&&v==(ReadByte(0x120cu)?0u:1u));Check(f==(physics%2u?0x2222u:0x1111u));++physics;}
    std::optional<OriginalEffectScratch> AcquireOriginalEffectScratch(){if(!available)return std::nullopt;++acquired;return OriginalEffectScratch{0x7000u,0x7100u,0x7200u};}
    void ReleaseOriginalEffectScratch(OriginalEffectScratch s){Check(s.result==0x7000u&&s.temp==0x7100u&&!ReadWord(s.result+4u)&&!ReadWord(s.temp+4u));++released;}
  } o;
  const auto check=Ops::Check;
  constexpr U owner=0x2000u,slot=owner+1560u,frame=0x1000u,manager=0xa000u;
  o.WriteWord(frame,0x1100u);o.WriteWord(frame+12u,owner);o.WriteWord(0x1100u,0x1200u);
  o.WriteWord(owner+324u,0x4000u);o.WriteWord(owner+332u,0x5000u);o.WriteWord(0x5000u,0x5100u);o.WriteWord(0x5144u,0x1111u);o.WriteWord(0x513cu,0x2222u);
  o.WriteWord(owner+1424u,0x3000u);o.WriteWord(0x301cu,0x3101u);o.WriteWord(0x3104u,0x42u);
  o.WriteWord(owner+1432u,0x3400u);o.WriteWord(0x341cu,0x3501u);o.WriteWord(0x3504u,0x1234u);
  o.WriteWord(0x82e67fb8u,0x6000u);o.WriteWord(0x602cu,0x6100u);o.WriteWord(0x6114u,0x55u);o.WriteWord(0x6118u,0x9000u);o.WriteWord(0x9000u,0x55u);
  o.WriteWord(0x82e5aa94u,manager);o.WriteWord(0x82000428u,0x3f800000u);o.WriteWord(0x82e310a0u,0x3f800000u);
  o.WriteWord(0x80ccu,0x3f000000u);o.WriteWord(0x80e0u,0x8200u);
  for(U cycle=0;cycle<4u;++cycle){
    o.WriteByte(0x120cu,0x80u);
    for(U i=0;i<2u;++i)check(TryBuildOriginalContextFlight<OriginalEffectScratch>(i?0x82173c00u:0x8242b3e0u,frame,o));
    check(o.ReadByte(owner+1581u)==1u&&!o.ReadByte(0x408au)&&o.ReadWord(owner+1552u)==0x55u&&o.ReadWord(slot)==0x8000u&&o.ReadWord(slot+4u)==0x12345678u);
    check(o.refs.size()==1u&&o.refs.at(slot)==0x8000u&&o.starts==cycle+1u&&o.creates==cycle+1u&&o.attaches==cycle+1u);
    o.WriteByte(0x120cu,0u);check(TryBuildOriginalContextFlight<OriginalEffectScratch>(0x82173c00u,frame,o));
    check(!o.ReadByte(owner+1581u)&&o.ReadByte(0x408au)==1u&&!o.ReadWord(owner+1552u)&&!o.ReadWord(slot)&&o.refs.empty());
    check(o.ReadWord(0x80d0u)==0x3f000000u&&(o.ReadByte(0x80c0u)&36u)==36u&&o.stops==cycle+1u);
    const auto n=o.ReadWord(manager+4u),p=o.ReadWord(n);check(o.live.size()==2u&&o.ReadWord(p+4u)==0x12345678u&&o.ReadByte(p+12u)==1u);
    RemoveOriginalScriptFrame(manager+4u,n,o);o.ReleaseVmValue(p,16u,16u);check(o.live.empty());
  }
  check(o.physics==24u&&o.acquired==12u&&o.released==12u);
  o.available=false;const auto before=o.reads;
  check(!TryBuildOriginalContextFlight<OriginalEffectScratch>(0x8242b3e0u,frame,o)&&!TryBuildOriginalContextFlight<OriginalEffectScratch>(0x8242b444u,frame,o)&&o.reads==before);
  struct Missing{U ReadWord(U){std::abort();}}missing;
  check(!TryBuildOriginalContextFlight<OriginalEffectScratch>(0x8242b3e0u,frame,missing));
}
