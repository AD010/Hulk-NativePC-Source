#pragma once
#include "eor_original_effect_scheduler.h"
#include <cstdlib>
#include <map>

inline void TestOriginalEffectScheduler(){
  using U=std::uint32_t;using namespace hulk::eor::source_fields;
  struct Ops{
    std::map<U,U> bytes,live;U next=0x10000u,queries=0u,resets=0u;
    static void Check(bool b){if(!b)std::abort();}
    U ReadByte(U a){return bytes[a];}
    U ReadWord(U a){U v=0;for(U i=0;i<4u;++i)v=(v<<8)|ReadByte(a+i);return v;}
    void WriteByte(U a,U v){bytes[a]=v&255u;}
    void WriteWord(U a,U v){for(U i=0;i<4u;++i)WriteByte(a+i,v>>(24u-8u*i));}
    U AllocateVmValue(U n,U b){Check((n==76u&&b==23u)||(n==12u&&b==12u)||(n==16u&&b==16u));const auto p=next;next+=0x100u;live[p]=n;return p;}
    void ReleaseVmValue(U p,U n,U b){Check(live.at(p)==n&&((n==76u&&b==23u)||n==b));live.erase(p);}
    void SetOwnerReference(U a,U v){Check(a==0x3004u&&!v);++resets;WriteWord(a,v);}
    U CallEffectOwnerWord(U method,U owner){Check(method==0x1111u&&owner==0x6000u);++queries;return 0x6500u;}
  } o;
  const auto check=Ops::Check;
  constexpr U handle=0x3000u,request=0x4000u,manager=0x5000u,list=0x82e52e7cu,sequence=0x82e52e68u;
  o.WriteWord(handle+4u,0x7000u);o.WriteWord(handle+8u,0x1234u);
  o.WriteWord(sequence,0xffffffffu);
  AttachOriginalEffectNative(handle,request,o);check(o.live.empty()&&o.ReadWord(handle+8u)==0x1234u);
  o.WriteWord(0x82e5aa94u,manager);o.WriteWord(0x82000428u,0x3f800000u);
  for(U i=0;i<48u;i+=4u)o.WriteWord(request+i,0x3f800000u+i);
  o.WriteWord(request+32u,0x6000u);o.WriteWord(0x6000u,0x6100u);o.WriteWord(0x6158u,0x1111u);
  o.WriteWord(0x6504u,17u);o.WriteWord(0x6508u,0x6700u);o.WriteWord(0x6704u,19u);
  o.WriteByte(request+48u,7u);o.WriteByte(request+49u,8u);o.WriteByte(request+50u,9u);
  AttachOriginalEffectNative(handle,request,o);
  check(o.queries==3u&&o.ReadWord(handle+8u)==0xffffffffu&&!o.ReadWord(sequence)&&o.live.size()==3u);
  const U tracked=o.ReadWord(list),start_node=o.ReadWord(manager+4u),start=o.ReadWord(start_node);
  check(o.ReadWord(tracked)==handle&&o.ReadWord(tracked+4u)==tracked&&o.ReadWord(start)==0x82017450u&&o.ReadWord(start+4u)==0xffffffffu);
  check(o.ReadWord(start+64u)==17u&&o.ReadWord(start+68u)==19u&&!o.ReadWord(start+72u));
  for(U i=0;i<51u;++i)check(o.ReadByte(start+12u+i)==o.ReadByte(request+i));
  o.WriteByte(0x70c0u,0x81u);o.WriteWord(0x70ccu,0x3f000000u);o.WriteWord(0x70e0u,0x8000u);o.WriteWord(0x8000u,0x8100u);
  o.WriteByte(0x81b4u,0xffu);o.WriteWord(0x8190u,0x8300u);o.WriteWord(0x8318u,0x40000000u);
  StopOriginalEffectNative(handle,o);
  check(!o.ReadWord(handle+4u)&&o.resets==1u&&!o.ReadWord(list)&&o.live.size()==4u);
  check(o.ReadByte(0x70c0u)==0xa5u&&o.ReadWord(0x70d0u)==0x3f000000u&&o.ReadByte(0x81b4u)==0xdfu&&o.ReadWord(0x8144u)==0x40000000u);
  const U stop_node=o.ReadWord(start_node+4u),stop=o.ReadWord(stop_node);
  check(o.ReadWord(stop)==0x8201732cu&&o.ReadWord(stop+4u)==0xffffffffu&&o.ReadByte(stop+12u)==1u);
  check(o.ReadWord(stop_node+4u)==start_node&&o.ReadWord(start_node+8u)==stop_node);
  StopOriginalEffectNative(handle,o);check(o.resets==1u&&o.live.size()==4u);
  // Stand-in queue consumer: reclaim both list nodes and their owned commands.
  RemoveOriginalScriptFrame(manager+4u,stop_node,o);o.ReleaseVmValue(stop,16u,16u);
  RemoveOriginalScriptFrame(manager+4u,start_node,o);o.ReleaseVmValue(start,76u,23u);
  check(o.live.empty()&&!o.ReadWord(manager+4u));
  // Distinct mode 9 leaves emitter timing and component flags unchanged.
  o.WriteWord(handle+4u,0x7000u);o.WriteByte(0x70c0u,0x81u);
  o.WriteWord(0x70d0u,0xdeadbeefu);o.WriteByte(0x81b4u,0xffu);
  AttachOriginalEffectNative(handle,request,o);
  const U n2=o.ReadWord(manager+4u),p2=o.ReadWord(n2);
  StopOriginalEffectMode9(handle,o);
  const U n3=o.ReadWord(n2+4u),p3=o.ReadWord(n3);
  check(o.ReadByte(0x70c0u)==0xa1u&&o.ReadWord(0x70d0u)==0xdeadbeefu&&o.ReadByte(0x81b4u)==0xffu);
  check(!o.ReadWord(handle+4u)&&!o.ReadWord(list)&&o.ReadByte(p3+12u)==9u&&o.ReadWord(p3+4u)==0u);
  RemoveOriginalScriptFrame(manager+4u,n3,o);o.ReleaseVmValue(p3,16u,16u);
  RemoveOriginalScriptFrame(manager+4u,n2,o);o.ReleaseVmValue(p2,76u,23u);
  check(o.live.empty()&&!o.ReadWord(manager+4u));
}
