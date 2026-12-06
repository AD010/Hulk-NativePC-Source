#pragma once
#include <cstdint>

namespace hulk::eor::source_fields {
// USA 826CE960: accumulate free-block sizes (bit 31 is metadata),
// optionally report the largest. Preserve write order and modulo32 sum.
// Output addresses, if supplied, must not alias the free-list fields.
template<class Ops> void MeasureOriginalVmArena(std::uint32_t arena,
    std::uint32_t total,std::uint32_t largest,Ops& ops) {
  if(total)ops.WriteWord(total,0u);
  if(largest)ops.WriteWord(largest,0u);
  for(auto n=ops.ReadWord(arena);n;n=ops.ReadWord(n+12u)) {
    if(total)ops.WriteWord(total,ops.ReadWord(total)+(ops.ReadWord(n+4u)&0x7fffffffu));
    if(largest) {
      const auto size=ops.ReadWord(n+4u)&0x7fffffffu;
      const auto old=ops.ReadWord(largest);
      ops.WriteWord(largest,size>old?size:old);
    }
  }
}
// USA 826CE9E0 / 826CEA98: first suitable free block, walking from
// head or tail respectively. Requests >= cached failure size return 0.
// Alignment is clamped to >=4; bit-mask arithmetic is original, not
// a new power-of-two normalization. The block splitting routine
// 826CE6A8 remains a distinct backend boundary. Valid acyclic lists
// and non-overflowing address ranges are required for real allocation.
template<class Ops> std::uint32_t SearchOriginalVmArena(std::uint32_t arena,
    std::uint32_t size,std::uint32_t alignment,std::uint32_t metadata,
    std::uint32_t unused,bool reverse,Ops& ops) {
  (void)unused; // incoming r7 is saved by original but not forwarded
  if(size>=ops.ReadWord(arena+16u))return 0u;
  if(alignment<4u)alignment=4u;
  auto rounded=(size+3u)&~3u;
  if(rounded<8u)rounded=8u;
  const auto need=rounded+8u;
  for(auto n=ops.ReadWord(arena+(reverse?4u:0u));n;n=ops.ReadWord(n+(reverse?8u:12u))) {
    const auto bytes=ops.ReadWord(n+4u)&0x7fffffffu;
    if(bytes<need)continue;
    if(reverse) {
      const auto end=n+bytes-rounded;
      const auto pad=end&(alignment-1u);
      if(bytes>=need+pad)return ops.CarveVmArenaBlock(arena,end-pad,size,n,metadata);
    } else {
      const auto start=n+8u;
      const auto rem=start&(alignment-1u);
      const auto pad=rem?alignment-rem:0u;
      if(bytes>=need+pad)return ops.CarveVmArenaBlock(arena,start+pad,size,n,metadata);
    }
  }
  ops.WriteWord(arena+16u,rounded);
  return 0u;
}
} // namespace hulk::eor::source_fields

namespace hulk::eor::source_fields {
// USA 826BA7A4..826BA900. Scratch corresponds to original stack+80,
// with two words available. Raw path uses the global manager via 826B4340.
// Descriptor exhaustion with successful arena allocation is an original
// invalid store (at zero); Ops must enforce address-space access checks.
// On failed managed allocation the original restores the descriptor before
// unlocking, measures free blocks, then calls the pool release boundary.
template<class Ops> std::uint32_t AllocateOriginalVmHeapToken(std::uint32_t manager,
    std::uint32_t first,std::uint32_t second,std::uint32_t size,
    std::uint32_t alignment,std::uint32_t metadata,std::uint32_t extra,
    std::uint32_t scratch,Ops& ops) {
  if(!ops.ReadByte(manager) || size==4096u) {
    const auto raw=ops.AllocateVmRaw(size,alignment,metadata,extra);
    if(raw)return raw|1u;
    MeasureOriginalVmArena(manager+4u,scratch,scratch+4u,ops);
    return 0u;
  }
  if(ops.ReadByte(0x82ed2ac0u))ops.LockVmHeap(manager+44u,0xffffffffu);
  const auto descriptor=ops.ReadWord(manager+196u);
  if(descriptor)ops.WriteWord(manager+196u,ops.ReadWord(descriptor));
  ops.WriteWord(scratch,descriptor);
  const auto block=SearchOriginalVmArena(manager+4u,size,alignment,metadata,extra,false,ops);
  if(block) {
    ops.WriteWord(manager+228u,ops.ReadWord(manager+228u)+1u);
    ops.WriteWord(descriptor,block);
    ops.WriteHalf(descriptor+10u,first&0xffffu);
    ops.WriteWord(descriptor+4u,second);
    ops.WriteHalf(descriptor+8u,alignment&0xffffu);
    const auto old=ops.ReadWord(manager+192u);
    ops.WriteWord(manager+192u,descriptor>old?ops.ReadWord(scratch):old);
  } else if(descriptor) {
    ops.WriteWord(descriptor,ops.ReadWord(manager+196u));
    ops.WriteWord(manager+196u,descriptor);
  }
  if(ops.ReadByte(0x82ed2ac0u))ops.UnlockVmHeap(manager+44u);
  if(block)return descriptor;
  MeasureOriginalVmArena(manager+4u,scratch+4u,scratch,ops);
  ops.ReleaseVmDescriptorPool(descriptor,12u,12u);
  return 0u;
}
} // namespace hulk::eor::source_fields
