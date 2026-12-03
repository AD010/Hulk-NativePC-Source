#pragma once
#include <cstddef>
#include <list>
#include <map>
#include <memory>

namespace hulk::eor::gpu {
// Archive generation is immutable and keys include format/view identity.
// Budget measures retained upload payload, NOT total driver VRAM. Material
// and in-flight owners remain authoritative even after cache eviction.
// Externally synchronized; no graphics API dependency.
template<class Key,class Image> class ArchiveTextureRetention final {
 public:
  using Owner=std::shared_ptr<const Image>;
  ArchiveTextureRetention(size_t byte_limit,size_t entry_limit)
      :byte_limit_(byte_limit),entry_limit_(entry_limit) {}
  ArchiveTextureRetention(const ArchiveTextureRetention&)=delete;
  ArchiveTextureRetention& operator=(const ArchiveTextureRetention&)=delete;
  Owner Find(const Key& key) {
    auto it=entries_.find(key);
    if(it==entries_.end())return {};
    auto value=it->second.weak.lock();
    if(!value){entries_.erase(it);return {};}
    Retain(it,value);
    return value;
  }
  void Remember(const Key& key,const Owner& value,size_t bytes) {
    if(!value || !bytes)return;
    if(Find(key))return;
    auto [it,inserted]=entries_.try_emplace(key);
    if(!inserted)return;
    it->second.weak=value;it->second.bytes=bytes;
    Retain(it,value);
    // Retired weak keys are bounded by the original indexed resource set.
    // Periodic cleanup also removes externally released oversized images.
    if(++admissions_==256u) {
      admissions_=0;
      for(auto p=entries_.begin();p!=entries_.end();) {
        if(p->second.weak.expired())p=entries_.erase(p);
        else ++p;
      }
    }
  }
  size_t RetainedCount() const noexcept {return order_.size();}
  size_t RetainedBytes() const noexcept {return used_;}
  void Clear() noexcept {
    entries_.clear();order_.clear();used_=0;admissions_=0;
  }
 private:
  struct Entry {
    std::weak_ptr<const Image> weak;
    Owner strong;
    size_t bytes=0;
    typename std::list<Key>::iterator order{};
  };
  using Map=std::map<Key,Entry>;
  void DropOldest() {
    auto it=entries_.find(order_.back());
    auto& e=it->second;
    used_-=e.bytes;
    e.strong.reset();
    order_.pop_back();
    if(e.weak.expired())entries_.erase(it);
  }
  void Retain(typename Map::iterator it,const Owner& value) {
    auto& e=it->second;
    if(e.strong) {
      order_.splice(order_.begin(),order_,e.order);
      return;
    }
    if(!entry_limit_ || e.bytes>byte_limit_)return;
    while(!order_.empty() &&
          (e.bytes>byte_limit_-used_ || order_.size()>=entry_limit_))
      DropOldest();
    order_.push_front(it->first);
    e.order=order_.begin();e.strong=value;used_+=e.bytes;
  }
  Map entries_;
  std::list<Key> order_;
  size_t byte_limit_,entry_limit_,used_=0,admissions_=0;
};
} // namespace hulk::eor::gpu
