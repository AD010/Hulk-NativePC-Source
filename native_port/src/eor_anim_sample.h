#pragma once
#include <array>
#include <bit>
#include <cstdint>
#include <span>

namespace hulk::eor::shared_anim {
// USA 826A5B40. Two logical words, low word first; the original uses
// multiplication by 2^(32-offset) and the high half of the product.
// Caller must provide both words, even if the requested bits fit in one.
inline std::uint32_t ReadAnimationBits(std::uint32_t low,std::uint32_t high,
    unsigned offset,unsigned width) noexcept {
  if(offset>=32u || width>32u)return 0u; // invalid native input only
  const auto pair=(std::uint64_t(high)<<32u)|low;
  const auto mask=width==32u?0xffffffffu:((1u<<width)-1u);
  return static_cast<std::uint32_t>(pair>>offset)&mask;
}
// USA 825F1798 and 825F1888. Tokens are not native pointers. Ops must
// resolve the original resource and scratch storage and evaluate a
// compressed sample; the two dynamic decoders remain explicit boundaries.
inline std::uint32_t ResolveSamplePointer(std::uint32_t tagged,auto& ops) {
  return tagged&1u?tagged&~1u:ops.ReadWord(tagged);
}
template<bool Quaternion,class Ops> auto SampleOriginalTrack(
    std::uint32_t model,std::uint32_t track,Ops& ops) {
  constexpr unsigned size=Quaternion?4u:3u;
  std::array<std::uint32_t,size> value{};
  if constexpr(Quaternion)value[3]=0x3f800000u;
  if(!ops.ReadWord(ops.ReadWord(model+28u)+24u))return value;
  const auto resource=ops.ReadWord(track+168u);
  const auto table=ResolveSamplePointer(ops.ReadWord(resource+152u),ops);
  const auto descriptor=ops.ReadWord(table+(Quaternion?0u:8u));
  if(!descriptor)return value;
  if(std::bit_cast<std::int32_t>(descriptor)>0) {
    const auto data=ResolveSamplePointer(ops.ReadWord(resource+164u),ops);
    for(unsigned i=0;i<size;++i)value[i]=ops.ReadWord(data+descriptor*4u+i*4u);
  }else {
    const auto scratch=ops.ReadWord(ops.ReadWord(track+192u)+(Quaternion?0u:4u));
    const auto frame=ops.ReadWord(track+84u);
    if constexpr(Quaternion)value=ops.SampleQuaternion(scratch,frame);
    else value=ops.SampleVector(scratch,frame);
  }
  if(ops.ReadByte(track+211u)) {
    if constexpr(Quaternion){value[1]^=0x80000000u;value[2]^=0x80000000u;}
    else value[0]^=0x80000000u;
  }
  return value;
}
} // namespace hulk::eor::shared_anim
