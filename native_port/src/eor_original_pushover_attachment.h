#pragma once
#include "eor_original_script_name_hash.h"
#include <initializer_list>

namespace hulk::eor::source_fields {
// USA 825B9170 including 826C9108 and 826BDAA8. Preserve initialized
// fields and intermediate vtables; the untouched words are not cleared.
template<class Ops> void InitializeOriginalObjectBase(std::uint32_t p,Ops& ops){
  ops.WriteWord(p+4u,0u);ops.WriteWord(p,0x82072ad0u);
  ops.WriteWord(p+8u,0x8206350cu);ops.WriteWord(p,0x82063538u);ops.WriteWord(p+8u,0x82063530u);
  for(auto i:{160u,16u,20u,12u})ops.WriteWord(p+i,0u);
  const auto one=ops.ReadWord(0x82000428u);
  for(auto i:{0u,20u,40u,60u})ops.WriteWord(p+32u+i,one);
  const auto z=ops.ReadWord(0x820005a0u);
  for(auto i:{4u,8u,12u,16u,24u,28u,32u,36u,44u,48u,52u,56u})ops.WriteWord(p+32u+i,z);
  const auto bounds_zero=ops.ReadWord(0x820005a0u);
  for(auto i:{128u,132u,136u,140u,144u,148u})ops.WriteWord(p+i,bounds_zero);
  ops.WriteWord(p+156u,0xffffffffu);ops.WriteWord(p+152u,bounds_zero);
  for(auto i:{168u,164u,96u,104u,100u,112u,108u,120u,116u,124u})ops.WriteWord(p+i,0u);
  ops.WriteWord(0x82e67b50u,ops.ReadWord(0x82e67b50u)+1u);
}
// USA 822F80C8 / 8215E030. Constructor of EPushoverAttachment.
// 825EE1C8 is called with exactly (0,1,0); preserve low 29 flag bits.
// Fresh base construction makes the linked flag-update path unreachable.
template<class Ops> std::uint32_t InitializeOriginalPushoverAttachment(std::uint32_t p,Ops& ops){
  InitializeOriginalObjectBase(p,ops);
  ops.WriteWord(p,0x82068480u);ops.WriteWord(p+8u,0x82068474u);ops.WriteWord(p+176u,0u);
  ops.WriteWord(p+184u,(ops.ReadWord(p+184u)&0x1fffffffu)|0x40000000u);ops.SetOwnerReference(p+176u,0u);
  ops.WriteWord(p,0x82019340u);ops.WriteWord(p+8u,0x82019334u);
  ops.WriteWord(p+192u,0u);ops.SetOwnerReference(p+192u,0u);
  ops.WriteWord(p+208u,0u);ops.WriteWord(p+212u,0u);
  ops.WriteWord(p+180u,HashOriginalScriptMessageName(0x8201954cu,ops));
  const auto flags=ops.ReadWord(p+16u);
  if(!(flags&0x40000000u))if(const auto manager=ops.ReadWord(p+96u)){
    // USA 825E51F8; unreachable for fresh base storage.
    ops.SetOriginalLinkedObjectFlags(manager,p,544u);return p;
  }
  ops.WriteWord(p+16u,flags|544u);
  return p;
}
// USA 826B0918, null output pointer specialization.
template<class Ops> std::uint32_t FindOriginalAttachmentEntry(std::uint32_t table,std::uint32_t key,Ops& ops){
  for(auto n=ops.ReadWord(table+4u);n;){const auto k=ops.ReadWord(n+20u);if(k==key)return n;n=ops.ReadWord(n+(key>k?4u:0u));}return 0u;
}
// USA 825EE358. Preserve the two virtual admission tests, exact duplicate
// search and three optional owner notifications. Callbacks may change fields;
// repeat reads after notifications. The table insertion is 826B1938.
template<class Ops> bool BindOriginalAttachmentBase(std::uint32_t p,std::uint32_t owner,Ops& ops){
  if(!owner)return false;
  const auto call=[&](std::uint32_t object,std::uint32_t offset,std::uint32_t arg){return ops.CallOriginalAttachmentVirtual(ops.ReadWord(ops.ReadWord(object)+offset),object,arg);};
  if(!(call(owner,236u,p)&255u))return false;
  const auto query=ops.ReadWord(ops.ReadWord(p)+432u);
  const auto table=query==0x82130840u?0u:ops.CallOriginalAttachmentQuery(query,p);
  if(table&&FindOriginalAttachmentEntry(table,owner,ops))return false;
  const auto admit=ops.ReadWord(ops.ReadWord(p)+416u);
  if(admit!=0x8215b630u&&!(ops.CallOriginalAttachmentVirtual(admit,p,owner)&255u))return false;
  ops.SetOwnerReference(p+176u,owner);
  if(ops.ReadWord(p+184u)&0x20000000u)(void)call(owner,220u,p);
  const auto flags=ops.ReadWord(p+184u);
  if(flags&0x80000000u)(void)call(owner,212u,p);
  else if(flags&0x40000000u)(void)call(owner,216u,p);
  if(table)(void)ops.InsertRegistryEntry(table,owner,p,0u);
  const auto ready=ops.ReadWord(ops.ReadWord(p)+412u);
  if(ready!=0x821228b0u)ops.CallOriginalAttachmentReady(ready,p);
  return true;
}
// USA 822F8198 / 821118D0. The outer routine ignores the Boolean
// result of base binding; the final reference and table insert still run.
// owner and p must be live, nonnull objects; allocations must succeed.
template<class Ops> void BindOriginalPushoverAttachment(std::uint32_t p,std::uint32_t owner,Ops& ops){
  ops.WriteWord(p+200u,ops.ReadWord(0x820005a0u));ops.SetOwnerReference(p+192u,owner);
  ops.WriteWord(p+204u,ops.ReadWord(0x820017d4u));ops.WriteByte(p+196u,0u);
  (void)BindOriginalAttachmentBase(p,owner,ops);ops.SetOwnerReference(p+160u,owner);
  const auto key=ops.ReadWord(owner+12u);(void)ops.InsertRegistryEntry(p+208u,key,key,0u);
}
} // namespace hulk::eor::source_fields
