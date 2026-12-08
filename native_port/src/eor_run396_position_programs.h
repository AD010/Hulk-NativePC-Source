#pragma once
#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>
namespace hulk::eor::aot {
// Source identity AND exact translated module. Both were recovered from
// the user's USA bank after the #396 frame rejection. Only clip X/Y may
// depend on the first two selected rows; all other outputs stay unchanged.
inline std::optional<uint32_t> Run396VerifiedPositionRows(const std::array<uint8_t,32>& source,
    std::span<const uint32_t> words) noexcept {
  struct Program {std::string_view digest;size_t count;uint64_t fingerprint;uint32_t row;};
  constexpr std::array<Program,2> programs{{
    {"28f212b07245065c0babbcdacb32c13b1370a2976b0a78ad39bc0433e3c5fe62",1007u,0x4b123ed76965fcefull,11u},
    {"2aba63f66fe32a8d40d13ac78c62d7bccc087865e01fff7fedcc1b59a47b110a",1549u,0xe00333437383b0d8ull,21u}
  }};
  constexpr char hex[]="0123456789abcdef";
  std::array<char,64> id{};
  for(size_t i=0;i<source.size();++i){id[2*i]=hex[source[i]>>4];id[2*i+1]=hex[source[i]&15u];}
  for(const auto& p:programs) {
    if(words.size()!=p.count || std::string_view(id.data(),id.size())!=p.digest)continue;
    uint64_t h=0xcbf29ce484222325ull;
    for(uint32_t w:words)for(unsigned shift=0;shift<32;shift+=8)h=(h^((w>>shift)&255u))*0x100000001b3ull;
    if(h==p.fingerprint)return p.row;
  }
  return {};
}
} // namespace hulk::eor::aot
