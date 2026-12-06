#pragma once
#include "eor_original_vm_arena_blocks.h"

namespace hulk::eor::source_fields {
// USA 826CE2C8: initialize a caller-owned range, aligned to 4 bytes.
// Ranges shorter than a free header initialize an empty arena.
template<class Ops> void InitializeOriginalVmArena(std::uint32_t arena,
    std::uint32_t base,std::uint32_t size,Ops& ops) {
  auto start=(base+3u)&~3u;
  auto bytes=(base-start+size)&~3u;
  if(bytes>=16u) {
    ops.WriteWord(start,0u);ops.WriteWord(start+12u,0u);
    ops.WriteWord(start+8u,0u);ops.WriteWord(start+4u,bytes|0x80000000u);
  } else {start=0u;bytes=0u;}
  ops.WriteWord(arena+8u,start);ops.WriteWord(arena+4u,start);
  ops.WriteWord(arena,start);ops.WriteWord(arena+12u,start+bytes);
  ops.WriteWord(arena+16u,bytes+1u);
}
// USA 826CE328, 826CE628, 826CE648. The free tail end is not
// necessarily the end of the arena. A non-null payload must be live.
template<class Ops> std::uint32_t OriginalVmFreeTailEnd(std::uint32_t arena,Ops& ops) {
  const auto tail=ops.ReadWord(arena+4u);
  return tail?tail+(ops.ReadWord(tail+4u)&0x7fffffffu):0u;
}
template<class Ops> std::uint32_t OriginalVmPayloadSize(std::uint32_t address,Ops& ops) {
  return address?(ops.ReadWord(address-4u)&0x7fffffffu)-8u:0u;
}
template<class Ops> bool OriginalVmPreviousBlockFree(std::uint32_t address,Ops& ops) {
  const auto previous=ops.ReadWord(address-8u);
  return previous && (ops.ReadWord(previous+4u)&0x80000000u);
}
// USA 826CE420: original unsigned alignment mask, no normalization.
template<class Ops> bool CanRealignOriginalVmArenaBlock(std::uint32_t address,
    std::uint32_t alignment,Ops& ops) {
  const auto previous=ops.ReadWord(address-8u);
  return previous && (ops.ReadWord(previous+4u)&0x80000000u) &&
      ((previous+alignment+7u)&~(alignment-1u))<address;
}
// USA 826CE35C..826CE400: extend backwards, moving only the header.
// Caller supplies a multiple-of-four growth within the existing arena.
// MoveVmArenaBytes denotes original overlap-safe 827399F0.
template<class Ops> std::uint32_t ExtendOriginalVmArenaBlockBackward(std::uint32_t arena,
    std::uint32_t address,std::uint32_t growth,Ops& ops) {
  if(!growth)return address;
  const auto header=address-8u;
  const auto previous=ops.ReadWord(header);
  if(!previous)return 0u;
  const auto old=ops.ReadWord(previous+4u);
  if(!(old&0x80000000u)||(old&0x7fffffffu)<growth+16u)return 0u;
  ops.WriteWord(previous+4u,((old-growth)&0x7fffffffu)|(old&0x80000000u));
  const auto next=header+(ops.ReadWord(header+4u)&0x7fffffffu);
  const auto following=next<ops.ReadWord(arena+12u)?next:0u;
  const auto new_header=header-growth;
  ops.MoveVmArenaBytes(new_header,header,8u);
  if(following)ops.WriteWord(following,new_header);
  const auto length=ops.ReadWord(new_header+4u);
  ops.WriteWord(new_header+4u,((length+growth)&0x7fffffffu)|(length&0x80000000u));
  return new_header+8u;
}
// USA 826CE8CC..826CE950: release, move all but the first 8 payload
// bytes, carve from the merged previous free block, restore saved bytes.
// Valid live blocks contain at least 8 payload bytes; no host ABI claim.
template<class Ops> std::uint32_t RealignOriginalVmArenaBlock(std::uint32_t arena,
    std::uint32_t address,std::uint32_t alignment,Ops& ops) {
  const auto previous=ops.ReadWord(address-8u);
  if(!previous||!(ops.ReadWord(previous+4u)&0x80000000u))return address;
  const auto dest=(previous+alignment+7u)&~(alignment-1u);
  if(dest>=address)return address;
  const auto size=OriginalVmPayloadSize(address,ops);
  ReleaseOriginalVmArenaBlock(arena,address,ops);
  const auto first=ops.ReadWord(address),second=ops.ReadWord(address+4u);
  ops.MoveVmArenaBytes(dest+8u,address+8u,size-8u);
  CarveOriginalVmArenaBlock(arena,dest,size,previous,0u,ops);
  ops.WriteWord(dest,first);ops.WriteWord(dest+4u,second);
  return dest;
}
} // namespace hulk::eor::source_fields
