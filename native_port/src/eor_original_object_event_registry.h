#pragma once
#include "eor_original_object_event_teardown.h"
#include "eor_original_owner_registry_storage.h"

namespace hulk::eor::source_fields {
// Reuse the existing original-width dual-tree storage implementation.
// The caller supplies the same pool and source-address domain as the
// original object. No independent table or synthetic reference count.
// Callbacks must keep the source object alive and use distinct scratch
// for nested notification or unregistration.
template<class Ops> class OriginalObjectEventRegistryBackend:public OriginalOwnerRegistryStorage<Ops>{
  using U=std::uint32_t;
  Ops& ops;
 public:
  explicit OriginalObjectEventRegistryBackend(Ops& source):OriginalOwnerRegistryStorage<Ops>(source),ops(source){}
  void EraseOriginalEventTreeNode(U table,U node){this->EraseRegistryEntry(table,node);}
  void ClearOriginalEventTree(U table){this->ClearRegistryTable(table);}
  void ReleaseVmValue(U p,U n,U bucket){ops.ReleaseVmValue(p,n,bucket);}
  void ResetOwnerReference(U slot){ops.ResetOwnerReference(slot);}
  void CallOriginalObjectEvent(U method,U listener,U object,U kind){ops.CallOriginalObjectEvent(method,listener,object,kind);}
};
template<class Ops> void DestroyOriginalObjectEventsWithRegistry(std::uint32_t object,OriginalObjectEventDestroyScratch scratch,Ops& ops){
  OriginalObjectEventRegistryBackend<Ops> backend(ops);DestroyOriginalObjectEventsNative(object,scratch,backend);
}
template<class Ops> void UnregisterOriginalObjectEventWithRegistry(std::uint32_t object,std::uint32_t kind,std::uint32_t subscriber,std::uint32_t scratch,Ops& ops){
  OriginalObjectEventRegistryBackend<Ops> backend(ops);UnregisterOriginalObjectEvent(object,kind,subscriber,scratch,backend);
}
} // namespace hulk::eor::source_fields
