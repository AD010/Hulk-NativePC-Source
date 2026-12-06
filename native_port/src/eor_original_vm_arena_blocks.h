#pragma once
#include <cstdint>

namespace hulk::eor::source_fields {
// USA 826CE6B0..826CE8AC. Bit 31 marks free physical blocks;
// header +0 is physical predecessor, +4 size, free links +8/+12.
// Valid, nonoverlapping arena storage and a fitting candidate required.
template<class Ops> std::uint32_t CarveOriginalVmArenaBlock(std::uint32_t arena,
    std::uint32_t address,std::uint32_t size,std::uint32_t node,
    std::uint32_t metadata,Ops& ops) {
  (void)metadata; // r7 overwritten by original prefix calculation
  constexpr std::uint32_t free_bit=0x80000000u,mask=0x7fffffffu;
  auto rounded=(size+3u)&~3u;if(rounded<8u)rounded=8u;
  auto allocated=rounded+8u;
  const auto bytes=ops.ReadWord(node+4u)&mask;
  const auto header=address-8u;
  const auto prefix=header-node;
  const auto suffix=node+bytes-address-rounded;
  const auto physical_next=[&](std::uint32_t p){return p<ops.ReadWord(arena+12u)?p:0u;};
  std::uint32_t previous_free;
  if(prefix>=17u) {
    previous_free=node;
    if(const auto next=physical_next(node+bytes))ops.WriteWord(next,header);
    ops.WriteWord(header,node);
    ops.WriteWord(node+4u,(ops.ReadWord(node+4u)&free_bit)|prefix);
  } else {
    previous_free=ops.ReadWord(node+8u);
    if(previous_free)ops.WriteWord(previous_free+12u,ops.ReadWord(node+12u));
    else ops.WriteWord(arena,ops.ReadWord(node+12u));
    if(const auto next=ops.ReadWord(node+12u))ops.WriteWord(next+8u,ops.ReadWord(node+8u));
    else ops.WriteWord(arena+4u,ops.ReadWord(node+8u));
    if(prefix) {
      const auto prev=ops.ReadWord(node);
      const auto next=physical_next(node+(ops.ReadWord(node+4u)&mask));
      ops.WriteWord(header,prev);
      if(next)ops.WriteWord(next,header);
      if(prev) {
        const auto old=ops.ReadWord(prev+4u);
        ops.WriteWord(prev+4u,((old+prefix)&mask)|(old&free_bit));
      } else ops.WriteWord(arena+8u,header);
    }
  }
  const auto combined=suffix+allocated;
  ops.WriteWord(header+4u,(ops.ReadWord(header+4u)&free_bit)|(combined&mask));
  if(suffix>=17u) {
    const auto tail=header+allocated;
    ops.WriteWord(tail,header);ops.WriteWord(tail+4u,suffix|free_bit);
    if(const auto next=physical_next(header+(ops.ReadWord(header+4u)&mask)))ops.WriteWord(next,tail);
    if(previous_free) {
      if(const auto next=ops.ReadWord(previous_free+12u)) {
        ops.WriteWord(next+8u,tail);
        ops.WriteWord(tail+12u,ops.ReadWord(previous_free+12u));
        ops.WriteWord(previous_free+12u,tail);ops.WriteWord(tail+8u,previous_free);
      } else {
        ops.WriteWord(tail+8u,ops.ReadWord(arena+4u));
        ops.WriteWord(ops.ReadWord(arena+4u)+12u,tail);
        ops.WriteWord(tail+12u,0u);ops.WriteWord(arena+4u,tail);
      }
    } else {
      ops.WriteWord(tail+12u,ops.ReadWord(arena));
      if(const auto next=ops.ReadWord(arena))ops.WriteWord(next+8u,tail);
      else ops.WriteWord(arena+4u,tail);
      ops.WriteWord(tail+8u,0u);ops.WriteWord(arena,tail);
    }
  } else allocated=combined;
  ops.WriteWord(header+4u,allocated&mask);
  ops.WriteWord(0x82ed31b8u,ops.ReadWord(0x82ed31b8u)+1u);
  return address;
}
// USA 826CE460..826CE620. Retire a live allocated block, merging
// physical free neighbors and maintaining the address-ordered free list.
// Double-free, invalid pointer and malformed arena are not valid inputs.
template<class Ops> std::uint32_t ReleaseOriginalVmArenaBlock(std::uint32_t arena,
    std::uint32_t address,Ops& ops) {
  if(!address)return 0u;
  constexpr std::uint32_t free_bit=0x80000000u,mask=0x7fffffffu;
  auto node=address-8u;
  const auto size=ops.ReadWord(node+4u)|free_bit;
  const auto physical_next=[&](std::uint32_t p){return p<ops.ReadWord(arena+12u)?p:0u;};
  auto next=node+(size&mask);
  ops.WriteWord(node+4u,size);
  next=physical_next(next);
  const auto prev=ops.ReadWord(node);
  if(prev && (ops.ReadWord(prev+4u)&free_bit)) {
    const auto old=ops.ReadWord(prev+4u);
    ops.WriteWord(prev+4u,((old+size)&mask)|(old&free_bit));
    if(next)ops.WriteWord(next,prev);
    node=prev;
  } else if(prev) {
    auto after=next && (ops.ReadWord(next+4u)&free_bit)?next:ops.ReadWord(arena);
    if(after!=next || !next || !(ops.ReadWord(next+4u)&free_bit)) {
      while(after && after<=node)after=ops.ReadWord(after+12u);
    }
    if(after) {
      if(const auto before=ops.ReadWord(after+8u)) {
        ops.WriteWord(before+12u,node);
        ops.WriteWord(node+8u,ops.ReadWord(after+8u));
        ops.WriteWord(after+8u,node);ops.WriteWord(node+12u,after);
      } else {
        ops.WriteWord(node+12u,after);ops.WriteWord(after+8u,node);
        ops.WriteWord(node+8u,0u);ops.WriteWord(arena,node);
      }
    } else {
      ops.WriteWord(node+8u,ops.ReadWord(arena+4u));
      if(const auto tail=ops.ReadWord(arena+4u))ops.WriteWord(tail+12u,node);
      else ops.WriteWord(arena,node);
      ops.WriteWord(node+12u,0u);ops.WriteWord(arena+4u,node);
    }
  } else {
    ops.WriteWord(node+12u,ops.ReadWord(arena));
    if(const auto head=ops.ReadWord(arena))ops.WriteWord(head+8u,node);
    else ops.WriteWord(arena+4u,node);
    ops.WriteWord(node+8u,0u);ops.WriteWord(arena,node);
  }
  if(next && (ops.ReadWord(next+4u)&free_bit)) {
    const auto old=ops.ReadWord(node+4u),next_size=ops.ReadWord(next+4u);
    ops.WriteWord(node+4u,((old+next_size)&mask)|(old&free_bit));
    if(const auto after=physical_next(next+(ops.ReadWord(next+4u)&mask)))ops.WriteWord(after,node);
    ops.WriteWord(node+12u,ops.ReadWord(next+12u));
    if(const auto after=ops.ReadWord(next+12u))ops.WriteWord(after+8u,node);
    else ops.WriteWord(arena+4u,node);
  }
  const auto result=ops.ReadWord(node+4u)&mask;
  if(result>=ops.ReadWord(arena+16u))ops.WriteWord(arena+16u,result+1u);
  return result;
}
} // namespace hulk::eor::source_fields
