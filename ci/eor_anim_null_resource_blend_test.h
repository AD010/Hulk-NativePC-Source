#pragma once
#include "eor_anim_null_resource_blend.h"
#include <cstdlib>

inline void TestOriginalNullResourceBlend() {
  using namespace hulk::eor::shared_anim;
  const auto check=[](bool ok){if(!ok)std::abort();};
  const OriginalNullResourceBlendState initial{{2.f,4.f,6.f},{6.f,12.f,18.f},2.f,3.f};
  auto state=initial;
  OriginalAnimationVector translation{1.f,1.f,1.f},rotation{2.f,2.f,2.f},scale{2.f,3.f,4.f};
  const float track_multiplier=.5f,owner_multiplier=.5f;
  BlendOriginalNullResourceTrack(state,translation,rotation,scale,2.f,.5f,&track_multiplier,&owner_multiplier,false,true);
  check(state.persistent_translation==initial.persistent_translation && state.translation_weight==2.f && translation[0]==1.f);
  BlendOriginalNullResourceTrack(state,translation,rotation,scale,2.f,.5f,&track_multiplier,&owner_multiplier,true,true);
  check((translation==OriginalAnimationVector{2.f,6.f,12.f}));
  check((rotation==OriginalAnimationVector{4.f,8.f,12.f}));
  check(state.persistent_translation==OriginalAnimationVector{} && state.persistent_rotation==OriginalAnimationVector{} && state.translation_weight==0.f && state.rotation_weight==0.f);
  state=initial;translation={};rotation={};
  BlendOriginalNullResourceTrack(state,translation,rotation,scale,2.f,.5f,&track_multiplier,&owner_multiplier,true,false);
  check((translation==OriginalAnimationVector{.25f,.75f,1.5f}));
  check((rotation==OriginalAnimationVector{.5f,1.f,1.5f}));
  state=initial;state.translation_weight=0.f;state.rotation_weight=-0.f;
  BlendOriginalNullResourceTrack(state,translation,rotation,scale,2.f,.5f,nullptr,nullptr,true,true);
  check((translation==OriginalAnimationVector{.25f,.75f,1.5f}));
  check((rotation==OriginalAnimationVector{.5f,1.f,1.5f}));
  check(state.persistent_translation==OriginalAnimationVector{} && state.persistent_rotation==OriginalAnimationVector{});
}
