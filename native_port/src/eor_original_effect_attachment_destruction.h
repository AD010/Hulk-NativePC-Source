#pragma once
#include "eor_original_effect_destruction.h"

namespace hulk::eor::source_fields {
// USA 825EE300. Known null table thunk82130840 is recovered; other
// virtual432 identities preserve the original service boundary.
template<class Ops> void UnregisterOriginalAttachmentBase(std::uint32_t p,Ops& ops){
  if(!ops.ReadWord(p+176u))return;
  const auto method=ops.ReadWord(ops.ReadWord(p)+432u);
  const auto table=method==0x82130840u?0u:ops.CallOriginalAttachmentQuery(method,p);
  if(table)ops.EraseOriginalAttachmentEntry(table,ops.ReadWord(p+176u));
}
// USA 82644D00. Event kind zero removes the effect's reference event,
// then the index and owner reference. Reload the effect after callback.
template<class Ops,class Unregister> void UnlinkOriginalEffectAttachmentWithEvent(std::uint32_t p,Ops& ops,Unregister unregister_event){
  if(const auto effect=ops.ReadWord(p+192u)){
    unregister_event(effect,0u,p);
    ops.EraseOriginalAttachmentEntry(0x82e7900cu,ops.ReadWord(p+192u));
    ops.SetOwnerReference(p+192u,0u);
  }
}
template<class Ops> void UnlinkOriginalEffectAttachment(std::uint32_t p,Ops& ops){
  UnlinkOriginalEffectAttachmentWithEvent(p,ops,[&](auto effect,auto kind,auto){ops.UnregisterOriginalEffectEvent(effect,kind);});
}
// USA 825EE240. Owner virtual232 precedes the flag reload. Slot408
// of the restored base vtable is the verified literal blr825EE5F0.
// Other virtual identities are explicit services, not assumed no-ops.
template<class Ops> void DetachOriginalAttachmentBase(std::uint32_t p,Ops& ops){
  if(const auto owner=ops.ReadWord(p+176u)){
    if(ops.ReadWord(p+184u)&0x20000000u)
      ops.CallOriginalAttachmentVirtual(ops.ReadWord(ops.ReadWord(owner)+232u),owner,p);
    const auto flags=ops.ReadWord(p+184u);
    if(flags&0xc0000000u){
      const auto current=ops.ReadWord(p+176u);
      ops.CallOriginalAttachmentVirtual(ops.ReadWord(ops.ReadWord(current)+(flags&0x80000000u?224u:228u)),current,p);
    }
    ops.SetOwnerReference(p+176u,0u);
    const auto method=ops.ReadWord(ops.ReadWord(p)+408u);
    if(method!=0x825ee5f0u)ops.CallOriginalAttachmentDetached(method,p);
  }
}
// USA 82645618/82645678 and 825EE4B8. Event index removal and base
// manager teardown remain explicit. The deleting flag controls only
// final 352/34 release. Valid live objects and synchronous callbacks.
template<class Ops,class World,class Events,class Unregister> std::uint32_t DestroyOriginalEffectAttachmentWithEvents(std::uint32_t p,std::uint32_t flags,Ops& ops,World world,Events events,Unregister unregister_event){
  ops.WriteWord(p,0x8206b770u);ops.WriteWord(p+8u,0x8206b764u);
  UnregisterOriginalAttachmentBase(p,ops);UnlinkOriginalEffectAttachmentWithEvent(p,ops,unregister_event);
  ops.ResetOwnerReference(p+192u);
  ops.WriteWord(p,0x82068480u);ops.WriteWord(p+8u,0x82068474u);
  DetachOriginalAttachmentBase(p,ops);ops.ResetOwnerReference(p+176u);
  DestroyOriginalEffectObjectBaseWithEvents(p,ops,world,events);
  if(flags&1u)ops.ReleaseVmValue(p,352u,34u);
  return p;
}
template<class Ops,class World> std::uint32_t DestroyOriginalEffectAttachmentWithWorld(std::uint32_t p,std::uint32_t flags,Ops& ops,World world){
  return DestroyOriginalEffectAttachmentWithEvents(p,flags,ops,world,[&](auto object){ops.DestroyOriginalObjectEvents(object);},
    [&](auto effect,auto kind,auto){ops.UnregisterOriginalEffectEvent(effect,kind);});
}
template<class Ops> std::uint32_t DestroyOriginalEffectAttachment(std::uint32_t p,std::uint32_t flags,Ops& ops){
  return DestroyOriginalEffectAttachmentWithWorld(p,flags,ops,[&](auto manager,auto object){ops.RemoveOriginalDestroyedWorldObject(manager,object);});
}
} // namespace hulk::eor::source_fields
