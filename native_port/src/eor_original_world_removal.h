#pragma once
#include "eor_original_police_swap.h"
#include "eor_original_effect_resource_loader.h"

namespace hulk::eor::source_fields {
// USA 825E5168, active or deferred circular list unlink. Source links
// must be live and valid. The active cursor is independent of list tail.
template<class Ops> void UnlinkOriginalWorldList(std::uint32_t manager,std::uint32_t p,Ops& ops){
  const bool deferred=(ops.ReadWord(p+16u)&0x20000000u)!=0u;
  const auto list=manager+(deferred?500u:496u);
  if(!deferred&&ops.ReadWord(manager+492u)==p)ops.WriteWord(manager+492u,ops.ReadWord(p+104u));
  const auto previous=ops.ReadWord(p+104u),next=ops.ReadWord(p+100u);
  if(previous)ops.WriteWord(previous+100u,next);else ops.WriteWord(ops.ReadWord(list)+100u,next);
  if(ops.ReadWord(list)==p)ops.WriteWord(list,previous);else ops.WriteWord(next+104u,previous);
}
// USA 825E3918. Concrete spatial removal826D3000 remains an ABI
// service. Preserve flag reads after each operation (callback mutation).
template<class Ops> void RemoveOriginalWorldSpatialEntries(std::uint32_t manager,std::uint32_t p,Ops& ops){
  const auto flags=ops.ReadWord(p+16u);if(!(flags&0x1f000000u))return;
  if(flags&0x08000000u){ops.RemoveOriginalWorldSpatialEntry(manager+108u,ops.ReadWord(p+164u));ops.WriteWord(p+16u,ops.ReadWord(p+16u)&~0x08000000u);}
  if(ops.ReadWord(p+16u)&0x02000000u){ops.RemoveOriginalWorldSpatialEntry(manager+216u,ops.ReadWord(p+168u));ops.WriteWord(p+16u,ops.ReadWord(p+16u)&~0x02000000u);}
}
// USA 826C3B50. Original first matching queue entry, no fallback.
template<class Ops> std::uint32_t FindOriginalWorldQueueNode(std::uint32_t list,std::uint32_t p,Ops& ops){
  for(auto n=ops.ReadWord(list);n;n=ops.ReadWord(n+8u))if(ops.ReadWord(n)==p)return n;
  return 0u;
}
// USA 825E4CC8. Auxiliary per-object tree is cleared only on a queue hit.
template<class Ops> void RemoveOriginalWorldAuxiliary(std::uint32_t manager,std::uint32_t p,Ops& ops){
  const auto list=manager+1824u;
  if(const auto node=FindOriginalWorldQueueNode(list,p,ops)){
    RemoveOriginalEmitterQueueNode(list,node,ops);
    if(const auto children=ops.ReadWord(p+124u))if(const auto tree=ops.ReadWord(children+40u)){
      ops.ClearOriginalObjectTree(tree);ops.ReleaseVmValue(tree,8u,8u);ops.WriteWord(children+40u,0u);
    }
  }
}
// USA 825E5B88. Original membership gate; mandatory activation-node
// lookup succeeds when the flag is set. Synchronous callbacks and
// acyclic child graph required. Concrete spatial, physics and event
// services retain their original ABI. No object pool free here.
template<class Ops> void RemoveOriginalWorldObject(std::uint32_t manager,std::uint32_t p,Ops& ops){
  if(!OriginalSwapMembership(p,ops))return;
  DeactivateOriginalSwapObject(p,ops);
  if(const auto service=ops.ReadWord(manager+1828u))ops.RemoveOriginalWorldPhysicsEntry(service,p);
  UnlinkOriginalWorldList(manager,p,ops);RemoveOriginalWorldSpatialEntries(manager,p,ops);RemoveOriginalWorldAuxiliary(manager,p,ops);
  if(ops.ReadWord(p+16u)&0x80000000u){
    const auto list=manager+504u;RemoveOriginalEmitterQueueNode(list,FindOriginalWorldQueueNode(list,p,ops),ops);
    ops.WriteWord(p+16u,ops.ReadWord(p+16u)&0x7fffffffu);
  }
  if(ops.ReadWord(manager+508u))ops.WriteWord(p+16u,ops.ReadWord(p+16u)|0x40000000u);
  else ops.WriteWord(p+96u,0u);
  ops.CallOriginalWorldDeactivate(ops.ReadWord(ops.ReadWord(p)+388u),p,manager);ops.NotifyOriginalWorldObject(p,4u);
  if(const auto children=ops.ReadWord(p+124u))for(auto child=ops.ReadWord(children);child;child=ops.ReadWord(children+4u)){
    ops.WriteWord(children+4u,ops.ReadWord(child+112u));RemoveOriginalWorldObject(manager,child,ops);
  }
  if(ops.ReadWord(manager+1808u)==p)ops.WriteWord(manager+1808u,0u);
}
// USA 825E6200. Outside an active manager pass, a previously suppressed
// pending object is unlinked only from the deferred list. The other
// suppressed path is a no-op. During the pass this entry does nothing.
template<class Ops> void RemoveOriginalDestroyedWorldObjectNative(std::uint32_t manager,std::uint32_t p,Ops& ops){
  if(ops.ReadWord(manager+508u))return;
  const auto flags=ops.ReadWord(p+16u);
  if(!(flags&0x40000000u)){RemoveOriginalWorldObject(manager,p,ops);return;}
  if(!(flags&0x20000000u))return;
  const auto previous=ops.ReadWord(p+104u),next=ops.ReadWord(p+100u);
  ops.WriteWord(p+16u,flags&~0x20000000u);
  const auto list=manager+500u;
  if(previous)ops.WriteWord(previous+100u,next);else ops.WriteWord(ops.ReadWord(list)+100u,next);
  if(ops.ReadWord(list)==p)ops.WriteWord(list,previous);else ops.WriteWord(next+104u,previous);
}
} // namespace hulk::eor::source_fields
