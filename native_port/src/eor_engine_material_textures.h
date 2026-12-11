#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

namespace hulk::eor::native {
// USA 825F87B0 / 825F9D48: pixel row and texture group selection.
// These are original material data, not device registers or GPU commands.
struct EnginePixelTextureParameters {
  std::array<uint32_t,16> asset{};
  // USA 825F9D48 uses parameter+4 as a raw wrapper when asset is null.
  // This is an object pointer, never an archive resource hash.
  std::array<uint32_t,16> raw_wrapper{};
  uint16_t written=0;
};
inline constexpr uint32_t EngineTextureWord(const std::byte* p) noexcept {
  return (std::to_integer<uint32_t>(p[0])<<24) |
      (std::to_integer<uint32_t>(p[1])<<16) |
      (std::to_integer<uint32_t>(p[2])<<8) | std::to_integer<uint32_t>(p[3]);
}
// The optional slot mask avoids unnecessary resource reads for the legacy
// observer. Native callers can use the default (all sixteen pixel slots).
// No resource identity is inferred for an unreadable parameter or raw texture.
template<class Read> inline std::optional<EnginePixelTextureParameters>
ReadEnginePixelTextureParameters(uint32_t material,uint32_t selector,
    uint32_t parameters,Read read,uint16_t requested=UINT16_MAX) noexcept {
  if(!material || !selector || !parameters)return {};
  const auto bytes=[&](uint32_t base,uint64_t offset,auto& out) {
    if(!base || uint64_t(base)+offset+out.size()>(uint64_t{1}<<32))return false;
    return read(static_cast<uint32_t>(uint64_t(base)+offset),out.data(),out.size());
  };
  std::array<std::byte,4> selected{};
  std::array<std::byte,137> context{};
  if(!bytes(selector,0,selected) || !bytes(material,99,context))return {};
  const auto field=[&](size_t offset){return EngineTextureWord(context.data()+offset-99);};
  const uint64_t row=uint64_t(std::to_integer<uint8_t>(context[0]))*field(232)+
      EngineTextureWord(selected.data());
  if(row>=field(188))return {};
  std::array<std::byte,12> record{};
  if(!bytes(field(184),row*12u,record))return {};
  const uint64_t first=uint64_t(EngineTextureWord(record.data()))+
      std::to_integer<uint8_t>(record[8]);
  const uint32_t groups=std::to_integer<uint8_t>(record[9]);
  if(first+groups>field(164))return {};
  EnginePixelTextureParameters out{};
  for(uint32_t i=0;i<groups;++i) {
    std::array<std::byte,4> group{};
    if(!bytes(field(160),(first+i)*4u,group))return {};
    const uint32_t packed=EngineTextureWord(group.data());
    const uint32_t start=packed&511u,count=(packed>>9)&127u;
    for(uint32_t j=0;j<count && start+j<16u;++j) {
      const auto slot=start+j;
      if(!(requested&(1u<<slot)))continue;
      out.written|=uint16_t(1u<<slot);
      out.asset[slot]=0;
      std::array<std::byte,8> resource{};
      if(bytes(parameters,(uint64_t(packed>>16)+j)*16u,resource)) {
        out.asset[slot]=EngineTextureWord(resource.data());
        if(!out.asset[slot])
          out.raw_wrapper[slot]=EngineTextureWord(resource.data()+4u);
      }
    }
  }
  return out;
}
} // namespace hulk::eor::native
