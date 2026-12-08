#pragma once
#include "eor_original_effect_resource_loader.h"
#include <bit>

namespace hulk::eor::source_fields {
// USA 825D2C68. Virtual12 is a no-op for the original effect component,
// but the original dispatches it. The destruction queue owns the block.
template<class Ops,class Queue> void QueueOriginalEffectComponentDisposalWith(std::uint32_t p,Ops& ops,Queue queue){
  if(!p)return;
  ops.CallOriginalEmitterDestroy(ops.ReadWord(ops.ReadWord(p)+12u),p);
  ops.WriteByte(p+4u,1u);
  queue(ops.ReadWord(0x82e680c0u),p);
}
template<class Ops> void QueueOriginalEffectComponentDisposal(std::uint32_t p,Ops& ops){
  QueueOriginalEffectComponentDisposalWith(p,ops,[&](auto manager,auto node){ops.QueueOriginalEmitterDestruction(manager,node);});
}
// USA 825BDD00. Preserve the order of parent/children, sound, world,
// auxiliary storage, global tree and reference teardown. Event teardown
// 826C9938 and concrete manager/index operations remain explicit.
template<class Ops,class World,class Events> void DestroyOriginalEffectObjectBaseWithEvents(std::uint32_t p,Ops& ops,World world,Events events){
  const auto parent=ops.ReadWord(p+116u);
  ops.WriteWord(p,0x82063538u);ops.WriteWord(p+8u,0x82063530u);
  if(parent)ops.RemoveOriginalDestroyedChild(parent,p);
  if(ops.ReadWord(p+124u)){
    ops.DestroyOriginalObjectChildren(p);
    if(const auto resource=ops.ReadWord(ops.ReadWord(p+124u)+8u))ops.UnlinkOriginalObjectResource(resource,p);
    if(const auto properties=ops.ReadWord(p+124u)){
      ops.DestroyOriginalObjectProperties(properties);ops.ReleaseVmValue(properties,88u,35u);
    }
    ops.WriteWord(p+124u,0u);
  }
  if(const auto sound=ops.ReadWord(0x82e67fb8u))ops.RemoveOriginalObjectSound(sound,p);
  if(const auto manager=ops.ReadWord(p+96u))world(manager,p);
  if(const auto a=ops.ReadWord(p+164u))ops.ReleaseVmValue(a,64u,11u);
  if(const auto a=ops.ReadWord(p+168u))ops.ReleaseVmValue(a,64u,11u);
  ops.ClearOriginalObjectTree(0x82e67b5cu);
  ops.WriteWord(0x82e67b50u,ops.ReadWord(0x82e67b50u)-1u);
  ops.ResetOwnerReference(p+160u);ops.WriteWord(p+8u,0x8206350cu);
  events(p);
}
template<class Ops,class World> void DestroyOriginalEffectObjectBaseWithWorld(std::uint32_t p,Ops& ops,World world){
  DestroyOriginalEffectObjectBaseWithEvents(p,ops,world,[&](auto object){ops.DestroyOriginalObjectEvents(object);});
}
template<class Ops> void DestroyOriginalEffectObjectBase(std::uint32_t p,Ops& ops){
  DestroyOriginalEffectObjectBaseWithWorld(p,ops,[&](auto manager,auto object){ops.RemoveOriginalDestroyedWorldObject(manager,object);});
}
// USA 82644D60, attachment-table erase precedes virtual24. A temporary
// reference keeps the original registry semantics during callbacks.
template<class Ops,class Delete> void RemoveOriginalEffectAttachmentWithDelete(std::uint32_t slot,Ops& ops,Delete dispose){
  if(const auto node=FindOriginalAttachmentEntry(0x82e7900cu,ops.ReadWord(slot),ops)){
    const auto p=ops.ReadWord(node+24u);
    ops.EraseOriginalAttachmentEntry(0x82e7900cu,ops.ReadWord(slot));
    if(p)dispose(ops.ReadWord(ops.ReadWord(p)+24u),p,1u);
  }
  ops.ResetOwnerReference(slot);
}
template<class Ops> void RemoveOriginalEffectAttachment(std::uint32_t slot,Ops& ops){
  RemoveOriginalEffectAttachmentWithDelete(slot,ops,[&](auto method,auto p,auto flags){ops.CallOriginalEffectVirtualWord(method,p,flags);});
}
// USA 8261C9A8, specialized 825BA9B0 with max-finite source radius.
// Preserve the original bit5 write conditional on bit4.
// scratch is one exclusive 4-byte original reference slot.
template<class Ops,class Delete> void DetachOriginalEffectInstanceWithDelete(std::uint32_t p,std::uint32_t scratch,Ops& ops,Delete dispose){
  const auto flag=ops.ReadByte(p+192u);if(flag&16u)ops.WriteByte(p+192u,flag|32u);
  ops.CallOriginalEffectVirtualWord(ops.ReadWord(ops.ReadWord(p)+184u),p,32u);
  const auto max=ops.ReadWord(0x820006e4u),flags=ops.ReadWord(p+16u),old=ops.ReadWord(p+152u);
  bool linked=false;
  if(!(flags&0x40000000u))if(const auto manager=ops.ReadWord(p+96u)){ops.UpdateOriginalEffectRadius(manager,p,max);linked=true;}
  if(!linked)ops.WriteWord(p+152u,ops.ReadWord(0x820006e4u));
  if(std::bit_cast<float>(old)!=std::bit_cast<float>(ops.ReadWord(p+152u)))ops.NotifyOriginalEffectObject(p,6u);
  ops.SetOwnerReference(p+160u,0u);ops.WriteWord(scratch,0u);ops.SetOwnerReference(scratch,p);
  RemoveOriginalEffectAttachmentWithDelete(scratch,ops,dispose);ops.WriteByte(p+192u,ops.ReadByte(p+192u)&191u);
}
template<class Ops> void DetachOriginalEffectInstance(std::uint32_t p,std::uint32_t scratch,Ops& ops){
  DetachOriginalEffectInstanceWithDelete(p,scratch,ops,[&](auto method,auto object,auto flags){ops.CallOriginalEffectVirtualWord(method,object,flags);});
}
struct OriginalEffectDestroyScratch {std::uint32_t reference,loader;};
// USA 8261E498 and deleting wrapper8261F388. The low bit of flags
// controls only final pool release. Calls must be synchronous; valid
// live object, list head and disjoint 4/8-byte scratch required.
// 826BA128 descriptor release and concrete object services remain explicit.
template<class Ops,class Queue,class Delete,class World,class Events,class Descriptor> std::uint32_t DestroyOriginalEffectInstanceWithDescriptor(std::uint32_t p,std::uint32_t flags,OriginalEffectDestroyScratch s,Ops& ops,Queue queue,Delete dispose,World world,Events events,Descriptor release_descriptor){
  const auto count=ops.ReadWord(0x82e77c2cu);
  ops.WriteWord(p,0x820692e8u);ops.WriteWord(p+8u,0x820692e0u);ops.WriteWord(0x82e77c2cu,count-1u);
  // 826C01C8 is a literal blr.
  const auto active=ops.ReadByte(p+192u);
  if(active&128u){const auto n=ops.ReadWord(0x82e77c38u);ops.WriteByte(p+192u,active&127u);ops.WriteWord(0x82e77c38u,n-1u);}
  if(const auto component=ops.ReadWord(p+176u)){QueueOriginalEffectComponentDisposalWith(component,ops,queue);ops.WriteWord(p+176u,0u);}
  release_descriptor(ops.ReadWord(p+424u));
  for(auto i:{424u,432u,428u})ops.WriteWord(p+i,0u);
  DetachOriginalEffectInstanceWithDelete(p,s.reference,ops,dispose);ClearOriginalEffectAnimation(p,ops);
  LoadOriginalEffectResourceWithQueue(p,0u,s.loader,ops,queue);ops.ReleaseVmValue(ops.ReadWord(p+224u),4u,4u);
  release_descriptor(ops.ReadWord(p+424u));
  for(auto i:{424u,432u,428u})ops.WriteWord(p+i,0u);
  ops.WriteWord(p+412u,0x820104e0u);ops.WriteWord(p+400u,0x820104e0u);
  DestroyOriginalEffectObjectBaseWithEvents(p,ops,world,events);
  if(flags&1u)ops.ReleaseVmValue(p,448u,24u);
  return p;
}
template<class Ops,class Queue,class Delete,class World,class Events> std::uint32_t DestroyOriginalEffectInstanceWithEvents(std::uint32_t p,std::uint32_t flags,OriginalEffectDestroyScratch s,Ops& ops,Queue queue,Delete dispose,World world,Events events){
  return DestroyOriginalEffectInstanceWithDescriptor(p,flags,s,ops,queue,dispose,world,events,[&](auto token){ops.ReleaseOriginalEffectDescriptor(token);});
}
template<class Ops,class Queue,class Delete,class World> std::uint32_t DestroyOriginalEffectInstanceWithServices(std::uint32_t p,std::uint32_t flags,OriginalEffectDestroyScratch s,Ops& ops,Queue queue,Delete dispose,World world){
  return DestroyOriginalEffectInstanceWithEvents(p,flags,s,ops,queue,dispose,world,[&](auto object){ops.DestroyOriginalObjectEvents(object);});
}
template<class Ops,class Queue> std::uint32_t DestroyOriginalEffectInstanceWithQueue(std::uint32_t p,std::uint32_t flags,OriginalEffectDestroyScratch s,Ops& ops,Queue queue){
  return DestroyOriginalEffectInstanceWithServices(p,flags,s,ops,queue,
    [&](auto method,auto object,auto f){ops.CallOriginalEffectVirtualWord(method,object,f);},
    [&](auto manager,auto object){ops.RemoveOriginalDestroyedWorldObject(manager,object);});
}
template<class Ops> std::uint32_t DestroyOriginalEffectInstance(std::uint32_t p,std::uint32_t flags,OriginalEffectDestroyScratch s,Ops& ops){
  return DestroyOriginalEffectInstanceWithQueue(p,flags,s,ops,[&](auto manager,auto node){ops.QueueOriginalEmitterDestruction(manager,node);});
}
} // namespace hulk::eor::source_fields
