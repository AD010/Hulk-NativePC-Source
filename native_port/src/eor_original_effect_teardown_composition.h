#pragma once
#include "eor_original_effect_attachment_destruction.h"
#include "eor_original_effect_disposal_composition.h"
#include "eor_original_world_removal.h"

namespace hulk::eor::source_fields {
// Compose the recovered destructor with the actual attachment deleting
// virtual identity, native world unlink and original deferred queue.
// Unknown attachment methods are still dispatched to their own ABI.
// The caller supplies one live source domain and the original pool,
// lock, registry, resource, event, spatial and physics services.
// This is a research composition, not an installed live game hook.
template<class Ops> std::uint32_t DestroyOriginalEffectInstanceWithWorldAndAttachment(std::uint32_t p,std::uint32_t flags,OriginalEffectDestroyScratch s,Ops& ops){
  const auto world=[&](auto manager,auto object){RemoveOriginalDestroyedWorldObjectNative(manager,object,ops);};
  return DestroyOriginalEffectInstanceWithServices(p,flags,s,ops,
    [&](auto manager,auto object){QueueOriginalDeferredDisposal(manager,object,ops);},
    [&](auto method,auto object,auto f){if(method==0x82645678u)(void)DestroyOriginalEffectAttachmentWithWorld(object,f,ops,world);else ops.CallOriginalEffectVirtualWord(method,object,f);},world);
}
} // namespace hulk::eor::source_fields
