#pragma once
#include "eor_anim_weight_update.h"
#include <cstdlib>

inline void TestOriginalAnimationWeightUpdate() {
  using namespace hulk::eor::shared_anim;
  const auto check=[](bool ok){if(!ok)std::abort();};
  unsigned activations=0;
  auto activate=[&](bool enabled){activations=activations*3u+(enabled?2u:1u);};
  TrackWeightState state{0.f,0.f,0.f,0.f,0.f,0.f,1.f,1.f,1.f,1.f,1};
  UpdateTrackWeight(state,1.f,.5f,activate);
  check(state.elapsed112==.5f && state.weight100==.5f && state.mode204==1 && activations==2);
  UpdateTrackWeight(state,1.f,.5f,activate);
  check(state.elapsed112==0.f && state.weight100==1.f && state.mode204==0 && activations==2);
  state.target120=0.f;state.start116=1.f;state.mode204=1;state.elapsed112=0.f;
  UpdateTrackWeight(state,1.f,1.f,activate);
  check(state.weight100==0.f && state.mode204==0 && activations==7);
  check(ApproachTrackWeight(1.f,0.f,0.f,0.f,.5f)==0.f);
  check(ApproachTrackWeight(1.f,0.f,4.f,0.f,.5f)==1.f);
  check(ApproachTrackWeight(1.f,0.f,1.f,1.f,.5f)==1.f);
  state.weight100=.25f;state.target120=.75f;state.parameter104=1.f;state.parameter108=1.f;state.mode204=2;
  UpdateTrackWeight(state,1.f,.5f,activate);
  check(state.weight100==.75f && state.mode204==0 && activations==7);
}
