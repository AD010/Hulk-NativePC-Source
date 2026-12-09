#pragma once
// Original USA 825F9D48 is shared by both material binders. Its inputs
// are the already-selected row and the actual 16-byte parameter records.
// Learn only genuine ERTexture candidates; raw wrapper-only parameters
// remain unowned and every accepted Draw must independently revalidate.
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

namespace hulk::eor::native {
inline constexpr bool OriginalPixelGroupCaller(uint32_t lr) noexcept {
  return lr==0x825f89f0u || lr==0x825f8b40u;
}
template<class Read>
bool VerifyOriginalPixelGroupSource(Read&& read) noexcept {
  const auto pin=[&](uint32_t addr,size_t size,uint64_t expected) noexcept {
    std::array<std::byte,208> bytes{};
    if(size>bytes.size() || !read(addr,bytes.data(),size))return false;
    uint64_t h=0xcbf29ce484222325ull;
    for(size_t i=0;i<size;++i)h=(h^std::to_integer<uint8_t>(bytes[i]))*0x100000001b3ull;
    return h==expected;
  };
  return pin(0x825f9d48u,0xd0u,0xce1b701e2f1a01fcull) &&
         pin(0x825f89d0u,0x20u,0x6b4b08e97ab78292ull) &&
         pin(0x825f8b20u,0x20u,0xe15fc9067f2063d5ull) &&
         pin(0x82675dd0u,0x30u,0x999ef5f2ba055aa5ull);
}
struct OriginalPixelGroupAssets {
  std::array<uint32_t,16> assets{};
  uint16_t written=0;
};
inline constexpr uint32_t PixelGroupWord(const std::byte* p) noexcept {
  return (std::to_integer<uint32_t>(p[0])<<24) |
         (std::to_integer<uint32_t>(p[1])<<16) |
         (std::to_integer<uint32_t>(p[2])<<8) | std::to_integer<uint32_t>(p[3]);
}
template<class Read>
std::optional<OriginalPixelGroupAssets> ReadOriginalPixelGroupAssets(
    uint32_t context,uint32_t row,uint32_t parameters,uint32_t first,Read&& read) noexcept {
  constexpr uint64_t limit=uint64_t{1}<<32;
  const auto bytes=[&](uint32_t base,uint64_t offset,auto& out) noexcept {
    return base && uint64_t(base)+offset+out.size()<=limit &&
           read(static_cast<uint32_t>(uint64_t(base)+offset),out.data(),out.size());
  };
  std::array<std::byte,32> tables{};
  std::array<std::byte,12> record{};
  if(!parameters || !bytes(context,160,tables) || !bytes(row,0,record))return {};
  const auto group_table=PixelGroupWord(tables.data());
  const auto group_count=PixelGroupWord(tables.data()+4);
  const auto row_table=PixelGroupWord(tables.data()+24);
  const auto row_count=PixelGroupWord(tables.data()+28);
  if(!row_table || row<row_table || (row-row_table)%12u ||
     (row-row_table)/12u>=row_count)return {};
  const uint64_t expected=uint64_t(PixelGroupWord(record.data()))+std::to_integer<uint8_t>(record[8]);
  const auto groups=std::to_integer<uint8_t>(record[9]);
  if(expected!=first || expected+groups>group_count)return {};
  OriginalPixelGroupAssets out{};
  for(uint32_t i=0;i<groups;++i) {
    std::array<std::byte,4> group{};
    if(!bytes(group_table,(uint64_t(first)+i)*4u,group))return {};
    const auto packed=PixelGroupWord(group.data());
    const uint32_t slot=packed&511u,count=(packed>>9)&127u,index=packed>>16;
    for(uint32_t j=0;j<count && slot+j<16u;++j) {
      std::array<std::byte,4> asset{};
      if(!bytes(parameters,(uint64_t(index)+j)*16u,asset))return {};
      out.written|=uint16_t(1u<<(slot+j));
      out.assets[slot+j]=PixelGroupWord(asset.data());
    }
  }
  return out;
}
} // namespace hulk::eor::native
