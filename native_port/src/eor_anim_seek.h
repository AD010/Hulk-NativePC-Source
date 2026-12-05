#pragma once
#include "eor_anim_interval.h"
#include <bit>
#include <cmath>
#include <cstdint>
#include <stdexcept>

namespace hulk::eor::shared_anim {
// USA 826E0040/826E01B8 and 826E14D0/826E1648: far scans use
// integer times, forward ceil(frame), backward trunc(frame), and strict
// comparisons so the boundary belongs to the interval found in the
// direction of the scan. Native checks prevent malformed stream access.
inline std::int32_t OriginalFrameInteger(float v) {
  if(!std::isfinite(v) || v>=2147483648.f || v< -2147483648.f)
    throw std::out_of_range("animation seek frame conversion");
  return static_cast<std::int32_t>(v);
}
template<bool Quaternion> void FindOriginalFarInterval(AnimationInterval& state,
    const AnimationKeyLayout& layout,std::span<const std::uint32_t> words,
    float frame,bool forward,bool restart) {
  if(layout.count<2u || (Quaternion && layout.count>32767u) ||
      state.index>=layout.count-1u || layout.stride>32767u || layout.duration_width>32u)
    throw std::out_of_range("animation seek layout");
  const auto duration=[&](std::uint32_t index){
    const auto pos=std::uint64_t(layout.start)+std::uint64_t(layout.stride)*index;
    if(pos>0x7fffffffu)throw std::out_of_range("animation seek position");
    return ReadAnimationStream(words,static_cast<std::uint32_t>(pos),layout.duration_width);
  };
  const auto target=OriginalFrameInteger(forward?std::ceil(frame):frame);
  const auto signed_word=[](std::uint32_t word){return std::bit_cast<std::int32_t>(word);};
  auto index=state.index;
  auto begin=restart?0u:static_cast<std::uint32_t>(OriginalFrameInteger(state.begin+.5f));
  auto end=restart?0u:static_cast<std::uint32_t>(OriginalFrameInteger(state.end+.5f));
  if(forward){
    if(restart){index=0;begin=0;end=duration(1);}
    while(target>signed_word(end)){
      if(index+2u>=layout.count)throw std::out_of_range("animation seek beyond end");
      begin=end;++index;end+=duration(index+1u);
    }
  }else{
    if(restart){index=layout.count-2u;end=layout.frames-1u;begin=end-duration(index+1u);}
    while(target<signed_word(begin)){
      if(!index)throw std::out_of_range("animation seek before start");
      end=begin;begin-=duration(index);--index;
    }
  }
  state.index=index;state.begin=static_cast<float>(signed_word(begin));state.end=static_cast<float>(signed_word(end));
}
// USA 826E0728/826E1B30. Reset (first/last), near-step and far-scan
// paths preserve original direction and strict threshold 10.0. Tangent
// must evaluate against the updated interval, not its previous bounds.
template<bool Quaternion,class Tangent> void SeekOriginalAnimationInterval(
    AnimationInterval& state,const AnimationKeyLayout& layout,
    std::span<const std::uint32_t> words,const std::array<float,3>& scale,
    const std::array<float,3>& bias,float frame,std::uint8_t& linear,
    std::array<std::array<float,Quaternion?4u:3u>,4>& keys,Tangent& tangent) {
  if(!std::isfinite(frame) || !std::isfinite(state.begin) || !std::isfinite(state.end))
    throw std::out_of_range("nonfinite animation seek");
  const float forward_distance=frame-state.end;
  const float backward_distance=state.begin-frame;
  if(!(forward_distance>0.f) && !(backward_distance>0.f))return;
  const bool forward=forward_distance>0.f;
  const float distance=forward?forward_distance:backward_distance;
  const float remaining=forward?static_cast<float>(std::bit_cast<std::int32_t>(layout.frames-1u))-frame:frame;
  const bool restart=distance>remaining;
  if(distance<10.f){
    if(restart){
      ResetAnimationInterval<Quaternion>(state,layout,words,forward);
      keys=PrepareAnimationInterval<Quaternion>(state,layout,words,scale,bias,tangent);
    }
    const bool move_forward=restart?!forward:forward;
    while(move_forward?frame>state.end:frame<state.begin)
      MoveAnimationInterval<Quaternion>(state,layout,words,scale,bias,frame,move_forward,linear,keys,tangent);
  }else{
    FindOriginalFarInterval<Quaternion>(state,layout,words,frame,restart?!forward:forward,restart);
    linear=0;
    keys=PrepareAnimationInterval<Quaternion>(state,layout,words,scale,bias,tangent);
  }
}
} // namespace hulk::eor::shared_anim
