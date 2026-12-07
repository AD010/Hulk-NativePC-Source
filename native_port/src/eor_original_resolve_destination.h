#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

namespace hulk::eor::xdk {
// USA Resolve 828898B0..82889924: r18 is r6, the destination texture.
// Object+32 holds format, +36 size, +40 border, +48 dimension.
// This subset is the non-bordered ordinary 2D allocation used by the
// native depth snapshot path. No physical backing address is retained.
struct OriginalResolveDestination {
  uint32_t object=0,width=0,height=0,format=0;
  constexpr bool operator==(const OriginalResolveDestination&) const=default;
};
constexpr std::optional<OriginalResolveDestination> DecodeOriginalResolveDestination(
    uint32_t object,uint32_t format_word,uint32_t size_word,
    uint32_t border_word,uint32_t dimension_word) noexcept {
  if(!object || (object&3u) || (dimension_word>>9u&3u)!=1u ||
     (border_word&0x80000000u) || (size_word>>26u))return {};
  return OriginalResolveDestination{object,(size_word&8191u)+1u,
      ((size_word>>13u)&8191u)+1u,format_word&63u};
}
template<class Reader>
std::optional<OriginalResolveDestination> ReadOriginalResolveDestination(
    uint32_t object,Reader&& read) noexcept {
  if(!object || (object&3u) || uint64_t(object)+52u>0x100000000ull)return {};
  std::array<std::byte,20> bytes{};
  if(!read(object+32u,bytes.data(),bytes.size()))return {};
  const auto word=[&](size_t at) noexcept {
    uint32_t v=0;
    for(size_t i=at;i<at+4u;++i)v=(v<<8u)|std::to_integer<uint8_t>(bytes[i]);
    return v;
  };
  return DecodeOriginalResolveDestination(object,word(0),word(4),word(8),word(16));
}
} // namespace hulk::eor::xdk
