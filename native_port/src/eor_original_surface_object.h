#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

namespace hulk::eor::xdk {
struct OriginalSurfaceExtent {
  uint32_t width=0,height=0;
  bool operator==(const OriginalSurfaceExtent&) const=default;
};
// Source object describes a logical image. No backing address, tile index,
// tile count, or physical console allocation survives this conversion.
struct OriginalSurfaceObject {
  uint32_t owner=0;
  OriginalSurfaceExtent extent{};
  uint32_t samples=0;
  uint32_t color_encoding=0,depth_encoding=0;
};
inline constexpr std::optional<OriginalSurfaceExtent> DecodeUsaSurfaceExtent(uint32_t word) noexcept {
  const OriginalSurfaceExtent result{(word>>18)+1u,((word>>3)&0x7fffu)+1u};
  if(result.width>8192u || result.height>8192u)return {};
  return result;
}
inline constexpr uint32_t OriginalSurfaceWord(const std::byte* p) noexcept {
  return uint32_t(std::to_integer<uint8_t>(p[0]))<<24 |
         uint32_t(std::to_integer<uint8_t>(p[1]))<<16 |
         uint32_t(std::to_integer<uint8_t>(p[2]))<<8 |
         uint32_t(std::to_integer<uint8_t>(p[3]));
}
// USA XEX: 8287F228 reads object+24 and extracts bits 16..17.
// 8287F2F8 reads object+28 for the color slot; 8287F350 extracts
// the encoding nibble. 8287F660 reads depth object+28 into its shadow.
// ClearF 82888C40 consumes the original dimensions at object+36.
// Decode only logical properties. Backing bits are deliberately ignored.
inline constexpr std::optional<OriginalSurfaceObject> DecodeUsaSurfaceObject(
    uint32_t owner,uint32_t surface,uint32_t encoding,uint32_t size) noexcept {
  const auto extent=DecodeUsaSurfaceExtent(size);
  const auto sample_code=(surface>>16u)&3u;
  if(!owner || (owner&3u) || !extent || uint64_t(owner)+40u>0x100000000ull)return {};
  return OriginalSurfaceObject{owner,*extent,1u<<sample_code,
      (encoding>>16u)&15u,(encoding>>16u)&1u};
}
using SurfaceObjectReader=bool (*)(void*,uint32_t,std::byte*,std::size_t) noexcept;
inline std::optional<OriginalSurfaceObject> ReadUsaSurfaceObject(
    uint32_t owner,SurfaceObjectReader read,void* state) noexcept {
  if(!owner || (owner&3u) || !read || uint64_t(owner)+40u>0x100000000ull)return {};
  std::array<std::byte,16> bytes{};
  if(!read(state,owner+24u,bytes.data(),bytes.size()))return {};
  return DecodeUsaSurfaceObject(owner,OriginalSurfaceWord(bytes.data()),
      OriginalSurfaceWord(bytes.data()+4),OriginalSurfaceWord(bytes.data()+12));
}
// Only a verified replay-local resource epoch may change this identity.
// The immutable source object is copied before calling this function.
inline constexpr bool RemapLogicalSurfaceOwner(std::optional<OriginalSurfaceObject>& desc,
    uint32_t raw,uint32_t replay) noexcept {
  if(!desc)return true;
  if(!raw || !replay || desc->owner!=raw)return false;
  desc->owner=replay;
  return true;
}
inline constexpr bool MatchesLogicalSurface(const OriginalSurfaceObject& source,
    uint32_t owner,OriginalSurfaceExtent extent,uint32_t samples,
    uint32_t encoding,bool depth) noexcept {
  return source.owner==owner && source.extent==extent && source.samples==samples &&
      (depth?source.depth_encoding:source.color_encoding)==encoding;
}
// The independently cleared image epoch needs logical geometry and format,
// never EDRAM pitch or base tile. Optional shadow words corroborate an
// object when present, but are not required to identify that lifetime.
// The downstream target/PSO validator still decides supported render formats.
struct OriginalLogicalSurfaceShape {
  OriginalSurfaceExtent extent{};
  uint32_t samples=0,encoding=0;
  bool operator==(const OriginalLogicalSurfaceShape&) const=default;
};
inline constexpr std::optional<OriginalLogicalSurfaceShape> ReadIndependentLogicalSurfaceShape(
    const OriginalSurfaceObject& source,uint32_t owner,OriginalSurfaceExtent extent,bool depth,
    std::optional<uint32_t> surface_shadow={},std::optional<uint32_t> format_shadow={}) noexcept {
  const auto encoding=depth?source.depth_encoding:source.color_encoding;
  const uint32_t mask=depth?1u:15u;
  if(!owner || source.owner!=owner || source.extent!=extent || !extent.width || !extent.height ||
     extent.width>8192u || extent.height>8192u ||
     (source.samples!=1u && source.samples!=2u && source.samples!=4u) || encoding>mask)return {};
  if(surface_shadow && (1u<<((*surface_shadow>>16u)&3u))!=source.samples)return {};
  if(format_shadow && ((*format_shadow>>16u)&mask)!=encoding)return {};
  return OriginalLogicalSurfaceShape{extent,source.samples,encoding};
}
} // namespace hulk::eor::xdk
