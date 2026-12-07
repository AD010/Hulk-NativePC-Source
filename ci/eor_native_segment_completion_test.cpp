#include "../native_port/src/eor_native_segment_completion.h"
#include <cstdlib>
#include <deque>
#include <iostream>
#include <vector>
using namespace hulk::eor::gpu;
static void Check(bool v){if(!v)std::abort();}
int main(){
  NativeSegmentCompletion q;
  const std::array<NativeSegmentBoundary,3> batch{{{4,0xfffffffeu,3},{4,0,3},{4,2,9}}};
  Check(MatchesOriginalTicketIssue(0xfffffffeu,0));
  Check(!MatchesOriginalTicketIssue(0xfffffffeu,1));
  Check(ValidNativeSegmentBoundaries(batch,9,4));
  Check(!ValidNativeSegmentBoundaries(batch,8,4));
  Check(!ValidNativeSegmentBoundaries(batch,9,8));
  Check(q.RecordSubmittedBatch(1,batch,1));
  Check(q.Completed(1,4,0)==false);
  Check(!q.Completed(2,4,0));
  Check(!q.Observe(2));Check(q.Completed(1,4,0)==false);
  Check(q.Observe(1));Check(q.Completed(1,4,0)==true);
  Check(!q.Observe(0));Check(!q.RecordSubmittedBatch(1,batch,2));
  std::array<NativeSegmentBoundary,NativeSegmentCompletion::Capacity> full{};
  for(size_t i=0;i<full.size();++i)full[i]={4,uint32_t(2u*i),uint32_t(i+1u)};
  Check(q.RecordSubmittedBatch(2,full,2));
  Check(!q.Completed(1,4,0));
  Check(!q.RecordSubmittedBatch(3,batch,3));
  Check(q.Observe(2));Check(q.RecordSubmittedBatch(3,batch,3));
  Check(q.Completed(3,4,0)==false);
  auto bad=batch;bad[1].prefix=2;Check(!ValidNativeSegmentBoundaries(bad,9,4));
  bad=batch;bad[1].ticket=1;Check(!ValidNativeSegmentBoundaries(bad,9,4));
  bad=batch;bad[1].ticket=bad[0].ticket;Check(!ValidNativeSegmentBoundaries(bad,9,4));
  bad=batch;bad[1].device=8;Check(!ValidNativeSegmentBoundaries(bad,9,4));
  // Independent reference ledger: batches occupy one real signal, and
  // eviction is allowed only for previously observed completed records.
  struct Ref {uint64_t frame,signal;NativeSegmentBoundary b;};
  std::deque<Ref> ref;
  NativeSegmentCompletion actual;
  uint64_t frame=0,signal=0,done=0;
  uint32_t rng=0x740cdef9u,ticket=0xfffffff0u;
  auto next=[&](){rng=rng*1664525u+1013904223u;return rng>>8;};
  for(unsigned i=0;i<200000u;++i){
    const auto op=next()%4u;
    if(op==0u || op==1u){
      ++frame;
      std::vector<NativeSegmentBoundary> marks;
      const auto count=1u+next()%12u;
      for(uint32_t j=0;j<count;++j){marks.push_back({4,ticket,j+1u});ticket+=2u;}
      size_t available=NativeSegmentCompletion::Capacity-ref.size();
      for(const auto& record:ref)if(record.signal<=done)++available;else break;
      const bool expected=available>=marks.size();
      Check(actual.CanRecordBatch(frame,marks)==expected);
      Check(actual.RecordSubmittedBatch(frame,marks,signal+1u)==expected);
      if(expected){
        ++signal;
        while(ref.size()+marks.size()>NativeSegmentCompletion::Capacity)ref.pop_front();
        for(auto mark:marks)ref.push_back({frame,signal,mark});
      }
    } else if(op==2u){
      const auto observed=next()%2u?signal:signal+1u;
      const bool expected=observed>=done && observed<=signal;
      Check(actual.Observe(observed)==expected);if(expected)done=observed;
    } else if(!ref.empty()){
      const auto& record=ref[next()%ref.size()];
      Check(actual.Completed(record.frame,record.b.device,record.b.ticket)==(record.signal<=done));
      Check(!actual.Completed(record.frame,8,record.b.ticket));
    }
    Check(actual.LastSubmitted()==signal && actual.LastCompleted()==done);
    if(!ref.empty()){
      for(const auto* record:{&ref.front(),&ref.back()})
        Check(actual.Completed(record->frame,record->b.device,record->b.ticket)==(record->signal<=done));
    }
  }
  std::cout<<"200000 native segment ledger transitions, wraparound and batch completion tests passed\n";
}
