#pragma once
#include "eor_original_effect_creation.h"
#include "eor_original_effect_resource_loader.h"
#include "eor_original_effect_bounds.h"

namespace hulk::eor::source_fields {
// Original source-width scratch regions: 16/64/64/8/40 bytes.
// All regions must be live, disjoint from each other and request/game
// objects, and exclusive through synchronous callbacks (including nested
// creation). Remaining manager/virtual/animation/pool services must
// implement the recovered ABI; no live hook or synthetic success here.
struct OriginalEffectCompositionScratch {OriginalEffectCreateScratch create;std::uint32_t loader,bounds;};
template<class Ops> std::uint32_t CreateOriginalEffectComposed(std::uint32_t req,OriginalEffectCompositionScratch s,Ops& ops){
  return CreateOriginalEffectWithResource(req,s.create,ops,
    [&](auto manager,auto p){RegisterOriginalWorldObject(manager,p,ops);},
    [&](auto matrix,auto pos,auto dir){BuildOriginalEffectMatrixNative(matrix,pos,dir,ops);},
    [&](auto p,auto owner,auto key,auto flag,bool indexed){AttachOriginalEffectWithBounds(p,owner,key,flag,indexed,ops,[&](auto effect){UpdateOriginalEffectBoundsNative(effect,s.bounds,ops);});},
    [&](auto p,auto id){LoadOriginalEffectResourceNative(p,id,s.loader,ops);});
}
} // namespace hulk::eor::source_fields
