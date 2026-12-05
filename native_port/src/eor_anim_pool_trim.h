#pragma once
#include <cstdint>
#include <stdexcept>

namespace hulk::eor::shared_anim {
// USA 826E5794..826E5974. Exact source list partition and reconstruction.
// Page headers +0 link to the next page, +4 temporarily collect free
// blocks. Only pages containing the full original number of free blocks
// are returned to the backing allocator. Valid original nonoverlapping
// pages and free nodes are required; caller owns the source pool lock.
// Backing release must not mutate unrelated pool state or reuse live pages.
template<class Ops> void TrimOriginalPoolStorage(std::uint32_t storage,Ops& ops) {
  const auto stride=ops.ReadWord(storage+8u);
  if(!stride)return;
  if(stride>0x7fffffffu || stride<4u)throw std::invalid_argument("original pool stride");
  if(stride>2044u) {
    auto block=ops.ReadWord(storage);
    while(block) {
      ops.WriteWord(storage,ops.ReadWord(block));
      ops.ReleaseBacking(block);
      block=ops.ReadWord(storage);
    }
    return;
  }
  std::uint32_t last_unaligned=0u;
  for(auto page=ops.ReadWord(storage+4u);page;page=ops.ReadWord(page)) {
    if((page&4095u) && page>last_unaligned)last_unaligned=page;
    ops.WriteWord(page+4u,0u);
  }
  const auto threshold=last_unaligned+4096u;
  std::uint32_t high=0u,low=0u,low_tail=0u;
  auto page=ops.ReadWord(storage+4u);
  while(page) {
    const auto next=ops.ReadWord(page);
    if(page>=threshold) {ops.WriteWord(page,high);high=page;}
    else {ops.WriteWord(page,low);if(!low_tail)low_tail=page;low=page;}
    page=next;
  }
  auto block=ops.ReadWord(storage);
  while(block) {
    const auto next=ops.ReadWord(block);
    std::uint32_t owner;
    if(block>=threshold)owner=block&~4095u;
    else {
      owner=low;
      while(owner && (block<owner || block>=owner+4096u))owner=ops.ReadWord(owner);
      if(!owner)throw std::invalid_argument("original free block lacks page");
    }
    ops.WriteWord(block,ops.ReadWord(owner+4u));
    ops.WriteWord(owner+4u,block);
    block=next;
  }
  if(low_tail){ops.WriteWord(low_tail,high);page=low;}
  else page=high;
  const auto capacity=4088u/ops.ReadWord(storage+8u);
  ops.WriteWord(storage,0u);ops.WriteWord(storage+4u,0u);
  while(page) {
    auto head=ops.ReadWord(page+4u);
    const auto next_page=ops.ReadWord(page);
    std::uint32_t count=0u;
    for(auto node=head;node;node=ops.ReadWord(node))++count;
    if(count==capacity)ops.ReleaseBacking(page);
    else {
      while(head) {
        const auto previous=ops.ReadWord(storage);
        const auto next=ops.ReadWord(head);
        ops.WriteWord(head,previous);ops.WriteWord(storage,head);head=next;
      }
      ops.WriteWord(page,ops.ReadWord(storage+4u));ops.WriteWord(storage+4u,page);
    }
    page=next_page;
  }
}
// USA 826E59EC..826E5A38. Large size classes use trim and preserve
// the live count. Small classes clear all pages, then reset page/count.
// Valid only when the original owner has authority to destroy the pool.
template<class Ops> void DestroyOriginalPoolStorage(std::uint32_t storage,Ops& ops) {
  const auto stride=ops.ReadWord(storage+8u);
  if(stride>2044u){TrimOriginalPoolStorage(storage,ops);return;}
  auto page=ops.ReadWord(storage+4u);
  ops.WriteWord(storage,0u);
  while(page) {
    const auto next=ops.ReadWord(page);ops.ReleaseBacking(page);page=next;
  }
  ops.WriteWord(storage+4u,0u);ops.WriteWord(storage+12u,0u);
}
} // namespace hulk::eor::shared_anim
