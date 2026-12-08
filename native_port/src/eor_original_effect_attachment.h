#pragma once
#include "eor_original_pushover_attachment.h"

namespace hulk::eor::source_fields {
// USA 826B4B08/826B5020. Bucket count is a source halfword; nested
// lists use unsigned keys, and value indirection depends on +4.
// Valid acyclic source tables and chains are required.
template<class Ops> std::uint32_t FindOriginalEffectProperty(std::uint32_t table,std::uint32_t key,Ops& ops){
  const auto count=ops.ReadHalf(table+12u);if(!count)return 0u;
  const auto buckets=ops.ReadWord(table+8u);
  auto p=ops.ReadWord(buckets+4u*(key%count));
  for(;p;p=ops.ReadWord(p+12u))if(ops.ReadWord(p)==key)break;
  while(p){
    if(!ops.ReadWord(p+4u))return ops.ReadWord(p+8u);
    for(p=ops.ReadWord(p+12u);p;p=ops.ReadWord(p+12u))if(ops.ReadWord(p)==key)break;
  }
  return 0u;
}
// USA 825BEA78/825BE778 and 82623F50. Search the object's local
// property collection before the linked resource collection.
template<class Ops> std::uint32_t ResolveOriginalEffectProperty(std::uint32_t effect,std::uint32_t id,Ops& ops){
  const auto properties=ops.ReadWord(effect+124u);if(!properties)return 0u;
  if(const auto local=FindOriginalEffectProperty(properties+68u,id,ops))return local;
  if(const auto resource=ops.ReadWord(properties+8u))return FindOriginalEffectProperty(resource+36u,id,ops);
  return 0u;
}
// USA 82644B18, EAttachableProperty, 352/34. Fresh base flags (0,1,0).
// The constructor's source name is hashed using the recovered CRC path.
template<class Ops> std::uint32_t InitializeOriginalEffectAttachment(std::uint32_t p,Ops& ops){
  InitializeOriginalObjectBase(p,ops);
  ops.WriteWord(p,0x82068480u);ops.WriteWord(p+8u,0x82068474u);ops.WriteWord(p+176u,0u);
  ops.WriteWord(p+184u,(ops.ReadWord(p+184u)&0x1fffffffu)|0x40000000u);ops.SetOwnerReference(p+176u,0u);
  ops.WriteWord(p,0x8206b770u);ops.WriteWord(p+8u,0x8206b764u);ops.WriteWord(p+192u,0u);
  ops.WriteWord(p+180u,HashOriginalScriptMessageName(0x82068634u,ops));ops.SetOwnerReference(p+192u,0u);
  ops.WriteWord(p+288u,0u);ops.WriteByte(p+212u,0u);ops.WriteByte(p+213u,0u);ops.WriteWord(p+196u,0u);
  const auto one=ops.ReadWord(0x82000428u);ops.WriteWord(p+292u,0xffffffffu);ops.WriteWord(p+200u,0xffffffffu);
  ops.WriteByte(p+204u,1u);ops.WriteWord(p+208u,1u);
  for(auto i:{308u,312u,316u,296u,300u,304u})ops.WriteWord(p+i,one);
  return p;
}
// USA 82644BD0. The global index prevents duplicate attachment of
// the effect. Base admission, owner reference and registry insert use
// their original contracts; event association826C9130 remains explicit.
// On a duplicate the original does not dereference p (can be null).
template<class Ops> bool BindOriginalEffectAttachment(std::uint32_t p,std::uint32_t owner,std::uint32_t effect,Ops& ops){
  if(FindOriginalAttachmentEntry(0x82e7900cu,effect,ops))return false;
  if(!BindOriginalAttachmentBase(p,owner,ops))return false;
  ops.SetOwnerReference(p+192u,effect);ops.SetOwnerReference(ops.ReadWord(p+192u)+160u,owner);
  (void)ops.InsertRegistryEntry(0x82e7900cu,effect,p,0u);
  ops.RegisterOriginalEffectAttachmentEvent(ops.ReadWord(p+192u),2u,p);return true;
}
// USA 8261D320 / 8261D4A8. Same body except hotpoint +288 vs index
// +292. Original mandatory allocation on nonduplicate path; resource
// +220 must be valid on success. External virtual424 updates the actual
// transform, 8261CBF8 recalculates bounds; virtual24 disposes on rejection.
// Callbacks synchronous; finite property vectors. Never silently attach
// on admission failure. Missing properties retain defaults.
template<class Ops,class Bounds> void AttachOriginalEffectWithBounds(std::uint32_t effect,std::uint32_t owner,std::uint32_t key,std::uint32_t flag,bool indexed,Ops& ops,Bounds update_bounds){
  using U=std::uint32_t;
  if(!(ops.ReadByte(effect+192u)&32u))ops.CallOriginalEffectVirtualWord(ops.ReadWord(ops.ReadWord(effect)+184u),effect,32u);
  auto p=ops.AllocateVmValue(352u,34u);if(p)p=InitializeOriginalEffectAttachment(p,ops);
  if(!BindOriginalEffectAttachment(p,owner,effect,ops)){
    if(p)ops.CallOriginalEffectVirtualWord(ops.ReadWord(ops.ReadWord(p)+24u),p,1u);
    return;
  }
  const auto one=ops.ReadWord(0x82000428u);
  U first[3]={one,one,one},second[3]={one,one,one};
  if(const auto property=ResolveOriginalEffectProperty(effect,0x27708250u,ops))for(U i=0;i<3u;++i)first[i]=ops.ReadWord(property+12u+4u*i);
  if(const auto property=ResolveOriginalEffectProperty(effect,0xb06ab6fau,ops))for(U i=0;i<3u;++i)second[i]=ops.ReadWord(property+12u+4u*i);
  ops.WriteWord(p+(indexed?292u:288u),key);ops.WriteByte(p+204u,flag&255u);
  for(U i=0;i<3u;++i)ops.WriteWord(p+308u+4u*i,first[i]);
  for(U i=0;i<3u;++i)ops.WriteWord(p+296u+4u*i,second[i]);
  const auto flags=ops.ReadWord(ops.ReadWord(effect+220u)+68u);ops.WriteWord(p+208u,(flags>>28u)&3u);
  ops.WriteByte(effect+192u,ops.ReadByte(effect+192u)|64u);
  U skip=0u;if(const auto property=ResolveOriginalEffectProperty(effect,0x48fb0437u,ops))skip=ops.ReadByte(property+12u);
  if(!skip)ops.UpdateOriginalEffectAttachment(ops.ReadWord(ops.ReadWord(p)+424u),p);
  update_bounds(effect);
}
template<class Ops> void AttachOriginalEffectNative(std::uint32_t effect,std::uint32_t owner,std::uint32_t key,std::uint32_t flag,bool indexed,Ops& ops){
  AttachOriginalEffectWithBounds(effect,owner,key,flag,indexed,ops,[&](auto p){ops.UpdateOriginalEffectBounds(p);});
}
} // namespace hulk::eor::source_fields
