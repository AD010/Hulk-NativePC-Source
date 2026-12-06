#pragma once
#include <cstdint>

namespace hulk::eor::source_fields {
// USA 825F6DA8, 825F6DE8, 825F6E48, 825F6E90. The starting slot
// masks only the ID; array offset is added afterwards, without wrapping
// to 1024 slots. Caller owns bounds, storage, original address model.
// Float variants use finite FP32 input words; no NaN payload ABI claim.
enum class OriginalShaderArrayShape { ByteWords, Float4, Float2, Float1 };
template<class Ops> void WriteOriginalShaderArray(std::uint32_t owner,
    std::uint32_t id,std::uint32_t source,std::uint32_t offset,
    std::int32_t count,OriginalShaderArrayShape shape,Ops& ops) {
  if(count<=0)return;
  auto dest=ops.ReadWord(owner+8u)+((id&1023u)+offset)*16u;
  for(std::int32_t i=0;i<count;++i) {
    if(shape==OriginalShaderArrayShape::ByteWords) {
      ops.WriteWord(dest,ops.ReadByte(source)&255u);
      ++source;dest+=4u;
    } else {
      const unsigned lanes=shape==OriginalShaderArrayShape::Float4?4u:
          shape==OriginalShaderArrayShape::Float2?2u:1u;
      // Original loads all lanes of this element before writing any.
      std::uint32_t words[4]{};
      for(unsigned j=0;j<lanes;++j)words[j]=ops.ReadWord(source+4u*j);
      for(unsigned j=0;j<lanes;++j)ops.WriteWord(dest+4u*j,words[j]);
      source+=4u*lanes;dest+=16u;
    }
  }
}
// USA 825F6F80, 825F6F90, 825F6FB0: descriptor-driven fields use
// unsigned halfword base + full index (not the ten-bit shader ID mask).
template<class Ops> std::uint32_t ReadOriginalShaderDescriptorByte(std::uint32_t owner,Ops& ops) {
  return ops.ReadByte(ops.ReadWord(owner)+24u)&255u;
}
template<class Ops> std::uint32_t OriginalDescriptorSlot(std::uint32_t owner,std::uint32_t index,Ops& ops) {
  const auto descriptor=ops.ReadWord(owner);
  const auto base=ops.ReadWord(owner+8u);
  return base+16u*(ops.ReadHalf(descriptor+18u)+index);
}
template<class Ops> void ReadOriginalDescriptorWord(std::uint32_t owner,std::uint32_t index,std::uint32_t out,Ops& ops) {
  ops.WriteWord(out,ops.ReadWord(OriginalDescriptorSlot(owner,index,ops)));
}
template<class Ops> void WriteOriginalDescriptorPair(std::uint32_t owner,std::uint32_t index,std::uint32_t value,Ops& ops) {
  const auto slot=OriginalDescriptorSlot(owner,index,ops);
  ops.WriteWord(slot,value);ops.WriteWord(slot+4u,0u);
}
} // namespace hulk::eor::source_fields
