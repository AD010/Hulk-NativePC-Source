#pragma once
#include "eor_original_effect_consumer.h"
#include <cstdlib>
#include <map>

inline void TestOriginalEffectConsumer(){
  using U=std::uint32_t;using namespace hulk::eor::source_fields;
  struct Ops{
    std::map<U,U> bytes,live;U next=0x10000u,resets=0u,virtuals=0u;
    static void Check(bool v){if(!v)std::abort();}
    U ReadByte(U a){return bytes[a];}
    U ReadWord(U a){U v=0;for(U i=0;i<4u;++i)v=(v<<8)|ReadByte(a+i);return v;}
    void WriteByte(U a,U v){bytes[a]=v&255u;}
    void WriteWord(U a,U v){for(U i=0;i<4u;++i)WriteByte(a+i,v>>(24u-8u*i));}
    U AllocateVmValue(U n,U b){Check(n==b&&(n==12u||n==40u));const auto p=next;next+=64u;live[p]=n;return p;}
    void ReleaseVmValue(U p,U n,U b){Check(n==b&&live.at(p)==n);live.erase(p);for(U i=0;i<n;++i)bytes.erase(p+i);}
    void ResetOwnerReference(U a){Check(live.at(a-4u)==40u);WriteWord(a,0u);++resets;}
    void CallEffectControlVirtual(U method,U p){Check(method==0x1111u&&p==0x7000u);++virtuals;}
  } o;
  const auto check=Ops::Check;
  constexpr U list=0x82e52e78u,producer=0x82e52e7cu,gate=0x82e52e6cu,count=0x82e77c38u,command=0x3000u,p=0x7000u;
  const auto add=[&](U id,U instance){const auto r=o.AllocateVmValue(40u,40u);o.WriteWord(r,0x820173bcu);o.WriteWord(r+4u,instance);o.WriteWord(r+8u,id);PrependOriginalScriptFrame(list,r,o);return r;};
  const auto a=add(7u,p),b=add(8u,0u),c=add(7u,p);
  check(FindOriginalEffectConsumer(7u,o)==a&&FindOriginalEffectConsumer(8u,o)==b&&!FindOriginalEffectConsumer(9u,o));
  PrependOriginalScriptFrame(producer,0x4000u,o);PrependOriginalScriptFrame(producer,0x4010u,o);
  UntrackOriginalEffectHandle(0x4000u,o);check(o.ReadWord(o.ReadWord(producer))==0x4010u&&o.live.size()==7u);
  o.WriteWord(command+4u,7u);o.WriteByte(command+12u,9u);ExecuteOriginalEffectControl(command,o);check(o.live.size()==7u&&!o.resets);
  o.WriteByte(gate,1u);o.WriteWord(p,0x7100u);o.WriteWord(0x71f4u,0x1111u);o.WriteWord(count,1u);o.WriteByte(p+192u,0x81u);o.WriteWord(p+204u,0x3f000000u);o.WriteWord(p+224u,0x8000u);o.WriteWord(0x8000u,0x8100u);o.WriteWord(0x8190u,0x8300u);o.WriteWord(0x8318u,0x40000000u);o.WriteByte(0x81b4u,0xffu);
  const auto execute=[&](U code){o.WriteByte(command+12u,code);ExecuteOriginalEffectControl(command,o);};
  execute(2u);check(o.ReadByte(p+192u)==5u&&!o.ReadWord(count)&&o.ReadWord(p+208u)==0x3f000000u&&!o.ReadWord(0x8144u));
  execute(3u);check(o.ReadByte(p+192u)==0x81u&&o.ReadWord(count)==1u&&!o.ReadWord(p+208u));
  execute(4u);check(o.ReadWord(count)==1u);execute(5u);check(!o.ReadWord(count)&&o.ReadByte(p+192u)==1u);
  execute(6u);check(o.ReadByte(p+192u)==0x21u);execute(7u);check(o.ReadByte(p+192u)==1u);execute(8u);check(o.virtuals==1u);
  execute(9u);check(o.resets==1u&&FindOriginalEffectConsumer(7u,o)==c&&!o.live.contains(a)&&o.ReadByte(p+192u)==0x21u&&o.ReadByte(0x81b4u)==0xffu);
  execute(1u);check(o.resets==2u&&!FindOriginalEffectConsumer(7u,o)&&o.ReadByte(p+192u)==0x25u&&o.ReadByte(0x81b4u)==0xdfu&&o.ReadWord(0x8144u)==0x40000000u);
  o.WriteWord(command+4u,8u);execute(9u);check(o.resets==2u&&FindOriginalEffectConsumer(8u,o)==b);
  PrependOriginalScriptFrame(list,0u,o);ClearOriginalEffectConsumers(o);check(o.resets==3u&&!o.ReadByte(gate)&&!o.ReadWord(list)&&o.live.size()==1u);
  UntrackOriginalEffectHandle(0x4010u,o);check(o.live.empty()&&!o.ReadWord(producer));
}
