#pragma once
#include <algorithm>
#include <cstddef>
#include <list>
#include <iterator>
#include <map>
#include <memory>
#include <utility>
#include <vector>

namespace hulk::eor::gpu {
// Device-owner-thread LRU. Group identity narrows the candidates; the
// caller must compare the entire effective immutable graphics state.
// Only cache references are retired; existing material owners stay live.
template<class Group,class Value>
class RecentVariantCache {
 public:
  explicit RecentVariantCache(size_t capacity):capacity_(capacity){}
  RecentVariantCache(const RecentVariantCache&)=delete;
  RecentVariantCache& operator=(const RecentVariantCache&)=delete;
  template<class Match> const Value* Find(const Group& group,Match&& match) {
    const auto found=groups_.find(group);
    if(found==groups_.end())return nullptr;
    auto& entries=found->second;
    for(size_t i=0;i<entries.size();++i) {
      auto it=entries[i];
      if(!match(it->value))continue;
      if(i)std::swap(entries[0],entries[i]);
      order_.splice(order_.begin(),order_,it);
      return std::addressof(it->value);
    }
    return nullptr;
  }
  // Call only after a miss and successful creation. Keep the old cache
  // intact if allocating the new group/entry fails.
  void Remember(const Group& group,Value value) {
    if(!capacity_)return;
    order_.push_front(Node{group,std::move(value)});
    try {
      auto [found,inserted]=groups_.try_emplace(group);
      try {found->second.push_back(order_.begin());}
      catch(...) {if(inserted)groups_.erase(found);throw;}
    } catch(...) {order_.pop_front();throw;}
    auto& entries=groups_.find(group)->second;
    if(entries.size()>1)std::swap(entries.front(),entries.back());
    while(order_.size()>capacity_) {
      const auto victim=std::prev(order_.end());
      const auto found=groups_.find(victim->group);
      auto& old=found->second;
      const auto pos=std::find(old.begin(),old.end(),victim);
      old.erase(pos);
      if(old.empty())groups_.erase(found);
      order_.erase(victim);
    }
  }
  size_t Size() const noexcept{return order_.size();}
  void Clear() noexcept {groups_.clear();order_.clear();}
 private:
  struct Node{Group group;Value value;};
  using List=std::list<Node>;
  size_t capacity_;
  List order_;
  std::map<Group,std::vector<typename List::iterator>> groups_;
};
} // namespace hulk::eor::gpu
