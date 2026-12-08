#include "../native_port/src/eor_native_gpu_completion_queue.h"
#include "eor_native_fence_poll_test.h"
#include <cstdlib>
#include <deque>
#include <iostream>
using hulk::eor::gpu::NativeGpuCompletionQueue;
static void Check(bool v){if(!v)std::abort();}
int main(){
  TestBoundedNativeFencePoll();
  using Q=NativeGpuCompletionQueue;
  Q q;
  Q::Owners owners;
  const auto reserve=[&](uint64_t frame){
    auto p=std::make_shared<uint64_t>(frame);
    std::weak_ptr<uint64_t> weak=p;
    owners.push_back(p);p.reset();
    Check(q.Reserve(frame,owners));Check(owners.empty());
    return weak;
  };
  auto a=reserve(10);
  Check(!a.expired() && q.FrontSignal()==0 && q.BackSignal()==0 && !q.AcceptsObservation(1) && q.RetireThrough(1)==0);
  Check(q.AcceptsObservation(0));
  Check(!q.CommitFence(2));Check(q.CommitFence(1));Check(q.BackSignal()==1 && q.AcceptsObservation(1));
  Check(!q.CancelUnsubmitted(10));
  auto b=reserve(20);Check(q.CommitFence(2));
  auto c=reserve(30);Check(q.Full() && q.CommitFence(3));
  Check(!q.Reserve(40,owners));Check(q.RetireThrough(UINT64_MAX)==0);
  Check(!a.expired() && !b.expired() && !c.expired());
  Check(q.RetireThrough(2)==20 && a.expired() && b.expired() && !c.expired());
  Check(!q.AcceptsObservation(1) && q.RetireThrough(1)==0);
  auto d=reserve(40);Check(q.CancelUnsubmitted(40) && d.expired());
  auto e=reserve(50);Check(q.RetireThrough(3)==30 && c.expired() && !e.expired());
  Check(q.RetireAfterIdle()==50 && e.expired() && q.Empty());
  Check(q.NextSignal()==4);
  {
    auto p=std::make_shared<uint64_t>(60);
    std::weak_ptr<uint64_t> weak=p;
    Q::Owners more{p};p.reset();
    Check(!q.AppendOwners(60,more) && more.size()==1);
    auto prefix=reserve(60);
    Check(!q.AppendOwners(61,more) && more.size()==1);
    Check(q.AppendOwners(60,more) && more.empty());
    Check(!weak.expired() && !prefix.expired());
    Check(q.RetireThrough(3)==0 && !weak.expired());
    Check(q.CommitFence(4));
    Check(!q.AppendOwners(60,more));
    Check(q.RetireThrough(4)==60 && weak.expired() && prefix.expired());
  }
  // A live prefix can append one owner at a time. Every owner must
  // survive until the actual fence, without quadratic vector growth.
  {
    constexpr size_t count=65536;
    size_t capacity=0,grows=0;
    for(size_t n=1;n<=count;++n) {
      const auto next=Q::OwnerCapacity(capacity,n,count);
      Check(next>=n && next<=count);
      if(next!=capacity)++grows;
      capacity=next;
    }
    Check(grows<32u);
    Check(Q::OwnerCapacity(SIZE_MAX-1u,SIZE_MAX,SIZE_MAX)==SIZE_MAX);
    Check(Q::OwnerCapacity(5u,11u,10u)==0u);
    Q live;Q::Owners empty;
    Check(live.Reserve(1u,empty));
    std::vector<std::weak_ptr<uint64_t>> weak;
    weak.reserve(count);
    for(size_t n=0;n<count;++n) {
      auto p=std::make_shared<uint64_t>(n);
      weak.emplace_back(p);Q::Owners suffix{p};p.reset();
      Check(live.AppendOwners(1u,suffix) && suffix.empty() && !weak.back().expired());
    }
    Check(live.RetireThrough(0u)==0u);
    Check(live.CommitFence(1u));
    Check(live.RetireThrough(UINT64_MAX)==0u);
    for(const auto& item:weak)Check(!item.expired());
    Check(live.RetireThrough(1u)==1u);
    for(const auto& item:weak)Check(item.expired());
  }
  // Differentially compare to an independent queue over deterministic
  // mixed reserve, commit, cancel, fence, idle and malformed observations.
  Q test;
  struct Ref {uint64_t frame,signal;std::weak_ptr<uint64_t> weak;};
  std::deque<Ref> ref;
  uint64_t frame=0,signal=0,observed=0;
  uint32_t rng=0x7c61cde9u;
  auto next=[&](){rng=rng*1664525u+1013904223u;return rng>>8;};
  for(unsigned i=0;i<1000000u;++i) {
    switch(next()%6u) {
      case 0:{
        auto p=std::make_shared<uint64_t>(++frame);
        std::weak_ptr<uint64_t> weak=p;Q::Owners v{p};p.reset();
        const bool expected=ref.size()<Q::Capacity && (ref.empty() || ref.back().signal);
        Check(test.Reserve(frame,v)==expected);
        if(expected){Check(v.empty());ref.push_back({frame,0,weak});}
        else Check(v.size()==1);
        break;
      }
      case 1:{
        const bool expected=!ref.empty() && !ref.back().signal;
        Check(test.CommitFence(signal+1)==expected);
        if(expected)ref.back().signal=++signal;
        break;
      }
      case 2:{
        const uint64_t f=ref.empty()?0:ref.back().frame;
        const bool expected=!ref.empty() && !ref.back().signal;
        Check(test.CancelUnsubmitted(f)==expected);
        if(expected){Check(ref.back().weak.expired());ref.pop_back();}
        break;
      }
      case 3:case 4:{
        const uint64_t done=next()%2u?signal:signal+1;
        uint64_t last=0;std::deque<Ref> retired;
        if(done<=signal && done>=observed){
          observed=done;
          while(!ref.empty() && ref.front().signal && ref.front().signal<=done){
            last=ref.front().frame;retired.push_back(ref.front());ref.pop_front();
          }
        }
        Check(test.RetireThrough(done)==last);
        for(const auto& x:retired)Check(x.weak.expired());
        break;
      }
      case 5:{
        const auto last=ref.empty()?0:ref.back().frame;
        Check(test.RetireAfterIdle()==last);
        for(const auto& x:ref)Check(x.weak.expired());
        ref.clear();observed=signal;
        break;
      }
    }
    Check(test.Size()==ref.size() && test.NextSignal()==signal+1);
    Check(test.FrontSignal()==(ref.empty()?0:ref.front().signal));
    for(const auto& x:ref)Check(!x.weak.expired());
  }
  std::cout<<"1000000 native completion queue transitions\n";
}
