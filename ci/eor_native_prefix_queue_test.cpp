#include "../native_port/src/eor_native_prefix_queue.h"
#include "../native_port/src/eor_native_prefix_prefetch.h"
#include "eor_live_prefix_transfer_test.h"
#include <cstdlib>
#include <deque>
#include <iostream>
#include <memory>
using namespace hulk::eor::gpu;
static void Check(bool value){if(!value)std::abort();}
static void TestCheckpoints();
static void TestCheckpointBurst();
static void TestCapturedPrefixWorstCase();
static void TestPrefetchBudget();
int main(){
  TestLivePrefixStorageTransfer();
  TestCheckpoints();
  TestCheckpointBurst();
  TestCapturedPrefixWorstCase();
  TestPrefetchBudget();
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

static void TestCheckpoints(){
  using Q=NativePrefixQueue<std::unique_ptr<uint64_t>,4,32,16>;
  Q q;
  Check(q.Begin(1));
  auto a=std::make_unique<uint64_t>(11);
  Check(q.Push({1,0,0,10,5},std::move(a))==NativePrefixAdmission::Accepted && !a);
  const NativeSegmentBoundary m1{4,0xfffffffeu,10},m2{4,0,10};
  Check(q.PushCheckpoint(1,m1,{})==NativePrefixAdmission::Accepted);
  Check(q.PushCheckpoint(1,m2,{})==NativePrefixAdmission::Accepted);
  Check(q.Size()==2u);
  a=std::make_unique<uint64_t>(22);
  Check(q.Push({1,10,5,1,0},std::move(a))==NativePrefixAdmission::Accepted);
  const NativeSegmentBoundary m3{4,2,11},m4{4,4,11};
  Check(q.PushCheckpoint(1,m3,{})==NativePrefixAdmission::Accepted);
  Check(q.PushCheckpoint(1,m4,{})==NativePrefixAdmission::Accepted);
  Check(q.Size()==4u);
  a=std::make_unique<uint64_t>(33);
  Check(q.Push({1,11,5,1,0},std::move(a))==NativePrefixAdmission::Full && a);
  // Accepted chunks and every checkpoint remain readable after transport
  // invalidation; the owner will not grant further early recording.
  Check(!q.Active(1) && q.Size()==4u);
  Check(SelectLivePrefixStart(1,1,1,0,false,false,q.Active(1))==LivePrefixStart::Ignore);
  Check(!q.Close(1,12,5));
  Check(q.Begin(2));
  Check(q.Active(2) && !q.Active(1));
  Check(SelectLivePrefixStart(2,0,2,0,false,false,q.Active(2))==LivePrefixStart::Record);
  auto first=q.Take();Check(first && !first->checkpoint && *first->payload==11);
  first=q.Take();Check(first && first->checkpoint==m1 && first->CheckpointCount()==2u &&
      first->CheckpointAt(1)==m2 && !first->payload &&
      first->range==NativePrefixRange{1,10,5,0,0});
  first=q.Take();Check(first && !first->checkpoint && *first->payload==22);
  first=q.Take();Check(first && first->checkpoint==m3 && first->CheckpointCount()==2u &&
      first->CheckpointAt(1)==m4 && !first->payload && q.Empty());
  Check(q.PushCheckpoint(2,{4,2,1},{})==NativePrefixAdmission::Invalid);
  Check(!q.Close(2,0,0));
  q.Reset();

  struct Item {
    NativePrefixRange range;
    uint64_t id=0;
    std::array<NativeSegmentBoundary,Q::CheckpointsPerEntry> marks{};
    std::size_t mark_count=0;
  };
  std::deque<Item> ref;
  uint64_t frame=0,id=0;
  uint32_t commands=0,draws=0;
  std::optional<NativeSegmentBoundary> prior;
  bool open=false,valid=false;
  uint32_t rng=0x39c86a73u;
  auto next=[&](){rng=rng*1664525u+1013904223u;return rng>>8;};
  uint32_t accepted=0, rejected=0;
  for(unsigned i=0;i<300000u;++i){
    const auto op=next()%8u;
    if(op==0u){
      Check(q.Begin(frame+1u)==!open);
      if(!open){++frame;commands=draws=0;open=valid=true;prior.reset();}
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
        Check(!payload);ref.push_back(Item{range,id,{},0});commands+=count;draws+=draw_count;
      } else {Check(payload && *payload==id);valid=false;}
    } else if(op==4u){
      auto out=q.Take();Check(bool(out)==!ref.empty());
      if(out){
        const auto& x=ref.front();Check(out->range==x.range);
        if(x.mark_count){
          Check(out->CheckpointCount()==x.mark_count && !out->payload);
          for(std::size_t n=0;n<x.mark_count;++n)Check(out->CheckpointAt(n)==x.marks[n]);
        } else Check(!out->checkpoint && *out->payload==x.id);
        ref.pop_front();
      }
    } else if(op==5u){
      const auto complete=next()%2u?commands:commands+1u;
      Check(q.Close(frame,complete,draws)==(open && valid && complete==commands));
      open=valid=false;
    } else if(op==6u){
      NativeSegmentBoundary m{4,prior?uint32_t(prior->ticket+2u):0xfffffffeu,commands};
      switch(next()%8u){case 0:++m.prefix;break;case 1:m.device=0;break;case 2:--m.ticket;break;case 3:m.device=8;break;default:break;}
      bool ordered=true;
      if(prior){const uint32_t delta=m.ticket-prior->ticket;ordered=m.device==prior->device && delta && !(delta&1u) && delta<0x80000000u;}
      const bool merge=!ref.empty() && ref.back().mark_count &&
          ref.back().range.frame==frame && ref.back().range.command_begin==commands &&
          ref.back().mark_count<Q::CheckpointsPerEntry;
      auto expected=NativePrefixAdmission::Invalid;
      if(open && valid && m.device && m.prefix && m.prefix==commands && ordered)
        expected=(merge || ref.size()<4u)?NativePrefixAdmission::Accepted:NativePrefixAdmission::Full;
      Check(q.PushCheckpoint(frame,m,{})==expected);
      if(expected==NativePrefixAdmission::Accepted){
        if(merge)ref.back().marks[ref.back().mark_count++]=m;
        else {
          Item item{};item.range={frame,commands,draws,0,0};
          item.marks[0]=m;item.mark_count=1;ref.push_back(item);
        }
        prior=m;++accepted;
      } else {valid=false;++rejected;}
    } else {q.Invalidate(frame);valid=false;}
    Check(q.Size()==ref.size());Check(q.Active(frame)==(open && valid));
    Check(q.Position().command==commands && q.Position().draw==draws);
  }
  while(!ref.empty()){
    auto out=q.Take();const auto& x=ref.front();Check(out && out->range==x.range);
    if(x.mark_count){
      Check(out->CheckpointCount()==x.mark_count && !out->payload);
      for(std::size_t n=0;n<x.mark_count;++n)Check(out->CheckpointAt(n)==x.marks[n]);
    } else Check(!out->checkpoint && *out->payload==x.id);
    ref.pop_front();
  }
  Check(q.Empty());Check(accepted>0 && rejected>0);
  std::cout<<"300000 mixed FIFO transitions; checkpoint batches accepted="<<accepted<<" rejected="<<rejected<<"\n";
}


static void TestCheckpointBurst(){
  using Q=NativePrefixQueue<std::unique_ptr<uint64_t>,32,32,16>;
  Q q;
  Check(q.Begin(1));
  auto payload=std::make_unique<uint64_t>(1);
  Check(q.Push({1,0,0,1,0},std::move(payload))==NativePrefixAdmission::Accepted);
  for(uint32_t i=0;i<NativeSegmentCompletion::Capacity;++i) {
    const NativeSegmentBoundary mark{
        7u,uint32_t(0xfffffffeu+2u*i),1u};
    Check(q.PushCheckpoint(1,mark,{})==NativePrefixAdmission::Accepted);
  }
  // 256 source labels survive in 16 checkpoint batches plus one command
  // payload entry; they do not exhaust a FIFO with 128 transport slots.
  Check(q.Size()==17u && q.Active(1));
  auto first=q.Take();
  Check(first && !first->checkpoint && first->range==NativePrefixRange{1,0,0,1,0});
  uint32_t expected=0xfffffffeu;
  uint32_t delivered=0;
  while(auto batch=q.Take()) {
    Check(batch->checkpoint && batch->CheckpointCount()==Q::CheckpointsPerEntry &&
          batch->range.command_begin==1u);
    for(std::size_t i=0;i<batch->CheckpointCount();++i) {
      const auto& mark=batch->CheckpointAt(i);
      Check(mark.device==7u && mark.ticket==expected && mark.prefix==1u);
      expected+=2u;++delivered;
    }
  }
  Check(delivered==NativeSegmentCompletion::Capacity && q.Empty());
  Check(q.Close(1,1,0));
}


static void TestCapturedPrefixWorstCase(){
  using Q=NativePrefixQueue<std::unique_ptr<uint64_t>,2048,65536,8192>;
  using LegacyQ=NativePrefixQueue<std::unique_ptr<uint64_t>,128,65536,8192>;
  // The old 128-entry FIFO fails at the 65th distinct-prefix ticket even
  // though the source segment ledger still has capacity for 192 more.
  // The 2048-slot fixture plus the legacy fixture exceed Windows' default
  // test-thread stack reserve. Keep both large test-only queues on the heap;
  // this changes no FIFO behavior or assertions.
  auto legacy=std::make_unique<LegacyQ>();Check(legacy->Begin(1));
  uint32_t legacy_commands=0;
  for(uint32_t i=0;i<64u;++i) {
    auto data=std::make_unique<uint64_t>(i+1u);
    Check(legacy->Push({1,legacy_commands,0,1,0},std::move(data))==
          NativePrefixAdmission::Accepted);
    ++legacy_commands;
    Check(legacy->PushCheckpoint(1,{7u,uint32_t(0xfffffffeu+2u*i),legacy_commands},{})==
          NativePrefixAdmission::Accepted);
  }
  Check(legacy->Size()==128u && legacy->Active(1));
  auto extra=std::make_unique<uint64_t>(65u);
  Check(legacy->Push({1,legacy_commands,0,1,0},std::move(extra))==
        NativePrefixAdmission::Full);
  Check(extra && !legacy->Active(1));

  auto q=std::make_unique<Q>();Check(q->Begin(1));
  uint32_t commands=0;
  uint64_t payload_id=0;
  // Worst-case forced publication: every one of the 256 source tickets
  // arrives at a different command prefix, so no checkpoint batching applies.
  for(uint32_t i=0;i<NativeSegmentCompletion::Capacity;++i) {
    auto data=std::make_unique<uint64_t>(++payload_id);
    Check(q->Push({1,commands,0,1,0},std::move(data))==NativePrefixAdmission::Accepted);
    ++commands;
    Check(q->PushCheckpoint(1,{7u,uint32_t(0xfffffffeu+2u*i),commands},{})==
          NativePrefixAdmission::Accepted);
  }
  // The remaining 65,280 commands normally fit in 1,020 64-command
  // prefixes. Four short terminal prefixes can split four of those into
  // two chunks each, giving 1,024 additional data entries.
  for(uint32_t i=0;i<1020u;++i) {
    const uint32_t pieces=i<4u?2u:1u;
    const uint32_t piece_size=pieces==2u?32u:64u;
    for(uint32_t part=0;part<pieces;++part) {
      auto data=std::make_unique<uint64_t>(++payload_id);
      Check(q->Push({1,commands,0,piece_size,0},std::move(data))==
            NativePrefixAdmission::Accepted);
      commands+=piece_size;
    }
  }
  Check(commands==65536u);
  Check(q->Size()==1536u && q->Active(1));
  Check(q->Close(1,65536u,0u));
  uint32_t consumed_commands=0,consumed_marks=0,consumed_payloads=0;
  uint64_t prior_payload=0;
  uint32_t ticket=0xfffffffeu;
  while(auto entry=q->Take()) {
    if(entry->checkpoint) {
      Check(entry->CheckpointCount()==1u && !entry->payload);
      Check(entry->range.command_begin==consumed_commands);
      Check(entry->CheckpointAt(0).device==7u);
      Check(entry->CheckpointAt(0).ticket==ticket);
      Check(entry->CheckpointAt(0).prefix==consumed_commands);
      ticket+=2u;++consumed_marks;
    } else {
      Check(entry->payload && entry->range.command_begin==consumed_commands &&
            entry->range.draw_begin==0u);
      Check(*entry->payload==prior_payload+1u);
      prior_payload=*entry->payload;
      consumed_commands+=entry->range.command_count;
      ++consumed_payloads;
    }
  }
  Check(q->Empty() && consumed_commands==65536u);
  Check(consumed_marks==NativeSegmentCompletion::Capacity);
  Check(consumed_payloads==1280u);
  std::cout<<"Captured source FIFO worst-case entries=1536; 256 distinct tickets; "
              "old 128-slot transport overflow reproduced; all payloads and marks preserved\n";
}

static void TestPrefetchBudget(){
  NativePrefixPrefetchBudget b;
  std::array<uint8_t,32> digest{};
  Check(!b.TryShader(1,digest));
  for(uint64_t frame=1;frame<=1000;++frame) {
    Check(b.Begin(frame));Check(!b.Begin(frame-1));
    Check(!b.TryShader(0,digest));Check(!b.TryShader(3,digest));
    for(unsigned i=0;i<8;++i) {
      digest[0]=static_cast<uint8_t>(i);
      Check(b.TryShader(1,digest));Check(!b.TryShader(1,digest));
      Check(b.TryShader(2,digest));Check(!b.TryShader(2,digest));
      Check(b.Begin(frame));
    }
    Check(b.ShadersFull());digest[0]=9;Check(!b.TryShader(1,digest));
    Check(b.TryModel(1));
    std::array<uint32_t,16> independent{};independent[0]=1;
    Check(b.TryTextureSet(1,independent));
  }
  Check(b.Begin(1001));Check(!b.ShadersFull());Check(b.TryShader(1,digest));
  NativePrefixPrefetchBudget archive_budget;
  auto& archive=archive_budget;
  std::array<uint32_t,16> keys{};keys[0]=1;
  Check(!archive.TryTextureSet(1,keys) && !archive.TryModel(1));
  Check(!archive.Begin(0));
  for(uint64_t frame=1;frame<=1000;++frame){
    Check(archive.Begin(frame));Check(!archive.Begin(frame-1));
    Check(!archive.TryTextureSet(0,keys));Check(!archive.TryTextureSet(2,keys));
    for(uint32_t i=1;i<=96;++i){
      keys[0]=i;Check(archive.TryTextureSet(1,keys));
      Check(!archive.TryTextureSet(1,keys));Check(archive.Begin(frame));
    }
    keys[0]=97;Check(!archive.TryTextureSet(1,keys));
    Check(!archive.TryModel(0));
    for(uint32_t i=1;i<=96;++i){Check(archive.TryModel(i));Check(!archive.TryModel(i));}
    Check(archive.Full() && !archive.TryModel(97));
  }
  Check(archive.Begin(1001) && !archive.Full() && archive.TryModel(1));
  Check(archive.TryTextureSet(1,keys));
  std::cout<<"1000 source epochs: caps, duplicates, invalid masks, stale frame rejection passed\n";
}

// Keep this existing NativePC preflight source in the bounded push validation gate.
