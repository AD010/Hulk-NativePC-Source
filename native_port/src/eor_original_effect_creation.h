#pragma once
#include "eor_original_pushover_attachment.h"
#include "eor_original_world_registration.h"
#include "eor_original_effect_matrix.h"
#include "eor_original_effect_attachment.h"
#include <bit>
#include <initializer_list>

namespace hulk::eor::source_fields {
// USA 8261BF68 / 825D2C40. Fresh 160/1 component; untouched bytes
// remain as allocated. Constants read in their original order.
template<class Ops> void InitializeOriginalEffectComponent(std::uint32_t p,Ops& ops){
  ops.WriteByte(p+4u,0u);ops.WriteWord(p,0x82063d70u);
  const auto max=ops.ReadWord(0x820006e4u);ops.WriteWord(p,0x82069294u);
  const auto one=ops.ReadWord(0x82000428u);
  for(auto i:{28u,24u,20u,16u,132u})ops.WriteWord(p+i,one);
  ops.WriteWord(p+128u,0u);ops.WriteWord(p+136u,max);ops.WriteWord(p+144u,0u);ops.WriteWord(p+140u,one);ops.WriteWord(p+148u,0u);
}
// USA 8261DC10. Fresh 448/24 instance. Base construction initializes
// membership to zero. Allocator returns distinct, nonaliasing blocks;
// optional 4/4 and160/1 allocations may be null in the constructor.
// The complete 8261E1D0 path requires both inner allocations to succeed.
// Notification6 can mutate flags/membership; category is reloaded after it.
template<class Ops> std::uint32_t InitializeOriginalEffectInstance(std::uint32_t p,Ops& ops){
  using U=std::uint32_t;
  InitializeOriginalObjectBase(p,ops);
  ops.WriteWord(p,0x820692e8u);ops.WriteWord(p+8u,0x820692e0u);
  const auto list=ops.AllocateVmValue(4u,4u);if(list)ops.WriteWord(list,0u);
  ops.WriteWord(p+224u,list);ops.WriteWord(p+404u,0u);ops.WriteWord(p+408u,0u);
  const auto zero=ops.ReadWord(0x820005a0u),one=ops.ReadWord(0x82000428u),max=ops.ReadWord(0x820006e4u);
  const auto count=ops.ReadWord(0x82e77c2cu)+1u;
  ops.WriteWord(p+400u,0x820692a4u);ops.WriteWord(p+416u,0u);ops.WriteWord(p+420u,0u);ops.WriteWord(p+412u,0x820692b0u);
  for(U i:{424u,432u,428u})ops.WriteWord(p+i,0u);
  ops.WriteWord(p+208u,zero);ops.WriteWord(p+204u,max);ops.WriteByte(p+192u,0u);
  ops.WriteWord(p+220u,0u);ops.WriteWord(p+196u,0u);ops.WriteWord(p+200u,0xffffffffu);
  ops.WriteWord(p+180u,zero);ops.WriteWord(p+184u,zero);ops.WriteWord(0x82e77c2cu,count);
  for(U i:{188u,212u,236u,240u,244u,248u,252u,256u})ops.WriteWord(p+i,zero);
  ops.WriteWord(p+216u,one);
  const auto component=ops.AllocateVmValue(160u,1u);if(component)InitializeOriginalEffectComponent(component,ops);
  ops.WriteWord(p+176u,component);ops.WriteWord(p+228u,0u);ops.WriteWord(p+232u,0u);
  // 825B87E8/825B8700 specialized to fresh, unlinked base construction.
  const auto flags=ops.ReadWord(p+16u);if(!(flags&0x40000000u))(void)ops.ReadWord(p+96u);
  ops.WriteWord(p+16u,flags|111u);
  const auto x=ops.ReadWord(0x82e67ee0u),y=ops.ReadWord(0x82e67ee4u),z=ops.ReadWord(0x82e67ee8u);
  const auto bounds_flags=ops.ReadWord(p+16u);if(!(bounds_flags&0x40000000u))(void)ops.ReadWord(p+96u);
  ops.WriteWord(p+128u,x);ops.WriteWord(p+132u,y);ops.WriteWord(p+136u,z);ops.WriteWord(p+140u,x);ops.WriteWord(p+144u,y);ops.WriteWord(p+148u,z);
  // 825BA9B0: argument is the immutable original maximum finite float.
  const auto radius_flags=ops.ReadWord(p+16u),old=ops.ReadWord(p+152u);if(!(radius_flags&0x40000000u))(void)ops.ReadWord(p+96u);
  const auto limit=ops.ReadWord(0x820006e4u);ops.WriteWord(p+152u,limit);
  if(std::bit_cast<float>(old)!=std::bit_cast<float>(ops.ReadWord(p+152u)))ops.NotifyOriginalEffectObject(p,6u);
  const auto category_flags=ops.ReadWord(p+16u);
  bool linked=false;if(!(category_flags&0x40000000u))if(const auto manager=ops.ReadWord(p+96u)){ops.SetOriginalEffectCategory(manager,p,0u);linked=true;}
  if(!linked)ops.WriteWord(p+20u,0u);
  if(!(ops.ReadByte(p+192u)&128u)){
    const auto active=ops.ReadWord(0x82e77c38u),b=ops.ReadByte(p+192u);
    ops.WriteWord(0x82e77c38u,active+1u);ops.WriteByte(p+192u,b|128u);
  }
  ops.WriteWord(p+408u,p);ops.WriteWord(p+420u,p);return p;
}
// USA 825B5A58. Four independent 4-byte private outputs, passed in
// descending address order. No reads/initialization by this caller.
template<class Ops> bool ProbeOriginalEffectResource(std::uint32_t id,std::uint32_t scratch,Ops& ops){
  const auto service=ops.ReadWord(0x82e72ddcu);
  return (ops.CallOriginalEffectResourceProbe(ops.ReadWord(ops.ReadWord(service)+80u),service,0x82e7ba00u,id,scratch+12u,scratch+8u,scratch+4u,scratch)&255u)!=0u;
}
template<class Ops> std::uint32_t OriginalEffectMembership(std::uint32_t p,Ops& ops){
  return (ops.ReadWord(p+16u)&0x40000000u)?0u:ops.ReadWord(p+96u);
}
struct OriginalEffectCreateScratch {std::uint32_t probe,attached_matrix,detached_matrix;};
// USA 8261E1D0. Request is live 51 bytes. Mandatory allocation and
// final component must be valid as in original. 8261DDE0 resource load
// remains explicit. World, Matrix and Attachment callables compose the
// recovered functions and their remaining original services. All calls
// synchronous; no fabricated membership.
template<class Ops,class World,class Matrix,class Attachment,class Resource> std::uint32_t CreateOriginalEffectWithResource(std::uint32_t req,OriginalEffectCreateScratch s,Ops& ops,World world,Matrix build_matrix,Attachment attach,Resource load){
  if(!ProbeOriginalEffectResource(ops.ReadWord(req),s.probe,ops))return 0u;
  if(ops.ReadByte(req+48u)&&std::bit_cast<std::int32_t>(ops.ReadWord(0x82e77c38u))>=100)return 0u;
  auto p=ops.AllocateVmValue(448u,24u);if(p)p=InitializeOriginalEffectInstance(p,ops);
  ops.CallOriginalEffectVirtualWord(ops.ReadWord(ops.ReadWord(p)+188u),p,128u);
  const auto flag=ops.ReadByte(req+48u),old=ops.ReadByte(p+192u);
  ops.WriteByte(p+192u,(old&~32u)|((flag&1u)<<5u));
  load(p,ops.ReadWord(req));
  const auto scale=ops.ReadWord(req+44u),flags=ops.ReadByte(p+192u);ops.WriteWord(p+216u,scale);
  ops.WriteByte(p+192u,(flags&~16u)|((ops.ReadByte(req+49u)&1u)<<4u));
  const auto owner=ops.ReadWord(req+32u);
  std::uint32_t matrix=0u;
  if(owner){
    const auto hotpoint=ops.ReadWord(req+36u);
    if(hotpoint)attach(p,owner,hotpoint,ops.ReadByte(req+50u),false);
    else {const auto index=ops.ReadWord(req+40u);if(std::bit_cast<std::int32_t>(index)>=-1)attach(p,owner,index,ops.ReadByte(req+50u),true);else matrix=s.attached_matrix;}
  }else matrix=s.detached_matrix;
  if(matrix){build_matrix(matrix,req+8u,req+20u);ops.CallOriginalEffectVirtualWord(ops.ReadWord(ops.ReadWord(p)+304u),p,matrix);}
  const auto current_owner=ops.ReadWord(req+32u);
  world(current_owner?OriginalEffectMembership(current_owner,ops):ops.ReadWord(req+4u),p);
  const auto membership=OriginalEffectMembership(p,ops),component=ops.ReadWord(p+176u);
  ops.WriteWord(component+144u,membership);return p;
}
template<class Ops,class World,class Matrix,class Attachment> std::uint32_t CreateOriginalEffectWithServices(std::uint32_t req,OriginalEffectCreateScratch s,Ops& ops,World world,Matrix build_matrix,Attachment attach){
  return CreateOriginalEffectWithResource(req,s,ops,world,build_matrix,attach,[&](auto p,auto id){ops.LoadOriginalEffectResource(p,id);});
}
template<class Ops,class World> std::uint32_t CreateOriginalEffectWithWorld(std::uint32_t req,OriginalEffectCreateScratch s,Ops& ops,World world){
  return CreateOriginalEffectWithServices(req,s,ops,world,[&](auto matrix,auto pos,auto dir){ops.BuildOriginalEffectMatrix(matrix,pos,dir);},
    [&](auto p,auto owner,auto key,auto flag,bool indexed){if(indexed)ops.AttachOriginalEffectIndex(p,owner,key,flag);else ops.AttachOriginalEffectHotpoint(p,owner,key,flag);});
}
template<class Ops> std::uint32_t CreateOriginalEffectNative(std::uint32_t req,OriginalEffectCreateScratch s,Ops& ops){
  return CreateOriginalEffectWithServices(req,s,ops,[&](auto manager,auto p){RegisterOriginalWorldObject(manager,p,ops);},
    [&](auto matrix,auto pos,auto dir){BuildOriginalEffectMatrixNative(matrix,pos,dir,ops);},
    [&](auto p,auto owner,auto key,auto flag,bool indexed){AttachOriginalEffectNative(p,owner,key,flag,indexed,ops);});
}
} // namespace hulk::eor::source_fields
