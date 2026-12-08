#pragma once
#include "eor_original_civilian_resource_command.h"
#include "eor_original_vm_context_chatter_builders.h"

namespace hulk::eor::source_fields {
// USA 825AF650. The size argument is unused in the original body.
// A matching name returns the original view, not the matched metadata node.
// Nonempty metadata chains must be valid and acyclic.
template<class Ops> std::uint32_t FindOriginalCivilianResourceView(std::uint32_t view,std::uint32_t name,Ops& ops){
  using U=std::uint32_t;
  if(!name||!ops.ReadWord(view+4u)||ops.ReadWord(view+8u)!=0xffffffffu)return 0x82e67a78u;
  const auto object=[&](U entry){const auto token=ops.ReadWord(entry);return token?ops.ReadWord(token&1u?token&~1u:ops.ReadWord(token)):0u;};
  for(auto entry=ops.ReadWord(view+12u);entry;entry=ops.ReadWord(object(entry)+12u)){
    U a=ops.ReadWord(object(entry)),b=name;
    for(;;){const auto c=ops.ReadByte(a),d=ops.ReadByte(b);if(c!=d)break;if(!c)return view;++a;++b;}
  }
  return 0x82e67a78u;
}
// USA 825AE918, 82256328/822563A8, 825AE8D8/825AE8C0.
// Capture pair values after releasing the previous destination resource.
// 825CBFD0/825CC048 are explicit resource-manager services.
template<class Ops> void AssignOriginalCivilianResourceView(std::uint32_t dst,std::uint32_t view,Ops& ops){
  if(const auto old=ops.ReadWord(dst))ops.ReleaseOriginalCivilianResource(old);
  ops.WriteWord(dst,0u);
  const auto desc=ops.ReadWord(view+4u),offset=ops.ReadWord(view);
  ops.WriteWord(dst,desc);ops.WriteWord(dst+4u,offset);
  if(const auto resource=ops.ReadWord(dst))ops.RetainOriginalCivilianResource(resource);
}
// USA 825AED10. View descriptor field is at +4, unlike the assigned pair.
template<class Ops> void DestroyOriginalCivilianResourceView(std::uint32_t view,Ops& ops){
  if(const auto d=ops.ReadWord(view+4u)){ops.ReleaseOriginalCivilianResource(d);ops.WriteWord(view+4u,0u);}
}
// USA 825B8760. Parent ID index operations 826DC9C8/826DCB80
// remain explicit; no synthetic parent relationship.
template<class Ops> void SetOriginalCivilianObjectId(std::uint32_t p,std::uint32_t id,Ops& ops){
  if(ops.ReadWord(p+12u)==id)return;
  const auto parent=ops.ReadWord(p+116u);ops.WriteWord(p+12u,id);
  if(parent){ops.RemoveOriginalCivilianParentIndex(0x82ed3694u,ops.ReadWord(p+120u));
    ops.WriteWord(p+120u,ops.InsertOriginalCivilianParentIndex(0x82ed3694u,parent,id,p,1u));}
}
// USA 825BAA58. World category update is 825E39A0 when a live
// membership exists; otherwise store the new flags directly.
template<class Ops> void AddOriginalCivilianCategory(std::uint32_t p,std::uint32_t mask,Ops& ops){
  const auto flags=ops.ReadWord(p+16u),bits=ops.ReadWord(p+20u)|mask;
  if(!(flags&0x40000000u))if(const auto manager=ops.ReadWord(p+96u)){ops.UpdateOriginalCivilianCategory(manager,p,bits);return;}
  ops.WriteWord(p+20u,bits);
}
// USA 8224F7B0..8224FA84. Caller supplies two distinct private
// source regions: 24-byte resource view and 20-byte animation command.
// The original manager operations 825BC038/825B7318/825B3E20, animation
// virtual44/52, tracker82138290 and 8270A3F8 remain explicit services.
// Nonzero IDs require a valid resolved CivilianInfo. The two array
// counts for random selection must remain valid through callbacks.
// No fabricated resource fallback, no host pointer casts.
template<class Ops> void PrepareOriginalCivilianResource(std::uint32_t p,std::uint32_t id,std::uint32_t view,std::uint32_t animation,Ops& ops){
  using U=std::uint32_t;
  ops.PrepareOriginalCivilianObject(p);
  if(!id)return;
  if(const auto old=ops.ReadWord(p+244u)){ops.ReleaseOriginalCivilianResource(old);ops.WriteWord(p+244u,0u);}
  const auto sequence=(ops.ReadByte(0x82e4fd14u)+1u)&255u;ops.WriteByte(0x82e4fd14u,sequence);
  SetOriginalCivilianObjectId(p,0x4a18b806u+sequence,ops);
  const auto resource=ops.LoadOriginalCivilianResource(0x82e67a9cu,id,0u,0u);
  ops.WriteWord(p+244u,resource);
  ops.BuildOriginalCivilianResourceView(view,resource);
  AssignOriginalCivilianResourceView(p+228u,FindOriginalCivilianResourceView(view,0x82008ed8u,ops),ops);
  DestroyOriginalCivilianResourceView(view,ops);
  const auto resolve=[&](){return ResolveOriginalContextTable(p+228u,ops);};
  if(ops.ReadWord(resolve()+24u)){
    const auto secondary=ops.LoadOriginalCivilianResource(0x82e67a9cu,ops.ReadWord(resolve()+24u),0u,0u);
    ops.BuildOriginalCivilianResourceView(view,secondary);
    AssignOriginalCivilianResourceView(p+236u,FindOriginalCivilianResourceView(view,0x82008eb0u,ops),ops);
    DestroyOriginalCivilianResourceView(view,ops);
    if(secondary)ops.ReleaseOriginalCivilianResource(secondary);
  }
  ops.WriteWord(animation,0u);ops.WriteWord(animation+8u,0u);
  ops.WriteWord(animation+12u,ops.ReadWord(0x820005a0u));ops.WriteWord(animation+16u,ops.ReadWord(0x820006e4u));ops.WriteWord(animation+4u,2u);
  const auto initial=ops.ReadWord(resolve()+4u),vt=ops.ReadWord(p+256u);
  ops.WriteWord(animation,initial);const auto method=ops.ReadWord(vt+44u);ops.WriteWord(animation+8u,63u);
  ops.CallOriginalCivilianAnimationCommand(method,p+256u,animation);
  const auto cfg=resolve(),next_vt=ops.ReadWord(p+256u),next_method=ops.ReadWord(next_vt+52u),arg=ops.ReadWord(cfg+8u);
  ops.CallOriginalCivilianAnimationWord(next_method,p+256u,arg);
  ops.WriteWord(p+836u,ops.TrackOriginalCivilianResource(ops.ReadWord(0x82e4fe1cu)+216u,p));
  const auto count=[&](){const auto data=ops.ReadWord(resolve()+48u);return data?ops.ReadWord(data-4u):0u;};
  if(std::bit_cast<std::int32_t>(count())>0){
    const auto n=count();const auto random=NextOriginalContextChatterRandom(ops);
    // Original signed divisor n+1 must be positive and nonzero.
    const U index=random%(n+1u);
    if(index!=count())ops.SelectOriginalCivilianAnimation(p+256u,ops.ReadWord(ops.ReadWord(resolve()+48u)+4u*index));
  }
  AddOriginalCivilianCategory(p,0x00840000u,ops);
  for(U i=0;i<12u;i+=4u)ops.WriteWord(p+816u+i,ops.ReadWord(p+80u+i));
}
// Complete loader orchestration, with explicit original resource services.
// The private view and animation regions must remain live until return.
template<class Ops> void InitializeOriginalCivilianResource(std::uint32_t p,std::uint32_t id,std::uint32_t view,std::uint32_t animation,Ops& ops){
  PrepareOriginalCivilianResource(p,id,view,animation,ops);
  FinishOriginalCivilianResource(p,id,ops);
}
} // namespace hulk::eor::source_fields
