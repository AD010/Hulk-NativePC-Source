#pragma once
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

namespace hulk::eor::native {
// Original index resource metadata: flags at +0, address at +24,
// allocation bytes at +28. 8288E5CC..8288E654 selects 16/32-bit elements
// and the byte permutation. These are asset decoding rules only.
struct EngineIndexAllocation {
  uint32_t object, address, bytes, element_bytes, endian;
};
constexpr bool ValidEngineIndexAllocation(const EngineIndexAllocation& a) noexcept {
  return a.object && (a.element_bytes==2u || a.element_bytes==4u) &&
      a.endian<4u && a.address && !(a.address%a.element_bytes) && a.bytes &&
      !(a.bytes%a.element_bytes) && uint64_t(a.address)+a.bytes<=(uint64_t{1}<<32);
}
constexpr std::optional<EngineIndexAllocation> DecodeEngineIndexAllocation(
    uint32_t object,uint32_t flags,uint32_t address,uint32_t bytes) noexcept {
  const EngineIndexAllocation a{object,address,bytes,(flags>>31)?4u:2u,(flags>>29)&3u};
  return ValidEngineIndexAllocation(a)?std::optional<EngineIndexAllocation>{a}:std::nullopt;
}
// Return the byte offset of the complete physical element. A 16-bit
// lane exchange may move the element beyond the logical allocation edge.
constexpr std::optional<size_t> EngineIndexElementOffset(
    const EngineIndexAllocation& a,uint32_t index) noexcept {
  if(!ValidEngineIndexAllocation(a) || index>=a.bytes/a.element_bytes)return {};
  const uint64_t at=uint64_t(a.address)+uint64_t(index)*a.element_bytes;
  const uint32_t mode=a.endian^(a.endian>>1),mask=a.element_bytes-1u;
  const uint64_t physical=at^(mode&~mask);
  if(physical<a.address || physical-a.address>a.bytes-a.element_bytes)return {};
  return size_t(physical-a.address);
}
constexpr bool EngineIndexRangeFits(const EngineIndexAllocation& a,
    uint32_t first,uint32_t count) noexcept {
  if(!count || !ValidEngineIndexAllocation(a))return false;
  const uint64_t end=uint64_t(first)+count;
  return end<=a.bytes/a.element_bytes &&
      EngineIndexElementOffset(a,first).has_value() &&
      EngineIndexElementOffset(a,uint32_t(end-1u)).has_value();
}
inline std::optional<uint32_t> ReadEngineIndex(const EngineIndexAllocation& a,
    std::span<const std::byte> raw,uint32_t index) noexcept {
  if(raw.size()!=a.bytes)return {};
  const auto offset=EngineIndexElementOffset(a,index);
  if(!offset)return {};
  const auto* p=raw.data()+*offset;
  const uint32_t lane=(a.endian^(a.endian>>1))&(a.element_bytes-1u);
  const uint32_t low=std::to_integer<uint32_t>(p[lane]) |
      (std::to_integer<uint32_t>(p[1u^lane])<<8);
  if(a.element_bytes==2u)return low;
  return low | (std::to_integer<uint32_t>(p[2u^lane])<<16) |
      (std::to_integer<uint32_t>(p[3u^lane])<<24);
}
// After allocation byte-order normalization, a complete linear index
// window can be compared directly with decoded native indices. No temporary
// encoded allocation is needed when the original Draw bounds the window
// to one possible origin. Width/byte order remain part of exact identity.
inline bool MatchesLinearEngineIndexWindow(std::span<const std::byte> source,
    std::span<const uint32_t> expected,uint32_t width,bool big_endian) noexcept {
  if((width!=2u && width!=4u) || expected.empty() ||
     source.size()%width || source.size()/width!=expected.size())return false;
  for(size_t i=0;i<expected.size();++i) {
    if(width==2u && expected[i]>UINT16_MAX)return false;
    uint32_t value=0;
    for(uint32_t lane=0;lane<width;++lane) {
      const auto offset=big_endian?width-1u-lane:lane;
      value|=std::to_integer<uint32_t>(source[i*width+offset])<<(8u*lane);
    }
    if(value!=expected[i])return false;
  }
  return true;
}
} // namespace hulk::eor::native
