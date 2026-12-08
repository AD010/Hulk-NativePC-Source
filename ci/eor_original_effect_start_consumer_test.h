#pragma once
#include "eor_original_effect_start_consumer.h"
#include <cstdlib>
#include <map>

inline void TestOriginalEffectStartConsumer(){
  using U=std::uint32_t;using namespace hulk::eor::source_fields;
  struct Ops{
    std::map<U,U> bytes,live,refs;U next=0x10000u,effect=0u,owner=0u,queries=0u,created=0u;
    static void Check(bool b){if(!b)std::abort();}
    U ReadByte(U a){return bytes[a];}
    U ReadHalf(U a){return (ReadByte(a)<<8)|ReadByte(a+1u);}
    U ReadWord(U a){return (ReadHalf(a)<<16)|ReadHalf(a+2u);}
    void WriteByte(U a,U v){bytes[a]=v&255u;}
    void WriteWord(U a,U v){for(U i=0;i<4u;++i)WriteByte(a+i,v>>(24u-8u*i));}
    U AllocateVmValue(U n,U b){Check(n==b&&(n==12u||n==40u));const auto p=next;next+=64u;live[p]=n;return p;}
    void ReleaseVmValue(U p,U n,U b){Check(n==b&&live.at(p)==n&&!refs.contains(p+4u));live.erase(p);for(U i=0;i<n;++i)bytes.erase(p+i);}
    void SetOwnerReference(U a,U v){Check(live.at(a-4u)==40u);if(ReadWord(a))Check(refs.at(a)==ReadWord(a));refs.erase(a);if(v)refs[a]=v;WriteWord(a,v);}
    void ResetOwnerReference(U a){SetOwnerReference(a,0u);}
    U CallEffectDecodeWord(U f,U p){Check(f==0x1111u&&p==0x5000u);return 0x5500u;}
    U CallEffectMemberWord(U f,U p,U g){Check(f==0x2222u&&p==0x8000u&&g==13u);++queries;return owner;}
    U CreateOriginalEffect(U a){Check(a==0x4000u&&ReadWord(a+4u)==0x5500u&&ReadWord(a+32u)==owner&&ReadByte(a+51u)==0xabu);++created;return effect;}
    void CallEffectControlVirtual(U,U){std::abort();}
  } o;
  const auto check=Ops::Check;
  constexpr U cmd=0x3000u,req=0x4000u,list=0x82e52e78u,gate=0x82e52e6cu;
  o.WriteWord(0x82e680c0u,0x5000u);o.WriteWord(0x5000u,0x5100u);o.WriteWord(0x5140u,0x1111u);
  o.WriteWord(0x82e5aa94u,0x6000u);o.WriteWord(0x6030u,0x6100u);o.WriteWord(0x610cu,1u);
  o.WriteWord(0x6108u,0x6201u);o.WriteWord(0x6200u,0x8000u);o.WriteWord(0x8004u,42u);o.WriteWord(0x8000u,0x9000u);o.WriteWord(0x9008u,0x2222u);
  o.WriteWord(0x82000428u,0x3f800000u);o.WriteWord(cmd+4u,7u);o.WriteWord(cmd+64u,13u);o.WriteWord(cmd+68u,42u);o.WriteByte(cmd+73u,4u);o.WriteByte(req+51u,0xabu);
  for(U i=0;i<48u;i+=4u)o.WriteWord(cmd+12u+i,0x3f800000u+i);
  ExecuteOriginalEffectStart(cmd,req,o);check(o.live.empty()&&!o.created);
  o.WriteByte(gate,1u);o.effect=0x7000u;o.owner=0x6500u;
  ExecuteOriginalEffectStart(cmd,req,o);const auto a=FindOriginalEffectConsumer(7u,o);
  check(a&&o.live.size()==2u&&o.refs.at(a+4u)==o.effect&&o.ReadWord(a+12u)==o.ReadWord(cmd+20u)&&o.ReadWord(a+36u)==0x3f800000u);
  o.WriteWord(0x6108u,0x6300u);o.WriteWord(0x6300u,0x6200u);o.effect=0u;o.owner=0u;
  ExecuteOriginalEffectStart(cmd,req,o);check(o.live.size()==4u&&o.queries==2u&&o.created==2u&&o.refs.size()==1u);
  RemoveOriginalEffectConsumer(7u,o);const auto b=FindOriginalEffectConsumer(7u,o);check(b&&b!=a&&!o.ReadWord(b+4u)&&o.refs.empty());
  o.WriteWord(cmd+68u,0xffffffffu);ExecuteOriginalEffectStart(cmd,req,o);check(o.queries==2u&&o.created==3u&&o.live.size()==4u);
  ClearOriginalEffectConsumers(o);check(o.live.empty()&&o.refs.empty()&&!o.ReadWord(list)&&!o.ReadByte(gate));
}
