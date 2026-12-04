#pragma once
#include "native_pc_save_format.h"
#include "eor_normalized_name_crc.h"
#include <optional>

namespace hulk::save::format {
// Original PC 0x4c4c80 / USA 0x8230aa70 write a 12-byte header;
// 0x4c4e10 / 0x8230ac20 round the serialized extent to 32 bytes.
// USA 0x8230ab64 compares the build hash; PC 0x4c4d11 reads but does
// not compare it in that reader. See HULK_PC_USA_SAVE_SERIALIZER_2026-12-04.
inline constexpr uint32_t kOriginalUsaSaveTag=hulk::eor::NormalizedNameCrc("XENON: 5.8.294792");
inline constexpr uint32_t kOriginalPcWriterTag=hulk::eor::NormalizedNameCrc("PC_LOW: 6.10.299530");
static_assert(kOriginalUsaSaveTag==0x3e911208u);
static_assert(kOriginalPcWriterTag==0x14485c10u);
struct OriginalSaveHeader {
  uint32_t declared_bytes=0,build_tag=0;
  uint64_t rounded_bytes=0;
  bool exact_rounded_extent=false;
  bool writer_tag_matches=false;
};
inline std::optional<OriginalSaveHeader> InspectOriginalSaveHeader(
    std::span<const std::byte> bytes,Kind kind) noexcept {
  if((kind!=Kind::XboxBigEndian && kind!=Kind::RetailPcLittleEndian) ||
     bytes.size()<12u || bytes.size()>(16u<<20))return {};
  const auto word=[&](size_t at) {
    uint32_t result=0;
    for(unsigned i=0;i<4u;++i)
      result|=uint32_t(std::to_integer<uint8_t>(bytes[at+i]))<<
          (8u*(kind==Kind::XboxBigEndian?3u-i:i));
    return result;
  };
  const auto length=word(4),tag=word(8);
  if(length<12u || length>bytes.size())return {};
  const uint64_t padded=(uint64_t(length)+31u)&~uint64_t(31u);
  return OriginalSaveHeader{length,tag,padded,padded==bytes.size(),
      tag==(kind==Kind::XboxBigEndian?kOriginalUsaSaveTag:kOriginalPcWriterTag)};
}
// Additional original-reader compatibility gate for publication. The
// existing known-table/CRC codec MUST still run: this is neither semantic
// payload validation nor permission to convert saves across platforms.
inline bool OriginalSaveHeaderAllowsPublication(std::span<const std::byte> bytes,
    Kind kind) noexcept {
  const auto h=InspectOriginalSaveHeader(bytes,kind);
  return h && h->exact_rounded_extent &&
      (kind==Kind::RetailPcLittleEndian || h->writer_tag_matches);
}
} // namespace hulk::save::format
