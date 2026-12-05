#pragma once
#include "eor_anim_transform_math.h"
#include <stdexcept>

namespace hulk::eor::shared_anim {
// USA 825F53EC..825F55D0. Effective weights and sampled deltas have
// already been produced by the preceding track-update instructions.
// Logical state only. The reference vector is the original global
// 82E67EE0 (zero in the mapped image), not a guessed hardcoded default.
inline void AccumulateOriginalAnimationChannelsWithPresence(
    OriginalAnimationVector& translation,OriginalAnimationVector& rotation,
    OriginalAnimationVector sample,float angle,const OriginalAnimationVector& scale,
    float angle_scale,float translation_weight,float angle_weight,
    std::uint32_t flags,unsigned angle_channel,bool replace_translation,bool replace_angle,
    const OriginalAnimationVector& reference,bool translation_present) {
  if(angle_channel>3u)throw std::out_of_range("animation angle channel");
  const bool special=(flags&0x900u)!=0;
  if(translation_present) {
    for(unsigned i=0;i<3u;++i) {
      if(flags&(1u<<i)) {
        if(replace_translation) {
          const float delta=std::fma(sample[i],scale[i],-translation[i]);
          translation[i]=std::fma(delta,translation_weight,translation[i]);
        }else {
          const float scaled=sample[i]*scale[i];
          translation[i]=std::fma(scaled,translation_weight,translation[i]);
        }
      }else if(!special)translation[i]=std::fma(-translation[i],translation_weight,translation[i]);
    }
  }
  if(angle_channel) {
    const auto i=angle_channel-1u;
    if(replace_angle) {
      OriginalAnimationVector target{};target[i]=angle_scale*angle;
      for(unsigned j=0;j<3u;++j) {
        const float difference=target[j]-rotation[j];
        const float scaled=difference*angle_weight;
        rotation[j]+=scaled;
      }
    }else {
      const float scaled=angle_scale*angle_weight;
      rotation[i]=std::fma(scaled,angle,rotation[i]);
    }
  }
  if(!special) {
    if(!translation_present)for(unsigned i=0;i<3u;++i) {
      const float delta=reference[i]-translation[i];
      const float scaled=delta*translation_weight;translation[i]+=scaled;
    }
    if(!angle_channel)for(unsigned i=0;i<3u;++i) {
      const float delta=reference[i]-rotation[i];
      const float scaled=delta*angle_weight;rotation[i]+=scaled;
    }
  }
}
// Convenience for callers with stable channel flags. Real track updates
// must use the group presence captured before sampling/callbacks.
inline void AccumulateOriginalAnimationChannels(
    OriginalAnimationVector& translation,OriginalAnimationVector& rotation,
    OriginalAnimationVector sample,float angle,const OriginalAnimationVector& scale,
    float angle_scale,float translation_weight,float angle_weight,
    std::uint32_t flags,unsigned angle_channel,bool replace_translation,bool replace_angle,
    const OriginalAnimationVector& reference) {
  AccumulateOriginalAnimationChannelsWithPresence(translation,rotation,sample,angle,scale,
      angle_scale,translation_weight,angle_weight,flags,angle_channel,replace_translation,
      replace_angle,reference,(flags&7u)!=0u);
}
} // namespace hulk::eor::shared_anim
