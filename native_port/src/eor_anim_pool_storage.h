#pragma once
#include <bit>
#include <cstdint>
#include <stdexcept>

namespace hulk::eor::shared_anim {
// USA 826E56C0..826E5770. For original size classes <=2044,
// reserve 4096 bytes and thread floor(4088/stride)-1 free blocks
// backwards from the end. Return the lowest block. For larger sizes
// the backing allocation is direct. The backing allocator is external.
// Precondition: initialized storage, empty free list, nonaliasing backing
// allocation covering the entire requested size, valid 32-bit addresses.
template<class Ops> std::uint32_t GrowOriginalPoolStorage(std::uint32_t storage,Ops& ops) {
  const auto stride=ops.ReadWord(storage+8u);
  if(stride<4u || stride>0x7fffffffu)
    throw std::invalid_argument("original pool stride");
  const auto page=ops.AllocateBacking(stride<=2044u?4096u:stride,16u);
  if(!page)return 0u;
  auto block=page;
  if(stride<=2044u) {
    ops.WriteWord(page,ops.ReadWord(storage+4u));
    const auto live_stride=ops.ReadWord(storage+8u);
    ops.WriteWord(storage+4u,page);
    const auto count=4088u/live_stride;
    block=page+4096u-live_stride*count;
    for(std::uint32_t i=1u;i<count;++i) {
      const auto next=page+4096u-i*ops.ReadWord(storage+8u);
      const auto previous=ops.ReadWord(storage);
      ops.WriteWord(next,previous);
      ops.WriteWord(storage,next);
    }
  }
  ops.WriteWord(storage+12u,ops.ReadWord(storage+12u)+1u);
  return block;
}
// USA 826B2684..826B2714. Trim each storage before deciding whether
// the class is unused. The cached class is retained even at count zero.
// The storage trim/destruction and metadata release remain separate ABI
// boundaries. Caller owns original manager lock; do not relock here.
template<class Ops> void TrimOriginalUnusedPools(std::uint32_t manager,Ops& ops) {
  for(std::uint32_t bucket=0;bucket<53u;++bucket) {
    auto link=manager+4u*bucket;
    auto pool=ops.ReadWord(link);
    while(pool) {
      ops.TrimPoolStorage(pool+8u);
      const auto count=ops.ReadWord(pool+20u);
      const auto next=ops.ReadWord(pool+4u);
      if(!count && pool!=ops.ReadWord(manager+212u)) {
        ops.WriteWord(link,next);
        ops.DestroyPoolStorage(pool+8u);
        ops.ReleasePoolMetadata(pool);
        ops.WriteWord(manager+220u,ops.ReadWord(manager+220u)-1u);
      } else link=pool+4u;
      pool=next;
    }
  }
  ops.TrimPoolStorage(manager+224u);
}
// USA 826B0918..826B0958. The exact unsigned binary-tree lookup;
// +4 root, +20 key, +24 payload. Equal keys are not nearest matches.
template<class Ops> std::uint32_t FindOriginalTrackNode(std::uint32_t table,
    std::uint32_t key,Ops& ops) {
  auto node=ops.ReadWord(table+4u);
  while(node) {
    const auto current=ops.ReadWord(node+20u);
    if(key==current)return node;
    node=ops.ReadWord(node+(key>current?4u:0u));
  }
  return 0u;
}
// USA 825F0DC0..825F0E60. Remove old reverse link, insert new reverse
// link, then store key and phase. Missing primary key is a no-op;
// missing referenced target is invalid source state, not a guessed link.
// Table insert/erase operations remain external ownership boundaries.
template<class Ops> void SetOriginalTrackLink(std::uint32_t owner,
    std::uint32_t key,std::uint32_t new_link,float phase,Ops& ops) {
  const auto table=owner+48u;
  const auto node=FindOriginalTrackNode(table,key,ops);
  if(!node)return;
  const auto track=ops.ReadWord(node+24u);
  const auto old=ops.ReadWord(track+144u);
  const auto linked=[&](std::uint32_t k) {
    const auto n=FindOriginalTrackNode(table,k,ops);
    if(!n)throw std::invalid_argument("original linked track missing");
    return ops.ReadWord(n+24u);
  };
  if(old!=0xffffffffu)ops.EraseTrackKey(linked(old)+184u,key);
  if(new_link!=0xffffffffu)ops.InsertTrackKey(linked(new_link)+184u,key,track,0u);
  ops.WriteWord(track+144u,new_link);
  ops.WriteWord(track+148u,std::bit_cast<std::uint32_t>(phase));
}
} // namespace hulk::eor::shared_anim
