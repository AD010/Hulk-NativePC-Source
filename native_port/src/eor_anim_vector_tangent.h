#pragma once
#include "eor_anim_interval.h"
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <span>
#include <stdexcept>

namespace hulk::eor::shared_anim {
struct VectorTangentRecord {
  std::array<float,3> value{};
  std::uint32_t time=0;
  float parameter=0.f;
};
// USA 826DF5E0. Original gather writes three 20-byte records, except
// at count-2 (two records). For requested -1 it shifts the destination
// one record forward and reads two keys starting at zero. Preserve
// this access pattern and untouched records.
inline void GatherOriginalVectorNeighbors(const AnimationInterval& state,
    const AnimationKeyLayout& layout,std::span<const std::uint32_t> words,
    const std::array<float,3>& scale,const std::array<float,3>& bias,
    float tangent_scale,std::int32_t requested,std::span<VectorTangentRecord,4> out) {
  if(layout.count<2u || layout.count>0xfffffu || state.index>=layout.count ||
      requested< -1 || requested>=static_cast<std::int32_t>(layout.count)-1 ||
      layout.stride>32767u || layout.duration_width>32u ||
      layout.tangent_width>32u || layout.value_width>32u)
    throw std::out_of_range("vector tangent layout");
  const auto position=[&](std::uint32_t index){
    const auto pos=std::uint64_t(layout.start)+std::uint64_t(layout.stride)*index;
    if(pos+layout.duration_width+layout.tangent_width+3u*layout.value_width>0x7fffffffu)
      throw std::out_of_range("vector tangent position");
    return static_cast<std::uint32_t>(pos);
  };
  const auto duration=[&](std::uint32_t index){return ReadAnimationStream(words,position(index),layout.duration_width);};
  const float rounded=state.begin+.5f;
  if(!std::isfinite(rounded) || rounded>=2147483648.f || rounded< -2147483648.f)
    throw std::out_of_range("vector tangent frame conversion");
  auto time=static_cast<std::uint32_t>(static_cast<std::int32_t>(rounded));
  auto current=state.index;
  const auto start=static_cast<std::uint32_t>(requested<0?0:requested);
  while(current>start){time-=duration(current);--current;}
  while(current<start){++current;time+=duration(current);}
  const unsigned dest=requested<0?1u:0u;
  const unsigned n=requested<0 || start==layout.count-2u?2u:3u;
  for(unsigned j=0;j<n;++j){
    const auto index=start+j;
    if(j)time+=duration(index);
    const auto pos=position(index)+layout.duration_width;
    auto& record=out[dest+j];
    record.time=time;
    record.parameter=layout.tangent_width?static_cast<float>(DecodeSignedAnimationField(words,pos,layout.tangent_width))*tangent_scale:0.f;
    record.value=DecodeOriginalVectorKey(words,pos+layout.tangent_width,layout.value_width,scale,bias);
  }
}
// USA 826DF830. Side 2 is the decoded key, not a derivative. Side 0
// selects previous duration, side 1 next duration for an interior key.
// One-sided endpoints use either a plain difference or a recursively
// obtained adjacent tangent. Keep separate FP32 operations.
inline std::array<float,3> OriginalVectorTangent(const AnimationInterval& state,
    const AnimationKeyLayout& layout,std::span<const std::uint32_t> words,
    const std::array<float,3>& scale,const std::array<float,3>& bias,
    float tangent_scale,unsigned side,std::uint32_t index,unsigned depth=0u) {
  if(depth>8u || layout.count<2u || index>=layout.count || side>2u || layout.stride>32767u ||
      layout.duration_width>32u || layout.tangent_width>32u || layout.value_width>32u)
    throw std::out_of_range("vector tangent key");
  const auto position=[&](std::uint32_t key){
    const auto pos=std::uint64_t(layout.start)+std::uint64_t(layout.stride)*key;
    if(pos+layout.duration_width+layout.tangent_width+3u*layout.value_width>0x7fffffffu)
      throw std::out_of_range("vector tangent position");
    return static_cast<std::uint32_t>(pos);
  };
  if(side==2u)return DecodeOriginalVectorKey(words,position(index)+layout.duration_width+layout.tangent_width,layout.value_width,scale,bias);
  std::array<VectorTangentRecord,4> records{};
  GatherOriginalVectorNeighbors(state,layout,words,scale,bias,tangent_scale,static_cast<std::int32_t>(index)-1,records);
  const auto& prev=records[0];const auto& here=records[1];const auto& next=records[2];
  const auto dt0=here.time-prev.time,dt1=next.time-here.time;
  std::array<float,3> result{};
  if(index && dt0 && index!=layout.count-1u && dt1){
    const auto selected=side?dt1:dt0;
    const float factor=static_cast<float>(std::bit_cast<std::int32_t>(selected))/static_cast<float>(std::bit_cast<std::int32_t>(dt0+dt1));
    const float weight0=here.parameter+1.f,weight1=1.f-here.parameter;
    for(unsigned i=0;i<3;++i){
      const float a=(here.value[i]-prev.value[i])*weight0;
      const float b=(next.value[i]-here.value[i])*weight1;
      result[i]=(a+b)*factor;
    }
    return result;
  }
  const bool backward=index && dt0;
  const auto& a=backward?prev:here;const auto& b=backward?here:next;
  const bool plain=layout.count==2u || (backward?
      (index>1u && !ReadAnimationStream(words,position(index-1u),layout.duration_width)):
      (index<layout.count-2u && !ReadAnimationStream(words,position(index+2u),layout.duration_width)));
  if(plain){for(unsigned i=0;i<3;++i)result[i]=b.value[i]-a.value[i];return result;}
  // The original recurses to the adjacent key. A malformed or degenerate
  // stream can cause a recursion cycle; reject instead of overflowing the
  // native stack. For valid tracks the adjacent key has a two-sided or
  // plain endpoint result. The original does not have this guard.
  if((backward && (index==0u || !dt0)) || (!backward && index+1u>=layout.count))
    throw std::out_of_range("vector tangent neighbor");
  const auto adjacent=backward?index-1u:index+1u;
  const auto other_side=backward?1u:0u;
  const auto other=OriginalVectorTangent(state,layout,words,scale,bias,tangent_scale,other_side,adjacent,depth+1u);
  for(unsigned i=0;i<3;++i){const float difference=b.value[i]-a.value[i];const float half=other[i]*.5f;result[i]=difference*1.5f-half;}
  return result;
}
} // namespace hulk::eor::shared_anim
