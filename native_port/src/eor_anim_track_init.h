#pragma once
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

namespace hulk::eor::shared_anim {
// USA 825F2B70. Explicit original BE layout witness; handles are 32-bit
// backend tokens, never converted to native pointers. Preserve untouched
// bytes. Ops supplies resource ownership and the tagged reference read.
inline void TrackStoreWord(std::span<std::byte> bytes,std::size_t off,
                           std::uint32_t value) noexcept {
  for(unsigned i=0;i<4;++i)bytes[off+i]=std::byte((value>>(24u-8u*i))&255u);
}
inline std::uint32_t TrackLoadWord(std::span<const std::byte> bytes,std::size_t off) noexcept {
  std::uint32_t value=0;
  for(unsigned i=0;i<4;++i)value=(value<<8u)|std::to_integer<std::uint32_t>(bytes[off+i]);
  return value;
}
template<class Ops> void InitializeTrack32(std::span<std::byte,212> track,
    std::uint32_t key,std::uint32_t auxiliary,std::uint32_t resource,
    std::uint32_t stamp,Ops& ops) {
  const auto store=[&](std::size_t off,std::uint32_t value){TrackStoreWord(track,off,value);};
  constexpr std::uint32_t one=0x3f800000u,negative_one=0xbf800000u;
  store(72,key);track[48]=std::byte{0};
  for(const auto off:{52u,56u,60u,64u,68u,80u,84u,112u,140u,148u})store(off,0);
  store(144,0xffffffffu);store(88,negative_one);store(92,negative_one);
  for(const auto off:{96u,100u,152u,156u,160u,164u})store(off,one);
  store(136,0x7f7fffffu);store(76,stamp-1u);
  const auto old=TrackLoadWord(track,168);
  if(old){ops.ReleaseResource(old);store(168,0);}
  store(168,resource);
  for(const auto off:{172u,176u,180u,192u,200u})store(off,0);
  store(196,auxiliary);
  for(unsigned i=204;i<212;++i)track[i]=std::byte{0};
  track[209]=std::byte{1};
  if(!resource){store(0,one);return;}
  const std::span<const std::byte,152> data=ops.ResourceBytes(resource);
  std::copy_n(data.begin()+104,48,track.begin());
  const auto a=TrackLoadWord(data,144),b=TrackLoadWord(data,148);
  store(156,a);store(160,b);store(164,a);
  if(auxiliary && ops.ReadByte(auxiliary)!=0)return;
  auto tagged=TrackLoadWord(data,4);
  if(!(tagged&2u)) {
    if(tagged&1u)tagged&=~1u;
    else tagged=ops.ReadWord(tagged);
  }
  store(196,tagged);
}
} // namespace hulk::eor::shared_anim
