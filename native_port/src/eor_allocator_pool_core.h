#pragma once
#include <array>
#include <cstdint>
#include <cassert>

namespace hulk::eor::allocator {
// Original logical pool state. Address is a 32-bit allocator-backend token,
// never a truncated host pointer. The backend owns pages and word accesses.
struct Pool {
  std::uint32_t free_head=0, pages=0, stride=0, live=0;
  bool mode=false;
  // USA 826E56B0 / 826B23E8. Fresh slab returns the lowest slot; the
  // remaining slots are linked in ascending address order, ending at zero.
  template<class Backend> std::uint32_t Acquire(Backend& b) {
    assert(stride>=4 && stride<=0x7fffffffu);
    if(free_head){const auto p=free_head;free_head=b.ReadWord(p);++live;return p;}
    if(stride>2044){const auto p=b.Allocate(stride,16u);if(p)++live;return p;}
    const auto page=b.Allocate(4096u,16u);
    if(!page)return 0;
    assert(page<=0xffffefffu);
    b.WriteWord(page,pages);pages=page;
    const auto count=4088u/stride;
    for(std::uint32_t i=1;i<count;++i){
      const auto slot=page+4096u-i*stride;
      b.WriteWord(slot,free_head);free_head=slot;
    }
    ++live;return page+4096u-count*stride;
  }
  // USA 826B2418. Null release does not change the pool. Original caller
  // guarantees a live block of this pool; the first word becomes a link.
  template<class Backend> void Release(std::uint32_t p,Backend& b) {
    if(!p)return;
    b.WriteWord(p,free_head);free_head=p;--live;
  }
};
// USA 826B27A0 / 826B2348. Pool records are backend-owned (28 bytes in
// original). The cache compares size ONLY, intentionally not the bucket.
struct PoolRecord { std::uint32_t size=0; PoolRecord* next=nullptr; Pool pool; };
struct Router {
  std::array<PoolRecord*,53> buckets{};
  PoolRecord* cached=nullptr;
  std::uint32_t cached_size=0xffffffffu, count=0;
  bool mode=false;
  PoolRecord* Find(std::uint32_t size,unsigned bucket) const {
    assert(bucket<buckets.size());
    if(size==cached_size)return cached;
    for(auto* p=buckets[bucket];p;p=p->next)if(p->size==size)return p;
    return nullptr;
  }
  template<class Backend> std::uint32_t Acquire(std::uint32_t size,unsigned bucket,Backend& b) {
    assert(bucket<buckets.size() && size<=0x7fffffffu);
    auto* p=Find(size,bucket);
    if(!p){
      p=b.NewRecord();if(!p)return 0;
      *p={};p->size=size;p->pool.stride=size<4u?4u:size;p->pool.mode=mode;
      p->next=buckets[bucket];buckets[bucket]=p;++count;
    }
    cached=p;cached_size=size;
    auto result=p->pool.Acquire(b);
    if(!result){Reclaim(b);result=p->pool.Acquire(b);}
    return result;
  }
  // USA 826B2678. Trim every pool; remove empty noncached records.
  // The page-level trim and metadata allocator remain backend contracts.
  template<class Backend> void Reclaim(Backend& b) {
    for(auto& head:buckets){
      auto** link=&head;
      while(auto* p=*link){
        b.Trim(p->pool);
        if(!p->pool.live && p!=cached){
          *link=p->next;b.DestroyRecord(p);--count;
        }else link=&p->next;
      }
    }
    b.TrimRecords();
  }
  template<class Backend> void Release(std::uint32_t addr,std::uint32_t size,unsigned bucket,Backend& b) {
    if(!addr)return;
    auto* p=Find(size,bucket);assert(p);cached=p;cached_size=size;
    p->pool.Release(addr,b);
  }
};
} // namespace hulk::eor::allocator
