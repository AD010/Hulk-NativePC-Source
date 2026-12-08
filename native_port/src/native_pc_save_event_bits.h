#pragma once
// Original EoR progress bit array and counters. No console handles, XUID,
// guest pointers or packed host-struct writes. The leading word is still
// opaque; a cross-edition event-index mapping is NOT inferred from size.
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace hulk::save::events {
template<size_t Words> struct EventBits {
  static_assert(Words==512u || Words==4096u);
  uint32_t leading=0;
  std::array<uint32_t,Words> bits{};
  uint32_t first_count=0,flagged_count=0,total_count=0;
  bool operator==(const EventBits&) const = default;
  static constexpr size_t kCapacity=Words*32u;
  static constexpr size_t kBytes=16u+Words*4u;
  bool Has(uint32_t index) const noexcept {
    return index<kCapacity && (bits[index>>5u]&(uint32_t{1}<<(index&31u)));
  }
  // PC 004C4250 / USA 82227FC8. Only the first encounter increments
  // first_count and optional category+12; the two other counters count
  // repeated encounters too, unless the second flag's low byte is set.
  // The original caller checks the index; this host API rejects OOB.
  std::optional<bool> Mark(uint32_t index,uint32_t* category_count,
                           uint8_t flag,uint8_t suppress) noexcept {
    if(index>=kCapacity)return {};
    auto& word=bits[index>>5u];
    const uint32_t mask=uint32_t{1}<<(index&31u);
    const bool first=(word&mask)==0u;
    if(first) {if(category_count)++*category_count;++first_count;}
    if(!suppress) {if(flag)++flagged_count;++total_count;}
    word|=mask;
    return first;
  }
};
using PcEventBits=EventBits<512u>;
using UsaEventBits=EventBits<4096u>;
static_assert(PcEventBits::kBytes==0x810u && UsaEventBits::kBytes==0x4010u);
// PC 004C4985/004C4B60, USA 8230CDC4/8230A050 copy the full region.
// Encode words explicitly. Counter overflow uses original modulo-32 math;
// counters are NOT recomputed from popcount (repeat counts are independent).
template<size_t Words>
std::optional<EventBits<Words>> Decode(std::span<const std::byte> data) noexcept {
  if(data.size()!=EventBits<Words>::kBytes)return {};
  constexpr bool big=Words==4096u;
  const auto word=[&](size_t at) {
    uint32_t v=0;
    for(unsigned i=0;i<4u;++i)v|=uint32_t(std::to_integer<uint8_t>(data[at+i]))<<(8u*(big?3u-i:i));
    return v;
  };
  EventBits<Words> out;
  out.leading=word(0);
  for(size_t i=0;i<Words;++i)out.bits[i]=word(4u+i*4u);
  out.first_count=word(4u+Words*4u);
  out.flagged_count=word(8u+Words*4u);
  out.total_count=word(12u+Words*4u);
  return out;
}
template<size_t Words>
std::vector<std::byte> Encode(const EventBits<Words>& state) {
  constexpr bool big=Words==4096u;
  std::vector<std::byte> data(EventBits<Words>::kBytes);
  const auto put=[&](size_t at,uint32_t v) {
    for(unsigned i=0;i<4u;++i)data[at+i]=std::byte((v>>(8u*(big?3u-i:i)))&255u);
  };
  put(0,state.leading);
  for(size_t i=0;i<Words;++i)put(4u+i*4u,state.bits[i]);
  put(4u+Words*4u,state.first_count);
  put(8u+Words*4u,state.flagged_count);
  put(12u+Words*4u,state.total_count);
  return data;
}
// Explicit mapping supplied by the verified original object/event catalog.
// Unknown high indices, aliases and nonzero opaque leading word must not
// silently lose state. This prepares conversion, it does NOT authorize a
// full campaign conversion. No default identity/truncation mapping.
struct IndexPair {uint32_t usa=0,pc=0;};
inline std::optional<PcEventBits> ProjectToPc(const UsaEventBits& source,
    std::span<const IndexPair> mapping) noexcept {
  if(source.leading || mapping.size()>PcEventBits::kCapacity)return {};
  PcEventBits result;
  UsaEventBits witnessed;
  PcEventBits destinations;
  for(const auto& pair:mapping) {
    if(pair.usa>=UsaEventBits::kCapacity || pair.pc>=PcEventBits::kCapacity ||
       witnessed.Has(pair.usa) || destinations.Has(pair.pc))return {};
    witnessed.bits[pair.usa>>5u]|=uint32_t{1}<<(pair.usa&31u);
    destinations.bits[pair.pc>>5u]|=uint32_t{1}<<(pair.pc&31u);
    if(source.Has(pair.usa))result.bits[pair.pc>>5u]|=uint32_t{1}<<(pair.pc&31u);
  }
  for(size_t i=0;i<source.bits.size();++i)if(source.bits[i]&~witnessed.bits[i])return {};
  result.first_count=source.first_count;
  result.flagged_count=source.flagged_count;
  result.total_count=source.total_count;
  return result;
}
} // namespace hulk::save::events
