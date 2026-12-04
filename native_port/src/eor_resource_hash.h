#pragma once
#include "eor_crc32.h"
#include <stdexcept>
#include <string_view>

namespace hulk::eor::detail {
// Preserve the established archive name rules, not the different
// normalized-name CRC used by the original save build identifier.
// Resource names are bounded at 128 bytes, so no heap allocation or
// repeated bitwise CRC loop is needed on the lookup path.
inline uint32_t ArchiveResourceHash(std::string_view input) {
  if(input.empty() || input.size()>128u)
    throw std::invalid_argument("EoR resource name length");
  std::array<char,128> upper;
  for(size_t i=0;i<input.size();++i) {
    const auto byte=static_cast<unsigned char>(input[i]);
    if(byte<0x21u || byte>0x7eu || byte=='/' || byte=='\\')
      throw std::invalid_argument("EoR resource name must be safe ASCII");
    upper[i]=static_cast<char>(byte>='a' && byte<='z'?byte-32u:byte);
  }
  auto canonical=std::string_view(upper.data(),input.size());
  // Typed UI authoring names resolve to the original UI_ index stem.
  if(canonical.size()>7u &&
     (canonical.starts_with("TXFLUI_") || canonical.starts_with("LFXTUI_")))
    canonical.remove_prefix(4u);
  return BufferCrc32(std::as_bytes(std::span(canonical.data(),canonical.size())));
}
} // namespace hulk::eor::detail
