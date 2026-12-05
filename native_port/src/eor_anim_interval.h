#pragma once
#include "eor_anim_key_decode.h"
#include <cmath>

namespace hulk::eor::shared_anim {
// Logical decoder state; original layout is not a native pointer ABI.
// The quaternion index and key count are signed halfwords in the original.
struct AnimationInterval {
  std::uint32_t index;
  float begin,end,last_frame,inverse_duration;
};
struct AnimationKeyLayout {
  std::uint32_t start,stride,count,frames;
  unsigned duration_width,tangent_width,value_width;
};
// USA 826E0330/826E17C0 and 826E03E0/826E1870, before tangent setup.
// Reject malformed native input rather than read outside a bitstream.
// Finite, representable frame count conversion is the supported domain.
template<bool Quaternion> void ResetAnimationInterval(AnimationInterval& state,
    const AnimationKeyLayout& layout,std::span<const std::uint32_t> words,bool last) {
  if(layout.count<2u || (Quaternion && layout.count>32767u) || layout.stride>32767u)
    throw std::out_of_range("animation interval layout");
  const auto index=last?layout.count-2u:0u;
  const auto pos=layout.start+layout.stride*(index+1u);
  const auto duration=ReadAnimationStream(words,pos,layout.duration_width);
  const float end=last?static_cast<float>(std::bit_cast<std::int32_t>(layout.frames-1u)):static_cast<float>(duration);
  float begin=0.f;
  if(last) {
    const float rounded=end+.5f;
    if(!std::isfinite(rounded) || rounded>=2147483648.f || rounded< -2147483648.f)
      throw std::out_of_range("animation frame conversion");
    begin=static_cast<float>(static_cast<std::uint32_t>(static_cast<std::int32_t>(rounded))-duration);
  }
  state.index=index;state.begin=begin;state.end=end;
  if(!(state.last_frame<0.f))state.last_frame=last?end:0.f;
}
// USA 826DFF40/826E13D0. Decode both endpoint keys using recovered
// original arithmetic. Tangent callback is still 826DF830/826E0E70;
// it receives the original side flag, key index and output buffer.
template<bool Quaternion,class Tangent> auto PrepareAnimationInterval(
    AnimationInterval& state,const AnimationKeyLayout& layout,
    std::span<const std::uint32_t> words,const std::array<float,3>& scale,
    const std::array<float,3>& bias,Tangent& tangent) {
  constexpr unsigned size=Quaternion?4u:3u;
  std::array<std::array<float,size>,4> result{};
  const float duration=state.end-state.begin;
  state.inverse_duration=duration==0.f?1.f:1.f/duration;
  const auto decode=[&](std::uint32_t index) {
    const auto pos=layout.start+layout.stride*index+layout.duration_width+layout.tangent_width;
    if constexpr(Quaternion)return DecodeOriginalQuaternionKey(words,pos,layout.value_width,scale[0]);
    else return DecodeOriginalVectorKey(words,pos,layout.value_width,scale,bias);
  };
  result[0]=decode(state.index);
  tangent(true,state.index,result[1]);
  tangent(false,state.index+1u,result[2]);
  result[3]=decode(state.index+1u);
  return result;
}
// USA 826DFBE8/826DFD98 and 826E1038/826E1200. Adjacent moves
// reuse the cached endpoint and recompute tangents only on the cubic path.
// When last_frame is negative the original selects cubic mode.
template<bool Quaternion,class Tangent> void MoveAnimationInterval(
    AnimationInterval& state,const AnimationKeyLayout& layout,
    std::span<const std::uint32_t> words,const std::array<float,3>& scale,
    const std::array<float,3>& bias,float frame,bool forward,std::uint8_t& linear,
    std::array<std::array<float,Quaternion?4u:3u>,4>& keys,Tangent& tangent) {
  if(layout.count<2u || state.index>=layout.count-1u ||
      (forward?state.index+2u>=layout.count:state.index==0u))
    throw std::out_of_range("animation interval move");
  const auto index=forward?state.index+1u:state.index-1u;
  const auto duration=ReadAnimationStream(words,layout.start+layout.stride*(index+1u),layout.duration_width);
  const float boundary=forward?state.end:state.begin;
  const float rounded=boundary+.5f;
  if(!std::isfinite(rounded) || rounded>=2147483648.f || rounded< -2147483648.f)
    throw std::out_of_range("animation frame conversion");
  const auto base=static_cast<std::uint32_t>(static_cast<std::int32_t>(rounded));
  const float other=static_cast<float>(forward?base+duration:base-duration);
  state.index=index;state.begin=forward?boundary:other;state.end=forward?other:boundary;
  const float length=state.end-state.begin;
  state.inverse_duration=length==0.f?1.f:1.f/length;
  if(!(state.last_frame<0.f)) {
    const float distance=forward?frame-state.last_frame:state.last_frame-frame;
    linear=distance<length*0x1.555556p-2f?0u:1u;
  }
  else linear=0u;
  if(!linear) {tangent(true,index,keys[1]);tangent(false,index+1u,keys[2]);}
  if(forward)keys[0]=keys[3];else keys[3]=keys[0];
  const auto pos=layout.start+layout.stride*(forward?index+1u:index)+layout.duration_width+layout.tangent_width;
  auto& result=keys[forward?3u:0u];
  if constexpr(Quaternion)result=DecodeOriginalQuaternionKey(words,pos,layout.value_width,scale[0]);
  else result=DecodeOriginalVectorKey(words,pos,layout.value_width,scale,bias);
}
} // namespace hulk::eor::shared_anim
