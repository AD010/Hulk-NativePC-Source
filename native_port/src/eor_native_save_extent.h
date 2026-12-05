#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

namespace hulk::eor {
// Original PC 004C4C10 and USA 8230D200. Both sum four 8-byte
// linked-list tables, a 12-byte record table, two further 8-byte
// tables and a 20-byte table. The fixed sections differ by platform.
// Only counts are recovered here; record semantics remain unchanged.
struct OriginalSaveExtentCounts {
  std::array<uint32_t,4> lists{};
  uint32_t records12=0,records8a=0,records8b=0,records20=0;
  bool operator==(const OriginalSaveExtentCounts&) const = default;
};
struct OriginalSaveExtent {uint32_t declared=0,rounded=0;};
inline constexpr std::optional<OriginalSaveExtent> ComputeOriginalSaveExtent(
    const OriginalSaveExtentCounts& c,bool usa) noexcept {
  uint64_t bytes=usa?16521u:2181u; // includes the original 12-byte header
  for(const auto n:c.lists)bytes+=uint64_t(n)*8u;
  bytes+=uint64_t(c.records12)*12u+uint64_t(c.records8a)*8u+
         uint64_t(c.records8b)*8u+uint64_t(c.records20)*20u;
  const auto rounded=(bytes+31u)&~uint64_t(31u);
  if(rounded>(16u<<20))return {};
  return OriginalSaveExtent{static_cast<uint32_t>(bytes),static_cast<uint32_t>(rounded)};
}
inline constexpr uint32_t kOriginalUsaSaveExtentMethod=0x8230d200u;
// Source-authenticated size-only leaf. Never modify guest lists, buffer
// contents or the caller's serializer state. Failure retains original code.
template<class Read>
std::optional<uint64_t> NativeSaveExtentRoute(uint32_t method,uint64_t lr,
    Read&& read) noexcept try {
  if(method!=kOriginalUsaSaveExtentMethod)return {};
  uint32_t call_word=0;
  switch(lr) {
    case 0x8230aa88u:call_word=0x4be2b2edu;break; // writer
    case 0x8230ab28u:call_word=0x4be2b24du;break; // reader
    case 0x8230ac30u:call_word=0x4be2b145u;break; // allocation size
    default:return {};
  }
  const auto word=[&](uint32_t address)->std::optional<uint32_t>{
    if(!address || (address&3u) || address>UINT32_MAX-3u)return {};
    std::array<std::byte,4> b{};
    if(!read(address,b.data(),b.size()))return {};
    uint32_t v=0;for(auto x:b)v=(v<<8)|std::to_integer<uint8_t>(x);
    return v;
  };
  if(word(static_cast<uint32_t>(lr)-4u)!=call_word)return {};
  // Both veneers use lis/addi/mtctr/bctr with signed low immediates.
  // Pin the actual targets as well as the count routine's full body.
  struct Pin {uint32_t address,size;uint64_t fnv;};
  constexpr std::array<Pin,5> pins{{
    {0x82135d70u,16u,0x7e4b5c3db8d2c4deull},
    {0x8230d200u,176u,0x8d80f21c000f708dull},
    {0x8215d560u,16u,0xc3a27712c08e866cull},
    {0x822fbfb8u,40u,0x132fd69d4eb42068ull},
    {0x826b1770u,32u,0xd33081e6a3edfcfdull}
  }};
  std::array<std::byte,176> code{};
  for(const auto& pin:pins) {
    if(!read(pin.address,code.data(),pin.size))return {};
    uint64_t h=0xcbf29ce484222325ull;
    for(size_t i=0;i<pin.size;++i)h=(h^std::to_integer<uint8_t>(code[i]))*0x100000001b3ull;
    if(h!=pin.fnv)return {};
  }
  // Original 822FBFB8 selects list+8; 826B1770 follows node+16.
  // Bounded Brent cycle detection: no allocation, no unchecked walk.
  const auto list_count=[&](uint32_t head)->std::optional<uint32_t>{
    const auto first=word(head);
    if(!first)return {};
    uint32_t node=*first,checkpoint=node,count=0,power=1,distance=0;
    while(node) {
      if((node&3u) || node>UINT32_MAX-19u || count==65536u)return {};
      const auto next=word(node+16u);
      if(!next)return {};
      node=*next;++count;++distance;
      if(node && node==checkpoint)return {};
      if(distance==power){checkpoint=node;power*=2u;distance=0;}
    }
    return count;
  };
  const auto capture=[&]()->std::optional<OriginalSaveExtentCounts>{
    OriginalSaveExtentCounts c;
    const auto a=list_count(0x82e53b18u),b=list_count(0x82e53b30u);
    const auto d12=word(0x82e53b8cu);
    const auto d=list_count(0x82e53b78u),e=list_count(0x82e53b68u);
    const auto d8a=word(0x82e57c00u),d8b=word(0x82e53b98u),d20=word(0x82e57bf4u);
    if(!a || !b || !d || !e || !d12 || !d8a || !d8b || !d20)return {};
    c.lists={*a,*b,*d,*e};c.records12=*d12;c.records8a=*d8a;
    c.records8b=*d8b;c.records20=*d20;return c;
  };
  const auto counts=capture();if(!counts)return {};
  const auto extent=ComputeOriginalSaveExtent(*counts,true);if(!extent)return {};
  if(capture()!=counts)return {}; // changing live state must stay original
  // 8230D200 returns the payload size BEFORE adding the header/rounding.
  return uint64_t(extent->declared-12u);
} catch (...) {return {};}
} // namespace hulk::eor
