#pragma once
// Bounded, byte-exact cache of immutable GPU allocation owners. Cache hits
// share physical storage, never source Draw IDs or mutable buffer handles.
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <list>
#include <map>
#include <memory>
#include <span>
#include <tuple>
#include <utility>
#include <vector>

namespace hulk::eor::gpu {
template<class Value> class ImmutableBufferCache {
 public:
  ImmutableBufferCache(size_t bytes,size_t entries,size_t max_payload)
      : budget_(bytes),max_entries_(entries),max_payload_(max_payload) {}
  ImmutableBufferCache(const ImmutableBufferCache&)=delete;
  ImmutableBufferCache& operator=(const ImmutableBufferCache&)=delete;
  const Value* Find(uint32_t kind,std::span<const std::byte> bytes) {
    if(!Eligible(bytes))return nullptr;
    const auto found=index_.find(MakeKey(kind,bytes));
    if(found==index_.end())return nullptr;
    auto item=found->second;
    if(!std::equal(bytes.begin(),bytes.end(),item->bytes.begin()))return nullptr;
    entries_.splice(entries_.begin(),entries_,item);
    // GPU COM owners such as Diligent::RefCntAutoPtr overload operator&
    // for output parameters. That is not the address of the cache value.
    return std::addressof(item->value);
  }
  void Remember(uint32_t kind,std::span<const std::byte> bytes,const Value& value) {
    if(!Eligible(bytes))return;
    const auto key=MakeKey(kind,bytes);
    if(index_.contains(key))return; // collision: leave the verified entry intact
    Insert(key,bytes,value);
  }
  // The live mesh uploader owns an immutable payload through this call.
  // Compute its key only once, including on a miss. The factory returns a
  // nullable owner; a failed allocation never poisons the cache. Collisions
  // still allocate independently and never replace the verified entry.
  template<class Create>
  Value FindOrCreate(uint32_t kind,std::span<const std::byte> bytes,Create&& create) {
    if(!Eligible(bytes))return std::forward<Create>(create)();
    const auto key=MakeKey(kind,bytes);
    const auto found=index_.find(key);
    if(found!=index_.end()) {
      auto item=found->second;
      if(std::equal(bytes.begin(),bytes.end(),item->bytes.begin())) {
        entries_.splice(entries_.begin(),entries_,item);
        return item->value;
      }
      return std::forward<Create>(create)();
    }
    auto value=std::forward<Create>(create)();
    if(value)try {Insert(key,bytes,value);}
             catch (...) { /* cache is optional; retain the successful allocation */ }
    return value;
  }
  size_t RetainedBytes() const noexcept {return used_;}
  size_t Size() const noexcept {return entries_.size();}
  void Clear() noexcept {index_.clear();entries_.clear();used_=0;}
 private:
  using Key=std::tuple<uint32_t,size_t,uint64_t>;
  struct Entry {Key key;std::vector<std::byte> bytes;Value value;};
  void Insert(const Key& key,std::span<const std::byte> bytes,const Value& value) {
    Entry entry{key,{bytes.begin(),bytes.end()},value};
    entries_.push_front(std::move(entry));
    try {
      if(!index_.emplace(key,entries_.begin()).second) {entries_.pop_front();return;}
    } catch (...) {entries_.pop_front();throw;}
    used_+=bytes.size();
    while(used_>budget_ || entries_.size()>max_entries_) {
      auto& old=entries_.back();
      used_-=old.bytes.size();index_.erase(old.key);entries_.pop_back();
    }
  }
  bool Eligible(std::span<const std::byte> bytes) const noexcept {
    return !bytes.empty() && max_entries_ && bytes.size()<=max_payload_ &&
           bytes.size()<=budget_ && budget_<=SIZE_MAX/2;
  }
  static Key MakeKey(uint32_t kind,std::span<const std::byte> bytes) noexcept {
    // Fast candidate selection only. Find always compares every byte.
    uint64_t hash=0xcbf29ce484222325ull;
    size_t i=0;
    for(;bytes.size()-i>=8;i+=8) {
      uint64_t word;std::memcpy(&word,bytes.data()+i,8);
      hash=(hash^word)*0x100000001b3ull;
    }
    for(;i<bytes.size();++i)
      hash=(hash^std::to_integer<uint8_t>(bytes[i]))*0x100000001b3ull;
    return {kind,bytes.size(),hash};
  }
  size_t budget_,max_entries_,max_payload_,used_=0;
  std::list<Entry> entries_;
  std::map<Key,typename std::list<Entry>::iterator> index_;
};
} // namespace hulk::eor::gpu
