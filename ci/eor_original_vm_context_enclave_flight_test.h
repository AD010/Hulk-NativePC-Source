#pragma once
#include "eor_original_vm_context_enclave_flight.h"
#include "eor_original_vm_context_vapor_builders.h"
#include <cstdlib>
#include <map>

inline void TestOriginalVmContextEnclaveFlight(){
  using U=std::uint32_t;using namespace hulk::eor::source_fields;
  struct Ops{
    std::map<U,U> bytes,refs,live;U next=0x10000u,created=0,attached=0,played=0,properties=0,physics=0,inserted=0,reads=0,reserved=0,released=0;
    bool available=true;
    static void Check(bool b){if(!b)std::abort();}
    U ReadByte(U a){++reads;return bytes[a];}
    U ReadWord(U a){U v=0;for(U i=0;i<4u;++i)v=(v<<8)|ReadByte(a+i);return v;}
    void WriteByte(U a,U v){bytes[a]=v&255u;}
    void WriteWord(U a,U v){for(U i=0;i<4u;++i)WriteByte(a+i,v>>(24u-8u*i));}
    U AllocateVmValue(U n,U b){Check((n==224u&&b==12u)||(n==12u&&b==12u)||(n==16u&&b==16u));const auto p=next;next+=256u;live[p]=n;return p;}
    void ReleaseVmValue(U p,U n,U b){Check(live.at(p)==n&&((n==224u&&b==12u)||n==b));live.erase(p);}
    void SetOwnerReference(U a,U v){ResetOwnerReference(a);if(v)refs[a]=v;WriteWord(a,v);}
    void ResetOwnerReference(U a){if(ReadWord(a))Check(refs.at(a)==ReadWord(a));refs.erase(a);WriteWord(a,0u);}
    U CreateOriginalEffect(U r){Check(r==0x7200u&&ReadWord(r)==0x1234u&&ReadWord(r+32u)==0x2000u&&ReadWord(r+36u)==0x51ba7cb9u);++created;return 0x8000u;}
    void AttachOriginalEffect(U h,U r){Check(h==0x7100u&&r==0x7200u&&ReadWord(h+4u)==0x8000u);++attached;WriteWord(h+8u,0x12345678u);}
    U FindOriginalTeleportSound(U a,U b){Check(a==0x42u&&!b);return 0x9000u;}
    void PlayOriginalTeleportSound(U a,U b,U c){Check(a==0x9000u&&b==0x2000u&&c==0xffffffffu);++played;}
    void CommitOriginalTeleportSound(U a){Check(a==0x9000u);}
    void CallOriginalFlightSoundProperty(U a,U b){Check(a==0x9000u&&b==0x82038394u);++properties;}
    void CallOriginalFlightState(U f,U p,U v){Check(p==0x5000u&&(f==0x1111u||f==0x2222u)&&v==(ReadByte(0x120cu)?0u:1u));++physics;}
    void SetOriginalLinkedObjectFlags(U,U,U){std::abort();}
    U CallOriginalAttachmentVirtual(U f,U p,U a){Check(p==0x2000u&&live.at(a)==224u&&(f==0x3333u||f==0x4444u));return f==0x3333u?1u:0u;}
    U CallOriginalAttachmentQuery(U,U){std::abort();}
    void CallOriginalAttachmentReady(U,U){std::abort();}
    U InsertRegistryEntry(U t,U k,U v,U allow){Check(k==0x99u&&v==k&&!allow&&live.at(t-208u)==224u&&!ReadWord(t+4u));++inserted;return 1u;}
    std::optional<OriginalEffectScratch> AcquireOriginalEffectScratch(){if(!available)return std::nullopt;++reserved;return OriginalEffectScratch{0x7000u,0x7100u,0x7200u};}
    void ReleaseOriginalEffectScratch(OriginalEffectScratch s){Check(s.result==0x7000u&&s.temp==0x7100u&&s.request==0x7200u);++released;}
  } o;
  const auto check=Ops::Check;
  constexpr U owner=0x2000u,frame=0x1000u,slot=owner+1452u,manager=0xa000u;
  o.WriteWord(frame,0x1100u);o.WriteWord(frame+12u,owner);o.WriteWord(0x1100u,0x1200u);
  o.WriteWord(owner,0x6000u);o.WriteWord(owner+12u,0x99u);o.WriteWord(0x6000u+236u,0x3333u);o.WriteWord(0x6000u+216u,0x4444u);
  o.WriteWord(owner+324u,0x4000u);o.WriteWord(0x5000u,0x5100u);o.WriteWord(0x5144u,0x1111u);o.WriteWord(0x513cu,0x2222u);
  o.WriteWord(owner+1360u,0x3000u);o.WriteWord(0x301cu,0x3101u);o.WriteWord(0x3114u,0x42u);
  o.WriteWord(owner+1368u,0x3400u);o.WriteWord(0x341cu,0x3501u);o.WriteWord(0x3504u,0x1234u);
  o.WriteWord(0x82e67fb8u,0x6000u);o.WriteWord(0x602cu,0x6100u);o.WriteWord(0x6114u,0x55u);o.WriteWord(0x6118u,0x9000u);o.WriteWord(0x9000u,0x55u);
  o.WriteWord(0x82e5aa94u,manager);o.WriteWord(0x82000428u,0x3f800000u);o.WriteWord(0x82e310a0u,0x3f800000u);
  o.WriteWord(0x82019340u+412u,0x821228b0u);o.WriteWord(0x82019340u+416u,0x8215b630u);o.WriteWord(0x82019340u+432u,0x82130840u);
  constexpr char name[]="EPushoverAttachment";
  for(U i=0;i<sizeof name;++i)o.WriteByte(0x8201954cu+i,static_cast<U>(name[i]));
  for(U i=0;i<256u;++i){U crc=i;for(U j=0;j<8u;++j)crc=(crc>>1u)^((crc&1u)?0xedb88320u:0u);o.WriteWord(0x82e30c68u+4u*i,crc);}
  o.WriteWord(0x80ccu,0x3f000000u);o.WriteWord(0x80e0u,0x8200u);
  for(U cycle=0;cycle<4u;++cycle){
    o.WriteWord(owner+332u,cycle&1u?0u:0x5000u);o.WriteByte(0x120cu,0x80u);
    for(U i=0;i<2u;++i)check(TryBuildOriginalContextEnclaveFlight<OriginalEffectScratch>(i?0x8215a800u:0x82430b30u,frame,o));
    const auto p=o.ReadWord(owner+1552u);
    check(o.ReadByte(owner+1510u)==1u&&o.ReadWord(owner+1444u)==0x55u&&o.ReadWord(slot)==0x8000u&&o.live.size()==1u&&o.live.at(p)==224u);
    check(o.ReadWord(p)==0x82019340u&&o.ReadWord(p+16u)==544u&&o.ReadWord(p+184u)==0x40000000u&&o.ReadWord(p+176u)==owner&&o.ReadWord(p+192u)==owner&&o.ReadWord(p+160u)==owner);
    check(o.refs.size()==4u&&o.ReadWord(0x82e67b50u)==cycle+1u&&o.created==cycle+1u&&o.attached==cycle+1u&&o.played==cycle+1u&&o.inserted==cycle+1u);
    o.WriteByte(0x120cu,0u);check(TryBuildOriginalContextEnclaveFlight<OriginalEffectScratch>(0x8215a800u,frame,o));
    check(!o.ReadByte(owner+1510u)&&!o.ReadWord(owner+1444u)&&!o.ReadWord(slot)&&!o.ReadWord(owner+1552u)&&o.ReadByte(p+196u)==1u&&o.properties==cycle+1u);
    check(o.refs.size()==3u&&o.live.size()==3u&&o.live.at(p)==224u);
    const auto n=o.ReadWord(manager+4u),cmd=o.ReadWord(n);check(o.ReadWord(cmd+4u)==0x12345678u&&o.ReadByte(cmd+12u)==1u);
    RemoveOriginalScriptFrame(manager+4u,n,o);o.ReleaseVmValue(cmd,16u,16u);
    // Explicit stand-in destruction, not the original attachment consumer.
    for(U i:{160u,176u,192u})o.ResetOwnerReference(p+i);
    o.ReleaseVmValue(p,224u,12u);check(o.refs.empty()&&o.live.empty());
  }
  check(o.physics==12u&&o.reserved==12u&&o.released==12u);
  o.available=false;const auto before=o.reads;check(!TryBuildOriginalContextEnclaveFlight<OriginalEffectScratch>(0x8215a800u,frame,o)&&!TryBuildOriginalContextEnclaveFlight<OriginalEffectScratch>(0x82430b94u,frame,o)&&o.reads==before);
  struct Missing{U ReadWord(U){std::abort();}}missing;check(!TryBuildOriginalContextEnclaveFlight<OriginalEffectScratch>(0x82430b30u,frame,missing));
}
