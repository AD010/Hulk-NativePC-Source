#pragma once
#include "eor_anim_interval.h"
#include <cstdlib>

inline void TestOriginalAnimationInterval() {
  using namespace hulk::eor::shared_anim;
  const auto check=[](bool ok){if(!ok)std::abort();};
  // Four vector keys: duration (3 bits), three unsigned 2-bit values.
  constexpr std::array<std::uint32_t,4> words{0x00e07000u,0,0,0};
  // Explicit duration-only stream, values zero. Durations 0,4,2,6.
  std::array<std::uint32_t,4> stream{};
  stream[0]=(4u<<9u)|(2u<<18u)|(6u<<27u);
  const AnimationKeyLayout layout{0,9,4,13,3,0,2};
  AnimationInterval state{9,7.f,9.f,-1.f,5.f};
  ResetAnimationInterval<false>(state,layout,stream,false);
  check(state.index==0 && state.begin==0.f && state.end==4.f && state.last_frame==-1.f && state.inverse_duration==5.f);
  unsigned calls=0;
  auto tangent=[&](bool first,std::uint32_t index,auto& data){++calls;data.fill(float(index)+(first?1.f:0.f));};
  auto keys=PrepareAnimationInterval<false>(state,layout,stream,{1.f,1.f,1.f},{1.f,2.f,3.f},tangent);
  check(state.inverse_duration==.25f && calls==2 && (keys[0]==std::array<float,3>{1.f,2.f,3.f}) && keys[3]==keys[0]);
  std::uint8_t linear=1;
  MoveAnimationInterval<false>(state,layout,stream,{1.f,1.f,1.f},{1.f,2.f,3.f},4.f,true,linear,keys,tangent);
  check(state.index==1 && state.begin==4.f && state.end==6.f && state.inverse_duration==.5f && linear==0 && calls==4);
  state.last_frame=5.f;
  MoveAnimationInterval<false>(state,layout,stream,{1.f,1.f,1.f},{1.f,2.f,3.f},12.f,true,linear,keys,tangent);
  check(state.index==2 && state.begin==6.f && state.end==12.f && linear==1 && calls==4);
  MoveAnimationInterval<false>(state,layout,stream,{1.f,1.f,1.f},{1.f,2.f,3.f},4.9f,false,linear,keys,tangent);
  check(state.index==1 && state.begin==4.f && state.end==6.f && linear==0 && calls==6);
  ResetAnimationInterval<false>(state,layout,stream,true);
  check(state.index==2 && state.begin==6.f && state.end==12.f && state.last_frame==12.f);
  bool rejected=false;
  try{MoveAnimationInterval<false>(state,layout,stream,{},{},12.f,true,linear,keys,tangent);}catch(const std::out_of_range&){rejected=true;}
  check(rejected);
  const AnimationKeyLayout flat{0,9,2,1,3,0,2};
  ResetAnimationInterval<false>(state,flat,words,false);
  std::array<std::uint32_t,4> zeros{};
  ResetAnimationInterval<false>(state,flat,zeros,false);
  keys=PrepareAnimationInterval<false>(state,flat,zeros,{},{},tangent);
  check(state.inverse_duration==1.f);
}
