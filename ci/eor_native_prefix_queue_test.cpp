#include "../native_port/src/eor_native_prefix_queue.h"
#include <cstdlib>
#include <deque>
#include <iostream>
#include <memory>
using namespace hulk::eor::gpu;
static void Check(bool value){if(!value)std::abort();}
int main(){
  using Q=NativePrefixQueue<std::unique_ptr<uint64_t>,4,32,16>;
  Q q;
  Check(q.Begin(1));
  Check(!q.Begin(2));
  auto a=std::make_unique<uint64_t>(11);
  Check(q.Push({1,0,0,10,5},std::move(a))==NativePrefixAdmission::Accepted && !a);
  a=std::make_unique<uint64_t>(22);
  Check(q.Push({1,10,5,11,5},std::move(a))==NativePrefixAdmission::Accepted && !a);
  Check(q.Close(1,21,10));Check(q.Begin(2));
  a=std::make_unique<uint64_t>(33);
  Check(q.Push({2,0,0,12,7},std::move(a))==NativePrefixAdmission::Full && a);
  Check(!q.Close(2,12,7));
  auto first=q.Take();auto second=q.Take();
  Check(first && *first->payload==11 && second && *second->payload==22 && q.Empty());
  Check(q.Begin(3));
  Check(q.Push({3,1,0,1,0},std::move(a))==NativePrefixAdmission::Invalid && a);
  Check(!q.Close(3,0,0));
  q.Reset();Check(q.Empty() && q.Frame()==0);
  // Reference uses an ordinary deque and cumulative absolute counters.
  struct Item {NativePrefixRange range;uint64_t id;};
  std::deque<Item> ref;
  uint64_t frame=0,id=0;
  uint32_t commands=0,draws=0;
  bool open=false,valid=false;
  uint32_t rng=0x39c86a73u;
  auto next=[&](){rng=rng*1664525u+1013904223u;return rng>>8;};
  for(unsigned i=0;i<300000u;++i){
    const auto op=next()%7u;
    if(op==0u){
      Check(q.Begin(frame+1u)==!open);
      if(!open){++frame;commands=draws=0;open=valid=true;}
    } else if(op<=3u){
      const uint32_t count=1u+next()%10u,draw_count=next()%(count+1u);
      NativePrefixRange range{frame,commands,draws,count,draw_count};
      if(next()%8u==0u)++range.command_begin;
      uint32_t qc=0,qd=0;for(const auto& e:ref){qc+=e.range.command_count;qd+=e.range.draw_count;}
      NativePrefixAdmission expected=NativePrefixAdmission::Invalid;
      if(open && valid && range.command_begin==commands && commands+count<=32u && draws+draw_count<=16u)
        expected=ref.size()<4u && qc+count<=32u && qd+draw_count<=16u ?
            NativePrefixAdmission::Accepted:NativePrefixAdmission::Full;
      auto payload=std::make_unique<uint64_t>(++id);
      Check(q.Push(range,std::move(payload))==expected);
      if(expected==NativePrefixAdmission::Accepted){
        Check(!payload);ref.push_back({range,id});commands+=count;draws+=draw_count;
      } else {Check(payload && *payload==id);valid=false;}
    } else if(op==4u){
      auto out=q.Take();Check(bool(out)==!ref.empty());
      if(out){Check(out->range==ref.front().range && *out->payload==ref.front().id);ref.pop_front();}
    } else if(op==5u){
      const auto complete=next()%2u?commands:commands+1u;
      Check(q.Close(frame,complete,draws)==(open && valid && complete==commands));
      open=valid=false;
    } else {q.Invalidate(frame);valid=false;}
    Check(q.Size()==ref.size());
    Check(q.Active(frame)==(open && valid));
    Check(q.Position().command==commands && q.Position().draw==draws);
  }
  while(!ref.empty()){
    auto out=q.Take();Check(out && out->range==ref.front().range && *out->payload==ref.front().id);
    ref.pop_front();
  }
  Check(q.Empty());
  std::cout<<"300000 native prefix FIFO transitions; no accepted chunk overwritten\n";
}
