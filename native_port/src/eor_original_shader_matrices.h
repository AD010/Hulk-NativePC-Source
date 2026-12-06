#pragma once
#include <array>
#include <cstdint>

namespace hulk::eor::source_fields {
// USA 825F9598..825F9618 and 825F9630..825F96B0.
// The source loads all sixteen FP32 elements before the first store.
// This preserves in-place transpose and partially overlapping ranges.
// Finite FP32 words; exceptional FP payload handling is not established.
template<class Ops> void CopyOriginalShaderMatrix(std::uint32_t dest,
    std::uint32_t source,bool transpose,Ops& ops) {
  std::array<std::uint32_t,16> words{};
  for(unsigned i=0;i<16;++i) {
    const auto j=transpose?(i%4u)*4u+i/4u:i;
    words[i]=ops.ReadWord(source+4u*j);
  }
  for(unsigned i=0;i<16;++i)ops.WriteWord(dest+4u*i,words[i]);
}
// USA 825F6EDC..825F6F20 and 825F6F34..825F6F78. Matrix index
// offset is in 64-byte units, not 16-byte shader slots. Sequential
// matrices are copied one at a time (not an all-array snapshot).
template<class Ops> void WriteOriginalShaderMatrixArray(std::uint32_t owner,
    std::uint32_t id,std::uint32_t source,std::uint32_t offset,
    std::int32_t count,bool transpose,Ops& ops) {
  auto dest=ops.ReadWord(owner+8u)+16u*((id&1023u)+4u*offset);
  for(std::int32_t i=0;i<count;++i) {
    CopyOriginalShaderMatrix(dest,source,transpose,ops);
    dest+=64u;source+=64u;
  }
}
} // namespace hulk::eor::source_fields
