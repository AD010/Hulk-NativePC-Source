#pragma once
// Native retail-PC envelope only: the caller must supply a semantically
// serialized PC payload. This is not a conversion of a USA guest buffer.
#include "eor_native_save_extent.h"
#include "eor_normalized_name_crc.h"
#include <algorithm>
#include <span>
#include <vector>

namespace hulk::save::format {
// Original PC 004C4C10/004C4C80/004C4E10: the declared size includes
// the 12-byte header; the allocation is rounded to 32 bytes. CRC covers
// all bytes from +12 to the supplied rounded extent. New padding is zero
// by explicit native policy, not a claim about old allocator contents.
inline std::optional<std::vector<std::byte>> EncodeRetailPcSaveEnvelope(
    const hulk::eor::OriginalSaveExtentCounts& counts,
    std::span<const std::byte> serialized_pc_payload) {
  const auto extent=hulk::eor::ComputeOriginalSaveExtent(counts,false);
  if(!extent || serialized_pc_payload.size()!=extent->declared-12u)return {};
  std::vector<std::byte> result(extent->rounded,std::byte{0});
  std::copy(serialized_pc_payload.begin(),serialized_pc_payload.end(),result.begin()+12u);
  const auto put=[&](size_t offset,uint32_t word) {
    for(unsigned i=0;i<4u;++i)result[offset+i]=std::byte((word>>(8u*i))&255u);
  };
  put(4u,extent->declared);
  put(8u,hulk::eor::NormalizedNameCrc("PC_LOW: 6.10.299530"));
  put(0u,hulk::eor::BufferCrc32(std::span<const std::byte>(result).subspan(12u)));
  return result;
}
} // namespace hulk::save::format
