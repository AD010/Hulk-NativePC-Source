#pragma once
#include "eor_anim_sample.h"
#include <bit>
#include <cstddef>
#include <cstdint>
#include <span>
#include <stdexcept>

namespace hulk::eor::shared_anim {
// Original 826A57E0/826A5C60/826A5C98. PPC slw uses six shift bits;
// values with bit 5 set produce zero, not a wrapped 32-bit shift.
inline std::uint32_t OriginalShiftOne(std::uint32_t shift) noexcept {
  return (shift&32u)?0u:1u<<(shift&31u);
}
inline std::uint32_t OriginalAnimationMask(unsigned width) {
  if(width>32u)throw std::out_of_range("animation bit width");
  return OriginalShiftOne(width)-1u;
}
inline float SignedAnimationReciprocal(unsigned width) noexcept {
  return 1.f/static_cast<float>(std::bit_cast<std::int32_t>(OriginalShiftOne(width-1u)-1u));
}
inline float UnsignedAnimationReciprocal(unsigned width) noexcept {
  return 1.f/static_cast<float>(OriginalShiftOne(width)-1u);
}
// Layout witnesses before reset (826E17C0/826E0330), NOT a native object
// or guest pointer conversion. Caller supplies logical stream identity.
// Every bit read requires both source words, as in 826A5B40. Reject
// truncated streams instead of reading beyond the native span.
inline std::uint32_t ReadAnimationStream(std::span<const std::uint32_t> words,
    std::uint32_t position,unsigned width) {
  const auto at=position/32u;
  if(position>0x7fffffffu || at>=words.size() || words.size()-at<2u || width>32u)
    throw std::out_of_range("animation stream");
  return ReadAnimationBits(words[at],words[at+1u],position%32u,width);
}
inline void AnimationHeaderWord(std::span<std::byte> bytes,unsigned offset,std::uint32_t word) noexcept {
  for(unsigned i=0;i<4u;++i)bytes[offset+i]=std::byte((word>>(24u-8u*i))&255u);
}
inline void AnimationHeaderHalf(std::span<std::byte> bytes,unsigned offset,std::uint32_t word) noexcept {
  bytes[offset]=std::byte((word>>8u)&255u);bytes[offset+1u]=std::byte(word&255u);
}
template<bool Quaternion> void InitCompressedAnimationHeader(
    std::span<std::byte,Quaternion?124u:132u> bytes,
    std::uint32_t stream,std::span<const std::uint32_t> words,
    std::uint32_t position,std::uint32_t supplied_frames) {
  const auto put=[&](unsigned off,std::uint32_t value){AnimationHeaderWord(bytes,off,value);};
  const auto take=[&](unsigned width){const auto value=ReadAnimationStream(words,position,width);position+=width;return value;};
  put(0,stream);bytes[Quaternion?15u:39u]=std::byte{0};
  const auto count=take(20);
  if constexpr(Quaternion)AnimationHeaderHalf(bytes,82,count);else put(16,count);
  const auto first=take(5),second=take(5),encoded_third=take(5);
  const auto third=encoded_third?encoded_third:32u;
  bytes[Quaternion?12u:36u]=std::byte(first);
  bytes[Quaternion?14u:38u]=std::byte(second);
  bytes[Quaternion?13u:37u]=std::byte(third);
  put(Quaternion?88u:24u,OriginalAnimationMask(first));
  // 826A57C8 returns a table address, not a bit mask. Witness only.
  put(Quaternion?96u:32u,0x82e309e8u+second*8u);
  put(Quaternion?92u:28u,Quaternion?0x82e309e8u+third*8u:OriginalAnimationMask(third));
  put(Quaternion?116u:52u,std::bit_cast<std::uint32_t>(second?SignedAnimationReciprocal(second):0.f));
  const auto reciprocal=Quaternion?SignedAnimationReciprocal(third):UnsignedAnimationReciprocal(third);
  if constexpr(Quaternion)put(112,std::bit_cast<std::uint32_t>(reciprocal));
  else for(unsigned i=0;i<3u;++i) {
    const float scale=std::bit_cast<float>(take(32));
    put(108u+i*4u,std::bit_cast<std::uint32_t>(scale*reciprocal));
    put(120u+i*4u,take(32));
  }
  put(4,position);
  const auto stride=3u*third+second+first+(Quaternion?1u:0u);
  AnimationHeaderHalf(bytes,Quaternion?84u:20u,stride);
  auto frames=supplied_frames;
  const auto signed_frames=std::bit_cast<std::int32_t>(supplied_frames);
  if(Quaternion?signed_frames<=0:signed_frames<0) {
    frames=0;
    const auto keys=Quaternion?static_cast<std::int32_t>(std::bit_cast<std::int16_t>(static_cast<std::uint16_t>(count))):static_cast<std::int32_t>(count);
    for(std::int32_t i=0;i<keys;++i)
      frames+=ReadAnimationStream(words,position+stride*static_cast<std::uint32_t>(i),first);
  }
  put(Quaternion?8u:12u,frames);
  put(Quaternion?120u:56u,0xbf800000u);
}
} // namespace hulk::eor::shared_anim
