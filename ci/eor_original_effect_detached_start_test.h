#pragma once
#include "eor_original_effect_detached_start.h"
#include <cstdlib>
#include <map>

inline void TestOriginalEffectDetachedStart(){
  using U=std::uint32_t;using namespace hulk::eor::source_fields;
  struct Ops{
    std::map<U,U> bytes,live;U next=0x10000u,created=0u,instance=0u;
    static void Check(bool b){if(!b)std::abort();}
    U ReadByte(U a){return bytes[a];}
    U ReadHalf(U a){return (ReadByte(a)<<8)|ReadByte(a+1u);}
    U ReadWord(U a){U v=0;for(U i=0;i<4u;++i)v=(v<<8)|ReadByte(a+i);return v;}
    void WriteByte(U a,U v){bytes[a]=v&255u;}
    void WriteWord(U a,U v){for(U i=0;i<4u;++i)WriteByte(a+i,v>>(24u-8u*i));}
    U AllocateVmValue(U n,U b){Check((n==76u&&b==23u)||(n==12u&&b==12u));const auto p=next;next+=128u;live[p]=n;return p;}
    void ReleaseVmValue(U p,U n,U b){Check(live.at(p)==n&&((n==76u&&b==23u)||(n==12u&&b==12u)));live.erase(p);}
    U CreateOriginalEffect(U r){Check(r==0x4000u&&ReadWord(r));++created;return instance;}
    U CallEffectOwnerWord(U,U){std::abort();}
    U CallEffectDecodeWord(U f,U p){Check(f==0x1111u&&p==0x6000u);return 0x6500u;}
    U CallEffectMemberWord(U,U,U){std::abort();}
  } o;
  const auto check=Ops::Check;
  constexpr U req=0x4000u,manager=0x5000u,producer=0x82e52e7cu,consumer=0x82e52e78u,sequence=0x82e52e68u;
  o.WriteWord(producer,0x1234u);o.WriteWord(consumer,0x5678u);o.WriteWord(sequence,0xffffffffu);
  o.WriteWord(0x82000428u,0x3f800000u);
  check(!StartOriginalDetachedEffect(req,o)&&!o.created&&o.live.empty());
  for(U i=0;i<48u;i+=4u)o.WriteWord(req+i,0x3f800000u+i);
  o.WriteWord(req+32u,0u);o.WriteByte(req+48u,1u);o.WriteByte(req+49u,2u);o.WriteByte(req+50u,3u);
  check(!StartOriginalDetachedEffect(req,o)&&o.created==1u&&o.live.empty());
  o.instance=0x7000u;check(StartOriginalDetachedEffect(req,o)&&o.created==2u&&o.live.empty());
  o.WriteWord(0x82e5aa94u,manager);
  for(U i=0;i<2u;++i)check(StartOriginalDetachedEffect(req,o));
  const auto tail=o.ReadWord(manager+4u),head=o.ReadWord(tail+4u);
  check(head!=tail&&o.ReadWord(head+4u)==tail&&o.ReadWord(tail+8u)==head&&o.live.size()==4u);
  o.WriteWord(0x82e680c0u,0x6000u);o.WriteWord(0x6000u,0x6100u);o.WriteWord(0x6140u,0x1111u);
  ExecuteOriginalDetachedEffect(o.ReadWord(head),req,o);check(o.created==4u);
  o.WriteByte(0x82e52e6cu,1u);
  for(U n:{head,tail}){
    const auto p=o.ReadWord(n);
    check(o.ReadWord(p)==0x820173c0u&&!o.ReadWord(p+4u)&&!o.ReadWord(p+8u));
    for(U i=0;i<51u;++i)check(o.ReadByte(p+12u+i)==o.ReadByte(req+i));
    check(o.ReadWord(p+64u)==0xffffffffu&&o.ReadWord(p+68u)==0xffffffffu&&!o.ReadWord(p+72u));
    // Decode into the original request scratch, after the command copy
    // checks. Restore the member value before checking the second copy.
    const auto member=o.ReadWord(req+4u);
    ExecuteOriginalDetachedEffect(p,req,o);check(o.ReadWord(req+4u)==0x6500u&&o.live.size()==(n==head?4u:2u));
    o.WriteWord(req+4u,member);
    RemoveOriginalScriptFrame(manager+4u,n,o);o.ReleaseVmValue(p,76u,23u);
  }
  check(o.live.empty()&&!o.ReadWord(manager+4u)&&o.created==6u);
  check(o.ReadWord(producer)==0x1234u&&o.ReadWord(consumer)==0x5678u&&o.ReadWord(sequence)==0xffffffffu);
}
