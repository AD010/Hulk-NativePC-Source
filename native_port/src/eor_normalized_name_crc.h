#pragma once
#include "eor_crc32.h"
#include <string_view>

namespace hulk::eor {
// Recovered PC EoR routine at 0x5ff090. Lowercase ASCII is uppercased;
// every other non-alphanumeric byte becomes '_'. A leading digit uses
// the CRC state after an implicit underscore (table[0xa0] ^ 0x00ffffff).
// The original reads a NUL-terminated string; a bounded string_view avoids
// an unchecked memory walk while preserving the original terminator rule.
inline constexpr uint32_t NormalizedNameCrc(std::string_view name) noexcept {
  Crc32 crc;
  const auto feed=[&](unsigned char value) {
    const std::byte byte{value};
    crc.Update(std::span<const std::byte>(&byte,1));
  };
  if(!name.empty() && name.front()>='0' && name.front()<='9')feed('_');
  for(unsigned char c:name) {
    if(c==0u)break;
    if(c>='a' && c<='z')c=static_cast<unsigned char>(c-('a'-'A'));
    else if(!((c>='A' && c<='Z') || (c>='0' && c<='9')))c='_';
    feed(c);
  }
  return crc.Value();
}
} // namespace hulk::eor
