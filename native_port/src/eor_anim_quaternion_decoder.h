#pragma once
#include "eor_anim_seek.h"
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <span>
#include <stdexcept>

namespace hulk::eor::shared_anim {
using AnimationQuaternion=std::array<float,4>;
// USA 826E0A80. The component order is the original decoder's order.
// No shortest-arc sign correction is performed by this original method.
inline AnimationQuaternion OriginalQuaternionLerp(const AnimationQuaternion& a,
    const AnimationQuaternion& b,float t) noexcept {
  AnimationQuaternion out{};
  for(unsigned i=0;i<4;++i){const float difference=b[i]-a[i];const float scaled=difference*t;out[i]=a[i]+scaled;}
  return out;
}
// USA 82362908 via 82A0B6AC. FP32 squared component 1, then fused
// components 0,2,3. The original zero-length fallback is {0,0,0,1},
// even though the compressed-key decoder uses WXYZ internally.
inline AnimationQuaternion NormalizeOriginalQuaternion(AnimationQuaternion q) noexcept {
  const float square=q[1]*q[1];
  const float a=std::fma(q[0],q[0],square);
  const float b=std::fma(q[2],q[2],a);
  const float sum=std::fma(q[3],q[3],b);
  const float length=std::sqrt(sum);
  if(length==0.f)return {0.f,0.f,0.f,1.f};
  const float reciprocal=1.f/length;
  for(auto& value:q)value=value*reciprocal;
  return q;
}
// USA 826C5C08: raw lerp followed by the original normalization leaf.
inline AnimationQuaternion OriginalQuaternionNlerp(const AnimationQuaternion& a,
    const AnimationQuaternion& b,float t) noexcept {
  return NormalizeOriginalQuaternion(OriginalQuaternionLerp(a,b,t));
}
struct QuaternionTangentRecord {
  AnimationQuaternion value{};
  std::uint32_t time=0;
  float parameter=0.f;
};
// USA 826E0C58. The original neighbor record is 24 bytes, with
// unsigned time and signed quantized parameter after the four floats.
inline void GatherOriginalQuaternionNeighbors(const AnimationInterval& state,
    const AnimationKeyLayout& layout,std::span<const std::uint32_t> words,
    float scale,float tangent_scale,std::int32_t requested,
    std::span<QuaternionTangentRecord,3> out) {
  if(layout.count<2u || layout.count>32767u || state.index>=layout.count ||
      requested< -1 || requested>=static_cast<std::int32_t>(layout.count)-1 ||
      layout.stride>32767u || layout.duration_width>32u || layout.tangent_width>32u || layout.value_width>32u)
    throw std::out_of_range("rotation tangent layout");
  const auto position=[&](std::uint32_t index){
    const auto pos=std::uint64_t(layout.start)+std::uint64_t(layout.stride)*index;
    if(pos+layout.duration_width+layout.tangent_width+3u*layout.value_width+1u>0x7fffffffu)
      throw std::out_of_range("rotation tangent position");
    return static_cast<std::uint32_t>(pos);
  };
  const auto duration=[&](std::uint32_t index){return ReadAnimationStream(words,position(index),layout.duration_width);};
  auto time=static_cast<std::uint32_t>(OriginalFrameInteger(state.begin+.5f));
  auto current=state.index;
  const auto start=static_cast<std::uint32_t>(requested<0?0:requested);
  while(current>start){time-=duration(current);--current;}
  while(current<start){++current;time+=duration(current);}
  const unsigned dest=requested<0?1u:0u;
  const unsigned count=requested<0 || start==layout.count-2u?2u:3u;
  for(unsigned j=0;j<count;++j){
    const auto index=start+j;
    if(j)time+=duration(index);
    const auto pos=position(index)+layout.duration_width;
    auto& record=out[dest+j];record.time=time;
    record.parameter=layout.tangent_width?static_cast<float>(DecodeSignedAnimationField(words,pos,layout.tangent_width))*tangent_scale:0.f;
    record.value=DecodeOriginalQuaternionKey(words,pos+layout.tangent_width,layout.value_width,scale);
  }
}
// USA 826E0E70, using actual original normalized lerp operations.
// Side 2 returns a key; one-sided endpoints use their adjacent key.
inline AnimationQuaternion OriginalQuaternionTangent(const AnimationInterval& state,
    const AnimationKeyLayout& layout,std::span<const std::uint32_t> words,
    float scale,float tangent_scale,unsigned side,std::uint32_t index) {
  if(layout.count<2u || layout.count>32767u || index>=layout.count || side>2u || layout.stride>32767u ||
      layout.duration_width>32u || layout.tangent_width>32u || layout.value_width>32u)
    throw std::out_of_range("rotation tangent key");
  if(side==2u){
    const auto pos=std::uint64_t(layout.start)+std::uint64_t(layout.stride)*index+layout.duration_width+layout.tangent_width;
    if(pos+3u*layout.value_width+1u>0x7fffffffu)throw std::out_of_range("rotation key position");
    return DecodeOriginalQuaternionKey(words,static_cast<std::uint32_t>(pos),layout.value_width,scale);
  }
  std::array<QuaternionTangentRecord,3> records{};
  GatherOriginalQuaternionNeighbors(state,layout,words,scale,tangent_scale,static_cast<std::int32_t>(index)-1,records);
  const auto& prev=records[0];const auto& here=records[1];const auto& next=records[2];
  const auto dt0=here.time-prev.time,dt1=next.time-here.time;
  if(!index || !dt0)return OriginalQuaternionNlerp(here.value,next.value,(here.parameter+1.f)*.5f);
  if(index==layout.count-1u || !dt1)return OriginalQuaternionNlerp(here.value,prev.value,(1.f-here.parameter)*.5f);
  const auto a=OriginalQuaternionNlerp(here.value,prev.value,(here.parameter+1.f)*-.5f);
  const auto b=OriginalQuaternionNlerp(here.value,next.value,(1.f-here.parameter)*.5f);
  const auto mid=OriginalQuaternionNlerp(a,b,.5f);
  const float ratio=static_cast<float>(std::bit_cast<std::int32_t>(side?dt1:dt0))/static_cast<float>(std::bit_cast<std::int32_t>(dt0+dt1));
  const float directed=ratio*(side?-1.f:1.f);
  return OriginalQuaternionNlerp(here.value,mid,directed*-2.f);
}
struct OriginalQuaternionDecoderState {
  AnimationInterval interval{};
  std::uint8_t linear=0;
  std::array<AnimationQuaternion,4> keys{};
};
inline void InitializeOriginalQuaternionDecoder(OriginalQuaternionDecoderState& decoder,
    const AnimationKeyLayout& layout,std::span<const std::uint32_t> words,float scale,float tangent_scale) {
  decoder.linear=0;decoder.interval.last_frame=-1.f;
  ResetAnimationInterval<true>(decoder.interval,layout,words,false);
  auto tangent=[&](bool side,std::uint32_t index,auto& out){
    out=OriginalQuaternionTangent(decoder.interval,layout,words,scale,tangent_scale,side?1u:0u,index);
  };
  decoder.keys=PrepareAnimationInterval<true>(decoder.interval,layout,words,{scale,0.f,0.f},{},tangent);
}
// USA 826E1CC8. The cubic path uses three unnormalized lerps and a
// final normalized lerp; linear mode uses one normalized lerp.
inline AnimationQuaternion SampleOriginalQuaternionDecoder(OriginalQuaternionDecoderState& decoder,
    const AnimationKeyLayout& layout,std::span<const std::uint32_t> words,float scale,float tangent_scale,float frame) {
  if(!std::isfinite(frame) || frame<0.f || frame>static_cast<float>(std::bit_cast<std::int32_t>(layout.frames-1u)))
    throw std::out_of_range("rotation decoder frame");
  auto tangent=[&](bool side,std::uint32_t index,auto& out){
    out=OriginalQuaternionTangent(decoder.interval,layout,words,scale,tangent_scale,side?1u:0u,index);
  };
  SeekOriginalAnimationInterval<true>(decoder.interval,layout,words,{scale,0.f,0.f},{},frame,decoder.linear,decoder.keys,tangent);
  const float t=(frame-decoder.interval.begin)*decoder.interval.inverse_duration;
  decoder.interval.last_frame=frame;
  const auto& k=decoder.keys;
  if(decoder.linear)return OriginalQuaternionNlerp(k[0],k[3],t);
  const auto mid=OriginalQuaternionLerp(k[1],k[2],t);
  const auto a=OriginalQuaternionLerp(k[0],mid,t);
  const auto b=OriginalQuaternionLerp(mid,k[3],t);
  return OriginalQuaternionNlerp(a,b,t);
}
} // namespace hulk::eor::shared_anim
