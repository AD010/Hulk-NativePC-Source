#pragma once
#include "../native_port/src/eor_live_prefix_source.h"
#include <cstdlib>
#include <vector>

inline void TestLivePrefixStorageTransfer() {
  struct Value {
    unsigned id=0;
    unsigned* moves=nullptr;
    Value(unsigned n,unsigned& counter):id(n),moves(&counter) {}
    Value(const Value&)=delete;
    Value& operator=(const Value&)=delete;
    Value(Value&& x) noexcept:id(x.id),moves(x.moves) {++*moves;}
    Value& operator=(Value&& x) noexcept {id=x.id;moves=x.moves;++*moves;return *this;}
  };
  struct Prefix {
    std::vector<Value> commands,calls;
    std::shared_ptr<const uint8_t> native_prefix_epoch;
  };
  struct Frame : Prefix {uint64_t sequence=0;unsigned dropped=0,dropped_commands=0;};
  struct Range {uint64_t frame;size_t command_begin,draw_begin,command_count,draw_count;};
  auto check=[](bool ok){if(!ok)std::abort();};
  using hulk::eor::gpu::LivePrefixStart;
  using hulk::eor::gpu::SelectLivePrefixStart;
  for(uint64_t n=2;n<=4097;++n) {
    check(SelectLivePrefixStart(n,0,n,n-1,false,false)==LivePrefixStart::RetryAfterPresent);
    check(SelectLivePrefixStart(n,0,n,0,false,false)==LivePrefixStart::Record);
    check(SelectLivePrefixStart(n,0,n+1,0,false,false)==LivePrefixStart::Ignore);
    check(SelectLivePrefixStart(n,0,n,n,false,false)==LivePrefixStart::Ignore);
    check(SelectLivePrefixStart(n,0,n,n+1,false,false)==LivePrefixStart::Ignore);
    check(SelectLivePrefixStart(n,0,n,0,false,true)==LivePrefixStart::Ignore);
    check(SelectLivePrefixStart(n,n,n+1,n,false,true)==LivePrefixStart::Record);
    check(SelectLivePrefixStart(n,n-1,n,n-1,false,false)==LivePrefixStart::Ignore);
    check(SelectLivePrefixStart(n,n,n,0,true,false)==LivePrefixStart::Ignore);
    check(SelectLivePrefixStart(n,0,n,0,false,false,false)==LivePrefixStart::Ignore);
    check(SelectLivePrefixStart(n,n,n,0,false,false,false)==LivePrefixStart::Ignore);
    check(SelectLivePrefixStart(n,0,n,n-1,false,false,false)==LivePrefixStart::Ignore);
    check(SelectLivePrefixStart(n,n,n+1,n,false,true,false)==LivePrefixStart::Ignore);
  }
  using hulk::eor::gpu::LiveChunkEpoch;
  using hulk::eor::gpu::SelectLiveChunkEpoch;
  for(uint64_t n=2;n<=4097;++n)for(bool checkpoint:{false,true}) {
    check(SelectLiveChunkEpoch(0,n,0,checkpoint)==LiveChunkEpoch::Ignore);
    check(SelectLiveChunkEpoch(n-1,n,0,checkpoint)==LiveChunkEpoch::Ignore);
    check(SelectLiveChunkEpoch(n,n,0,checkpoint)==LiveChunkEpoch::Continue);
    check(SelectLiveChunkEpoch(n,n,n,checkpoint)==LiveChunkEpoch::Continue);
    check(SelectLiveChunkEpoch(n+1,n,n,checkpoint)==LiveChunkEpoch::Ignore);
    check(SelectLiveChunkEpoch(n-1,n,n,checkpoint)==LiveChunkEpoch::Ignore);
    check(SelectLiveChunkEpoch(n+1,n,0,checkpoint)==
        (checkpoint?LiveChunkEpoch::Ignore:LiveChunkEpoch::Begin));
    check(SelectLiveChunkEpoch(n,0,0,checkpoint)==
        (checkpoint?LiveChunkEpoch::Ignore:LiveChunkEpoch::Begin));
  }
  using hulk::eor::gpu::LivePrefixAdmissionBatch;
  for(uint64_t frame=1;frame<=4096;++frame) {
    LivePrefixAdmissionBatch batch;
    check(!batch.Take() && !batch.Before(frame,true) && !batch.Append(0));
    for(size_t count=0;count<LivePrefixAdmissionBatch::MaxChunks;++count) {
      check(!batch.Before(frame,false));
      check(batch.Append(frame) && batch.Frame()==frame);
      check(batch.Before(frame,true) && batch.Before(frame+1,false));
      check(!batch.Append(frame+1));
    }
    check(batch.Before(frame,false) && !batch.Append(frame));
    check(batch.Take() && !batch.Take() && !batch.Frame());
    // A single delta at the end of Drain is immediately admissible.
    check(batch.Append(frame) && batch.Take());
  }
  using hulk::eor::gpu::LiveCheckpointContinuity;
  for(unsigned mode=0;mode<8u;++mode) {
    LiveCheckpointContinuity gate;
    check(gate.Accept(4u,4u,1u,1u,0u,256u,true));
    check(gate.CanSignal());
    if(mode==0u)check(!gate.Accept(4u,0u,1u,1u,1u,256u,true));
    if(mode==1u)check(!gate.Accept(4u,3u,1u,1u,1u,256u,true));
    if(mode==2u)check(!gate.Accept(4u,5u,1u,1u,1u,256u,true));
    if(mode==3u)check(!gate.Accept(4u,4u,0u,1u,1u,256u,true));
    if(mode==4u)check(!gate.Accept(4u,4u,2u,1u,1u,256u,true));
    if(mode==5u)check(!gate.Accept(4u,4u,1u,1u,256u,256u,true));
    if(mode==6u)check(!gate.Accept(4u,4u,1u,1u,1u,256u,false));
    if(mode==7u)gate.Block(); // malformed envelope or allocation failure
    check(!gate.CanSignal());
    check(!gate.Accept(8u,8u,1u,1u,2u,256u,true));
    gate.Reset();
    check(gate.CanSignal() && gate.Accept(1u,1u,2u,2u,0u,256u,true));
  }
  unsigned moves=0;
  auto epoch=std::make_shared<const uint8_t>(uint8_t{0});
  hulk::eor::gpu::LivePrefixSource<Frame,Prefix,8,4> source;
  for(uint64_t frame=1;frame<=10000;++frame) {
    Prefix first;first.native_prefix_epoch=epoch;
    first.commands.reserve(8);first.commands.emplace_back(1,moves);
    auto* first_data=first.commands.data();moves=0;
    check(source.Append(Range{frame,0,0,1,0},std::move(first)));
    check(source.Source() && source.Source()->commands.data()==first_data && moves==0);
    Prefix draw;draw.native_prefix_epoch=epoch;
    draw.commands.emplace_back(2,moves);draw.calls.reserve(4);draw.calls.emplace_back(12,moves);
    auto* draw_data=draw.calls.data();moves=0;
    check(source.Append(Range{frame,1,0,1,1},std::move(draw)));
    check(source.Source()->calls.data()==draw_data && moves==1);
    Prefix suffix;suffix.native_prefix_epoch=epoch;
    suffix.commands.emplace_back(3,moves);suffix.calls.emplace_back(13,moves);moves=0;
    check(source.Append(Range{frame,2,1,1,1},std::move(suffix)));
    auto* open=source.Source();
    check(open && open->commands.data()==first_data && open->calls.data()==draw_data && moves==2);
    check(open->commands.size()==3 && open->calls.size()==2 && open->commands[0].id==1 &&
          open->commands[1].id==2 && open->commands[2].id==3 && open->calls[0].id==12 && open->calls[1].id==13);
    Prefix wrong;wrong.native_prefix_epoch=std::make_shared<const uint8_t>(uint8_t{0});
    wrong.commands.emplace_back(4,moves);
    check(!source.Append(Range{frame,3,2,1,0},std::move(wrong)) && !source.Source());
    check(!source.Append(Range{frame,0,0,1,0},std::move(wrong)));
  }
}
