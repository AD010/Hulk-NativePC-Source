#pragma once
#include "eor_original_effect_teardown_composition.h"
#include "eor_original_object_event_registry.h"
#include "eor_original_effect_descriptor_release.h"

namespace hulk::eor::source_fields {
// All scratch regions live and disjoint, including nested callbacks.
// The same source-width registry storage owns both event indexes.
// No synthetic event completion; unknown methods retain original ABI.
struct OriginalEffectEventTeardownScratch {
  OriginalEffectDestroyScratch effect;
  OriginalObjectEventDestroyScratch events;
  std::uint32_t unregister_event;
};
template<class Ops,class Descriptor> std::uint32_t DestroyOriginalEffectInstanceWithEventRegistryAndDescriptor(std::uint32_t p,std::uint32_t flags,OriginalEffectEventTeardownScratch s,Ops& ops,Descriptor release_descriptor){
  const auto world=[&](auto manager,auto object){RemoveOriginalDestroyedWorldObjectNative(manager,object,ops);};
  const auto events=[&](auto object){DestroyOriginalObjectEventsWithRegistry(object,s.events,ops);};
  const auto unregister_event=[&](auto object,auto kind,auto subscriber){UnregisterOriginalObjectEventWithRegistry(object,kind,subscriber,s.unregister_event,ops);};
  return DestroyOriginalEffectInstanceWithDescriptor(p,flags,s.effect,ops,
    [&](auto manager,auto object){QueueOriginalDeferredDisposal(manager,object,ops);},
    [&](auto method,auto object,auto f){if(method==0x82645678u)(void)DestroyOriginalEffectAttachmentWithEvents(object,f,ops,world,events,unregister_event);else ops.CallOriginalEffectVirtualWord(method,object,f);},world,events,release_descriptor);
}
template<class Ops> std::uint32_t DestroyOriginalEffectInstanceWithEventRegistry(std::uint32_t p,std::uint32_t flags,OriginalEffectEventTeardownScratch s,Ops& ops){
  return DestroyOriginalEffectInstanceWithEventRegistryAndDescriptor(p,flags,s,ops,[&](auto token){ops.ReleaseOriginalEffectDescriptor(token);});
}
// All storage is in the same original address domain. Both descriptor
// releases now call the recovered heap and arena paths, not an external
// whole-function callback. Actual synchronization remains caller-owned.
template<class Ops> std::uint32_t DestroyOriginalEffectInstanceWithManagedDescriptors(std::uint32_t p,std::uint32_t flags,OriginalEffectEventTeardownScratch s,Ops& ops){
  return DestroyOriginalEffectInstanceWithEventRegistryAndDescriptor(p,flags,s,ops,[&](auto token){ReleaseOriginalEffectDescriptorNative(token,ops);});
}
} // namespace hulk::eor::source_fields
