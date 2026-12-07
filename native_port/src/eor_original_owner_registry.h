#pragma once
#include "eor_original_owner_registry_storage.h"
#include "eor_original_owner_registry_teardown.h"

namespace hulk::eor::source_fields {
// Combine recovered lifecycle with the native source-width table backend.
// Values supplies stable readable/writable storage and the original
// small-pool allocation contract. Observer must preserve the owner and
// active cursor lifetime. No game vtable dispatch is inferred here.
template<class Values,class Observer> class OriginalOwnerRegistry:public OriginalOwnerRegistryStorage<Values>{
  using U=std::uint32_t;
  Observer& observer_;
 public:
  OriginalOwnerRegistry(Values& values,Observer& observer):OriginalOwnerRegistryStorage<Values>(values),observer_(observer){}
  // 826B3960 (826B39B0 tail entry): unregister mode0 using the address
  // of the slot itself, then clear the slot. A null slot value is a no-op.
  void ResetOwnerReference(U slot){
    if(const auto old=this->ReadWord(slot)){
      UnregisterOriginalOwner(old,0u,slot,*this);this->WriteWord(slot,0u);
    }
  }
  // 826B39B8: even identical assignment resets and re-registers.
  void SetOwnerReference(U slot,U owner){
    ResetOwnerReference(slot);
    if(owner){RegisterOriginalOwner(owner,0u,slot,*this);this->WriteWord(slot,owner);}
  }
  void CallOwnerNotification(U method,U target,U owner,U mode){observer_(method,target,owner,mode);}
};
} // namespace hulk::eor::source_fields
