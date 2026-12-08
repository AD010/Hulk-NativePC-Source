#pragma once
#include <array>
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <utility>
#include <vector>

namespace hulk::eor::gpu {
// Native resource lifetime queue. Only an actual host fence or successful
// host idle barrier may retire submitted resources. A source sequence is
// opaque retirement metadata, never a GPU-completion signal.
// All methods are render-thread-only. No packet stream, guest ring,
// console registers or platform-specific graphics runtime are required.
class NativeGpuCompletionQueue final {
 public:
  static constexpr std::size_t Capacity=3;
  using Owners=std::vector<std::shared_ptr<const void>>;
  bool Empty() const noexcept {return count_==0;}
  bool Full() const noexcept {return count_==Capacity;}
  std::size_t Size() const noexcept {return count_;}
  uint64_t NextSignal() const noexcept {
    // UINT64_MAX is reserved as an invalid/device-loss observation.
    return last_signal_>=UINT64_MAX-1u?0:last_signal_+1;
  }
  uint64_t FrontSignal() const noexcept {return count_?entries_[first_].signal:0;}
  uint64_t BackSignal() const noexcept {return count_?entries_[(first_+count_-1)%Capacity].signal:0;}
  bool AcceptsObservation(uint64_t done) const noexcept {
    return done!=UINT64_MAX && done<=last_signal_ && done>=observed_;
  }
  // Reserve ownership before any GPU submission. The fixed queue cannot
  // allocate; swapping transfers the already constructed owner vector.
  bool Reserve(uint64_t frame,Owners& owners) noexcept {
    if(!frame || Full() || (count_ && (!Back().signal || frame<=Back().frame)))return false;
    auto& entry=entries_[(first_+count_)%Capacity];
    entry.frame=frame;entry.signal=0;entry.owners.swap(owners);
    ++count_;
    return true;
  }
  // Geometric growth avoids reallocating the entire retained owner list
  // at every Draw segment. Keep overflow checks independent of allocator.
  static constexpr std::size_t OwnerCapacity(std::size_t capacity,
      std::size_t required,std::size_t maximum) noexcept {
    if(required>maximum || capacity>maximum)return 0;
    if(required<=capacity)return capacity;
    const auto growth=capacity/2u+1u;
    const auto grown=growth>maximum-capacity?maximum:capacity+growth;
    return (std::max)(required,grown);
  }
  // A live frame may already have submitted a prefix. Append strong
  // owners to that same uncommitted reservation before recording suffix.
  bool AppendOwners(uint64_t frame,Owners& owners) noexcept {
    if(!count_ || Back().frame!=frame || Back().signal)return false;
    auto& retained=Back().owners;
    if(owners.size()>retained.max_size()-retained.size())return false;
    const auto required=retained.size()+owners.size();
    if(required>retained.capacity()) {
      const auto capacity=OwnerCapacity(retained.capacity(),required,retained.max_size());
      if(capacity<required)return false;
      try {retained.reserve(capacity);}
      catch(...) {return false;}
    }
    for(auto& owner:owners)retained.push_back(std::move(owner));
    owners.clear();return true;
  }
  bool CommitFence(uint64_t signal) noexcept {
    if(!count_ || Back().signal || !signal || signal!=NextSignal())return false;
    Back().signal=signal;last_signal_=signal;
    return true;
  }
  // Legal ONLY if the caller has proved that this reservation never
  // touched the GPU. A fenced reservation cannot be cancelled.
  bool CancelUnsubmitted(uint64_t frame) noexcept {
    if(!count_ || Back().frame!=frame || Back().signal)return false;
    Clear(Back());--count_;
    return true;
  }
  uint64_t RetireThrough(uint64_t done) noexcept {
    // Values from a different fence, stale callbacks or device-loss
    // sentinels cannot release resources. Ignore impossible observations.
    if(!AcceptsObservation(done))return 0;
    observed_=done;
    uint64_t frame=0;
    while(count_ && entries_[first_].signal && entries_[first_].signal<=done) {
      frame=entries_[first_].frame;Clear(entries_[first_]);
      first_=(first_+1)%Capacity;--count_;
    }
    return frame;
  }
  // Only call after the real device queue has completed successfully.
  // Includes partially submitted reservations without a recorded fence.
  uint64_t RetireAfterIdle() noexcept {
    uint64_t frame=0;
    while(count_) {
      frame=entries_[first_].frame;Clear(entries_[first_]);
      first_=(first_+1)%Capacity;--count_;
    }
    observed_=last_signal_;
    return frame;
  }
 private:
  struct Entry {uint64_t signal=0,frame=0;Owners owners;};
  static void Clear(Entry& e) noexcept {e.owners.clear();e.signal=e.frame=0;}
  Entry& Back() noexcept {return entries_[(first_+count_-1)%Capacity];}
  std::array<Entry,Capacity> entries_{};
  std::size_t first_=0,count_=0;
  uint64_t last_signal_=0,observed_=0;
};
} // namespace hulk::eor::gpu
