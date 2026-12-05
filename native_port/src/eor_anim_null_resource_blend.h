#pragma once
#include "eor_anim_transform_math.h"

namespace hulk::eor::shared_anim {
// USA 825F560C..825F5774. Logical snapshot of the null-resource blend.
// The persistent owner accumulators are cleared only when +206 is set.
// Both output groups use +207 for forced full weight, even rotation.
// Keep divide/multiply/add separate as in the PPC instructions.
struct OriginalNullResourceBlendState {
  OriginalAnimationVector persistent_translation, persistent_rotation;
  float translation_weight,rotation_weight;
};
inline float BlendOriginalNullResourceTrack(OriginalNullResourceBlendState& state,
    OriginalAnimationVector& translation,OriginalAnimationVector& rotation,
    const OriginalAnimationVector& scale,float rotation_scale,float weight,
    const float* track_multiplier,const float* owner_multiplier,
    bool enabled,bool full_weight) noexcept {
  if(!enabled)return weight;
  if(track_multiplier)weight*=*track_multiplier;
  if(owner_multiplier)weight=*owner_multiplier*weight;
  const float blend=full_weight?1.f:weight;
  if(state.translation_weight!=0.f) {
    const float reciprocal=1.f/state.translation_weight;
    for(unsigned i=0;i<3u;++i) {
      const float normal=state.persistent_translation[i]*reciprocal;
      const float target=scale[i]*normal;
      const float difference=target-translation[i];
      const float scaled=difference*blend;
      translation[i]+=scaled;
    }
  }
  if(state.rotation_weight!=0.f) {
    const float ratio=rotation_scale/state.rotation_weight;
    for(unsigned i=0;i<3u;++i) {
      const float target=ratio*state.persistent_rotation[i];
      const float difference=target-rotation[i];
      const float scaled=difference*blend;
      rotation[i]+=scaled;
    }
  }
  state.persistent_translation={};state.persistent_rotation={};
  state.translation_weight=state.rotation_weight=0.f;
  return weight;
}
} // namespace hulk::eor::shared_anim
