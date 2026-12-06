#pragma once
#include <array>
#include <compare>
#include <cstddef>
#include <cstdint>
#include <new>
#include <optional>
#include <span>
#include <vector>

namespace hulk::eor::native {
// Source format verified in USA 82871188 (count +24, entries +52) and
// 82870C40 (12-byte records). The decoder owns no GPU or device state.
struct EngineVertexElement {
  uint16_t stream=0,byte_offset=0;
  uint32_t original_packed_type=0,original_packed_usage=0;
  auto operator<=>(const EngineVertexElement&) const = default;
};
struct EngineVertexDeclaration {
  uint32_t object=0;
  uint16_t streams=0;
  bool font_main_elements=false;
  std::vector<EngineVertexElement> elements;
};
inline constexpr size_t kMaxEngineVertexElements=64,kEngineVertexElementBytes=12;
inline constexpr uint32_t EngineDeclarationWord(const std::byte* p) noexcept {
  return (std::to_integer<uint32_t>(p[0])<<24) |
         (std::to_integer<uint32_t>(p[1])<<16) |
         (std::to_integer<uint32_t>(p[2])<<8) | std::to_integer<uint32_t>(p[3]);
}
inline std::optional<EngineVertexDeclaration> DecodeEngineVertexDeclaration(
    uint32_t object,std::span<const std::byte> raw) noexcept {
  if(!object || raw.empty() || raw.size()%kEngineVertexElementBytes ||
     raw.size()>kMaxEngineVertexElements*kEngineVertexElementBytes)return {};
  const auto count=raw.size()/kEngineVertexElementBytes;
  if(uint64_t(object)+52u+raw.size()>(uint64_t{1}<<32))return {};
  constexpr std::array<uint32_t,9> font{
      0,0x2A23B9,0, 12,0x182886,0xA0000, 16,0x2C23A5,0x50000};
  EngineVertexDeclaration out{object,0,count==3,{}};
  try {out.elements.reserve(count);}catch(const std::bad_alloc&){return {};}
  for(size_t i=0;i<count;++i) {
    const auto* p=raw.data()+i*kEngineVertexElementBytes;
    const auto w=EngineDeclarationWord(p),type=EngineDeclarationWord(p+4),usage=EngineDeclarationWord(p+8);
    const auto stream=w>>16;
    if(stream>=16u)return {};
    out.elements.push_back({uint16_t(stream),uint16_t(w),type,usage});
    out.streams|=uint16_t(1u<<stream);
    if(out.font_main_elements && (w!=font[i*3] || type!=font[i*3+1] || usage!=font[i*3+2]))
      out.font_main_elements=false;
  }
  return out;
}
// ReadBytes(address, destination, length) is a checked source-data reader.
// No device fetch/register data, or address-to-host-pointer cast, is needed.
template<class ReadBytes> inline std::optional<EngineVertexDeclaration>
ReadEngineVertexDeclaration(uint32_t object,ReadBytes read) noexcept {
  if(!object || uint64_t(object)+52u>(uint64_t{1}<<32))return {};
  std::array<std::byte,4> count_bytes{};
  if(!read(object+24u,count_bytes.data(),count_bytes.size()))return {};
  const auto count=EngineDeclarationWord(count_bytes.data());
  if(!count || count>kMaxEngineVertexElements ||
     uint64_t(object)+52u+uint64_t(count)*kEngineVertexElementBytes>(uint64_t{1}<<32))return {};
  std::array<std::byte,kMaxEngineVertexElements*kEngineVertexElementBytes> raw;
  const auto bytes=count*kEngineVertexElementBytes;
  if(!read(object+52u,raw.data(),bytes))return {};
  return DecodeEngineVertexDeclaration(object,std::span(raw).first(bytes));
}
} // namespace hulk::eor::native
