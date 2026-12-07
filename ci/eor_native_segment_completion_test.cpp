#include "../native_port/src/eor_native_segment_completion.h"
#include "../native_port/src/eor_native_prefix_queue.h"
#include <cstdlib>
#include <deque>
#include <iostream>
#include <vector>
using namespace hulk::eor::gpu;
static void Check(bool v){if(!v)std::abort();}
static void TestSegmentGenerationLifetime(){
  struct Device {};struct Context {};
  using Generation=NativeSegmentSyncGeneration<Device,Context,std::shared_ptr<uint64_t>>;
  Device device,other_device;Context context,other_context;
  std::shared_ptr<Generation> persistent;
  const NativeSegmentBoundary first{4,0xfffffffeu,3,OriginalFenceWritebackIdentity{0x10000u,1u,0x2000u}};
  const NativeSegmentBoundary second{4,0,7,OriginalFenceWritebackIdentity{0x10000u,2u,0x3000u}};
  auto a=AcquireNativeSegmentSyncGeneration(&device,&context,&persistent);
  a->fence=std::make_shared<uint64_t>(1u);
  auto weak=std::weak_ptr<Generation>(a);
  Check(a->BeginSignal() && !a->BeginSignal());
  Check(a->completion.RecordSubmittedBatch(1,std::span(&first,1),1));
  a->MarkFlushed();a->AbortUnflushedSignal();Check(!a->failed);
  Check(!a->completion.CompletedWriteback(1,4,first.ticket));
  a.reset(); // the target graph/scene owner is gone, not the device owner
  Check(!weak.expired());
  auto b=AcquireNativeSegmentSyncGeneration(&device,&context,&persistent);
  Check(b==weak.lock() && b->fence && *b->fence==1u);
  Check(b->Observe(1));
  Check(b->completion.CompletedWriteback(1,4,first.ticket)==first);
  Check(b->completion.NextSignal()==2u);
  Check(b->BeginSignal());
  Check(b->completion.RecordSubmittedBatch(2,std::span(&second,1),2));
  b->MarkFlushed();b->AbortUnflushedSignal();Check(!b->failed);
  Check(b->completion.Completed(2,4,second.ticket)==false);
  Check(b->Observe(2));
  Check(b->completion.CompletedWriteback(2,4,second.ticket)==second);
  Check(b->CompletedWriteback(1,4,first.ticket)==first);
  Check(!b->Observe(3) && b->failed); // impossible native fence observation
  Check(!b->Observe(2) && !b->BeginSignal());
  Check(!b->Completed(1,4,first.ticket));
  Check(!b->CompletedWriteback(2,4,second.ticket));
  auto c=AcquireNativeSegmentSyncGeneration(&device,&context,&persistent);
  Check(c==b && c->failed && c->completion.NextSignal()==3u);
  // A changed context requires a fresh fence AND a fresh ledger.
  auto d=AcquireNativeSegmentSyncGeneration(&device,&other_context,&persistent);
  Check(d!=c && !d->failed && !d->fence && d->completion.NextSignal()==1u);
  Check(!d->completion.CompletedWriteback(2,4,second.ticket));
  // Enqueue succeeded but Flush did not: no subsequent owner may reuse
  // that fence or reinterpret its records as confirmed completion.
  Check(d->BeginSignal());
  Check(d->completion.RecordSubmittedBatch(3,std::span(&first,1),1));
  d->AbortUnflushedSignal();Check(d->failed && !d->signal_pending);
  Check(!d->Observe(1) && !d->Completed(3,4,first.ticket));
  Check(AcquireNativeSegmentSyncGeneration(&device,&other_context,&persistent)==d);
  b.reset();c.reset();Check(weak.expired());
  auto e=AcquireNativeSegmentSyncGeneration(&other_device,&other_context,&persistent);
  Check(e!=d && e==persistent && e->completion.NextSignal()==1u);
  auto f=AcquireNativeSegmentSyncGeneration<Generation>(static_cast<Device*>(nullptr),&other_context,&persistent);
  Check(f!=e && persistent==e);
  // A queued but not yet flushed signal cannot become a completed ticket.
  auto unflushed=AcquireNativeSegmentSyncGeneration<Generation>(&device,&context,nullptr);
  Check(unflushed->BeginSignal());
  Check(unflushed->completion.RecordSubmittedBatch(1,std::span(&first,1),1));
  Check(unflushed->Observe(0));
  Check(!unflushed->Observe(1));
  Check(unflushed->failed && !unflushed->CompletedWriteback(1,4,first.ticket));
  // The previous flushed signal may finish while a later one is queued.
  auto ordered=AcquireNativeSegmentSyncGeneration<Generation>(&device,&context,nullptr);
  Check(ordered->BeginSignal());
  Check(ordered->completion.RecordSubmittedBatch(1,std::span(&first,1),1));
  ordered->MarkFlushed();
  Check(ordered->BeginSignal());
  Check(ordered->completion.RecordSubmittedBatch(2,std::span(&second,1),2));
  Check(ordered->Observe(1));
  Check(ordered->CompletedWriteback(1,4,first.ticket)==first);
  Check(!ordered->CompletedWriteback(2,4,second.ticket));
  ordered->MarkFlushed();
  Check(ordered->Observe(2));
  Check(ordered->CompletedWriteback(2,4,second.ticket)==second);
  // Repeated scene ownership churn must not reset timeline signal identity.
  for(uint64_t i=1;i<=10000u;++i){
    auto owner=AcquireNativeSegmentSyncGeneration(&other_device,&other_context,&persistent);
    const NativeSegmentBoundary mark{4,uint32_t(i*2u),1u};
    Check(owner==e && owner->completion.NextSignal()==i);
    Check(owner->BeginSignal());
    Check(owner->completion.RecordSubmittedBatch(i,std::span(&mark,1),i));
    owner->MarkFlushed();
    Check(owner->completion.Completed(i,4,mark.ticket)==false);
    Check(owner->Observe(i));Check(owner->completion.Completed(i,4,mark.ticket)==true);
  }
  std::cout<<"10000 native segment generation owner replacements passed\n";
}
static void TestRecoveryRevokesSourceAuthority(){
  struct Device {};struct Context {};
  using Generation=NativeSegmentSyncGeneration<Device,Context,std::shared_ptr<uint64_t>>;
  Device device,other;Context context;
  const NativeSegmentBoundary mark{4,0xfffffffeu,3,OriginalFenceWritebackIdentity{0x10000u,1u,0x2000u}};
  // Exercise recovery before enqueue, before Flush, before Observe and
  // after a confirmed native completion. The actual queue/ledger does not
  // become invalid just because the guest completion owner is revoked.
  for(unsigned i=0;i<10000u;++i)for(unsigned point=0;point<4u;++point) {
    OriginalSegmentAuthority authority;
    Generation g(&device,&context,&authority);
    if(point==0)authority.Revoke();
    if(point!=0) {
      Check(g.BeginSignal());
      Check(g.completion.RecordSubmittedBatch(1,std::span(&mark,1),1));
      if(point==1)authority.Revoke();
      g.MarkFlushed();
      if(point==2)authority.Revoke();
      if(point==3) {
        Check(g.Observe(1));Check(g.CompletedWriteback(1,4,mark.ticket)==mark);
        authority.Revoke();
      }
    }
    Check(!g.HasSourceAuthority() && !g.BeginSignal() && !g.Observe(1));
    Check(!g.Completed(1,4,mark.ticket) && !g.CompletedWriteback(1,4,mark.ticket));
    Check(!g.failed); // independent native rendering remains available
    Check(g.completion.LastCompleted()==(point==3?1u:0u));
    // Changing owner, device or context is not a guest recovery proof.
    Generation next(&other,&context,&authority);
    Check(!next.HasSourceAuthority() && !next.BeginSignal());
    Check(!next.CompletedWriteback(1,4,mark.ticket));
    authority.Revoke();Check(!authority.Valid());
  }
  std::cout<<"40000 original recovery authority transition cases passed\n";
}
static void TestTicketChronology(){
  // All adjacent deltas are valid under the old check, but the total
  // traverses an entire counter and repeats the same ticket in one frame.
  const std::array<NativeSegmentBoundary,5> ambiguous{{{4,0,1},
      {4,0x60000000u,1},{4,0xc0000000u,1},{4,0xfffffffeu,1},{4,0,1}}};
  Check(!ValidNativeSegmentBoundaries(ambiguous,1,4));
  NativeSegmentCompletion ledger;
  Check(ledger.RecordSubmittedBatch(1,std::span(ambiguous).first(2),1));
  Check(ledger.Observe(1));
  Check(!ledger.RecordSubmittedBatch(1,std::span(ambiguous).subspan(2),2));
  Check(ledger.NextSignal()==2 && ledger.Completed(1,4,0)==true);
  // A different frame owns a new ticket span, not the old completion.
  Check(ledger.RecordSubmittedBatch(2,std::span(ambiguous).first(1),2));
  Check(ledger.Completed(2,4,0)==false);
  Check(!ledger.RecordSubmittedBatch(1,std::span(ambiguous).first(1),3));
  // Eviction cannot forget the modular distance from the first ticket.
  NativeSegmentCompletion evicted;
  Check(evicted.RecordSubmittedBatch(1,std::span(ambiguous).first(1),1));
  Check(evicted.Observe(1));
  std::array<NativeSegmentBoundary,NativeSegmentCompletion::Capacity> fill{};
  for(size_t i=0;i<fill.size();++i)fill[i]={4,0x60000000u+uint32_t(i*2u),1};
  Check(evicted.RecordSubmittedBatch(1,fill,2));
  Check(!evicted.Completed(1,4,0));
  Check(evicted.Observe(2));
  Check(!evicted.RecordSubmittedBatch(1,std::span(ambiguous).subspan(2,1),3));
  Check(evicted.NextSignal()==3);
  // FIFO consumption must not reset the source epoch's chronology.
  NativePrefixQueue<uint32_t,4,32,16> fifo;
  Check(fifo.Begin(1));
  Check(fifo.Push({1,0,0,1,0},1u)==NativePrefixAdmission::Accepted);
  Check(bool(fifo.Take()));
  Check(fifo.PushCheckpoint(1,ambiguous[0],0u)==NativePrefixAdmission::Accepted);
  Check(bool(fifo.Take()));
  Check(fifo.PushCheckpoint(1,ambiguous[1],0u)==NativePrefixAdmission::Accepted);
  Check(bool(fifo.Take()));
  Check(fifo.PushCheckpoint(1,ambiguous[2],0u)==NativePrefixAdmission::Invalid);
  Check(!fifo.Close(1,1,0));
  Check(fifo.Begin(2));
  Check(fifo.Push({2,0,0,1,0},1u)==NativePrefixAdmission::Accepted);
  const std::array<NativeSegmentBoundary,3> wrapped{{{4,0xfffffffeu,1},{4,0,1},{4,2,1}}};
  for(auto mark:wrapped)Check(fifo.PushCheckpoint(2,mark,0u)==NativePrefixAdmission::Accepted);
  Check(fifo.Close(2,1,0));
  // Independent oracle: form exact nonnegative unwrapped integer distances.
  uint32_t rng=0x29c157e3u;
  auto next=[&](){rng=rng*1664525u+1013904223u;return rng;};
  for(unsigned trial=0;trial<100000u;++trial){
    NativeSegmentChronology c;
    uint32_t ticket=next(),prefix=1;uint64_t total=0;
    Check(c.Append({4,ticket,prefix},32,4));
    for(unsigned n=0;n<8;++n){
      const uint32_t delta=next();
      const uint32_t candidate=ticket+delta;
      const bool expected=delta!=0 && !(delta&1u) && total+delta<0x80000000ull;
      Check(c.Append({4,candidate,prefix+1},32,4)==expected);
      if(expected){ticket=candidate;total+=delta;++prefix;}
    }
  }
  std::cout<<"100000 independent modular ticket chronology trials (800000 appends) passed\n";
}
int main(){
  TestSegmentGenerationLifetime();
  TestRecoveryRevokesSourceAuthority();
  TestTicketChronology();
  NativeSegmentCompletion q;
  const std::array<NativeSegmentBoundary,3> batch{{{4,0xfffffffeu,3},{4,0,3},{4,2,9}}};
  Check(MatchesOriginalTicketIssue(0xfffffffeu,0));
  Check(!MatchesOriginalTicketIssue(0xfffffffeu,1));
  Check(ValidNativeSegmentBoundaries(batch,9,4));
  Check(!ValidNativeSegmentBoundaries(batch,8,4));
  Check(!ValidNativeSegmentBoundaries(batch,9,8));
  Check(q.RecordSubmittedBatch(1,batch,1));
  Check(q.MatchesSubmittedPrefix(1,batch,3));
  Check(!q.MatchesSubmittedPrefix(1,batch,2));
  Check(!q.MatchesSubmittedPrefix(1,std::span(batch).first(2),3));
  Check(!q.MatchesSubmittedPrefix(2,batch,3));
  Check(q.MatchesSubmittedPrefix(2,batch,0));
  Check(!q.MatchesSubmittedPrefix(0,batch,0));
  // The last exact checkpoint can still match when an earlier label changed.
  auto changed=batch;changed[0].prefix=2;
  Check(ValidNativeSegmentBoundaries(changed,9,4));
  Check(changed.back()==batch.back());
  Check(!q.MatchesSubmittedPrefix(1,changed,3));
  changed=batch;changed[0].ticket=0xfffffffcu;
  Check(ValidNativeSegmentBoundaries(changed,9,4));
  Check(!q.MatchesSubmittedPrefix(1,changed,3));
  const std::array<NativeSegmentBoundary,4> extension{{batch[0],batch[1],batch[2],{4,4,10}}};
  Check(q.MatchesSubmittedPrefix(1,extension,3));
  Check(!q.MatchesSubmittedPrefix(1,std::span(batch).last(1),1));
  Check(q.Completed(1,4,0)==false);
  Check(!q.Completed(2,4,0));
  Check(!q.Observe(2));Check(q.Completed(1,4,0)==false);
  Check(q.Observe(1));Check(q.Completed(1,4,0)==true);
  Check(!q.Observe(0));Check(!q.RecordSubmittedBatch(1,batch,2));
  std::array<NativeSegmentBoundary,NativeSegmentCompletion::Capacity> full{};
  for(size_t i=0;i<full.size();++i)full[i]={4,uint32_t(2u*i),uint32_t(i+1u)};
  Check(q.RecordSubmittedBatch(2,full,2));
  Check(!q.Completed(1,4,0));
  Check(!q.MatchesSubmittedPrefix(1,batch,3));
  Check(q.MatchesSubmittedPrefix(2,full,full.size()));
  Check(!q.RecordSubmittedBatch(3,batch,3));
  Check(q.Observe(2));Check(q.RecordSubmittedBatch(3,batch,3));
  Check(q.Completed(3,4,0)==false);
  // Separate queue submissions belonging to one source epoch are compared
  // as one ordered prefix, including 32-bit ticket rollover.
  NativeSegmentCompletion split;
  Check(split.RecordSubmittedBatch(9,std::span(batch).first(1),1));
  Check(split.MatchesSubmittedPrefix(9,extension,1));
  Check(split.RecordSubmittedBatch(9,std::span(batch).subspan(1),2));
  Check(split.MatchesSubmittedPrefix(9,extension,3));
  Check(split.Observe(1));
  Check(split.MatchesSubmittedPrefix(9,extension,3));
  Check(split.Completed(9,4,0)==false);
  // Both source writeback words remain exact until real host completion.
  NativeSegmentCompletion writes;
  auto witnessed=batch;
  witnessed[0].writeback=OriginalFenceWritebackIdentity{0x10000u,0x123u,0x2000u};
  witnessed[1].writeback=OriginalFenceWritebackIdentity{0x10000u,0x124u,0x3000u};
  // The actual FIFO owns the metadata by value and must never allow a
  // malformed first checkpoint to enter before the ledger sees it.
  NativePrefixQueue<uint32_t,8,32,16> fifo;
  Check(fifo.Begin(1));
  Check(fifo.Push({1,0,0,3,1},1u)==NativePrefixAdmission::Accepted);
  auto invalid=witnessed[0];invalid.writeback->address=0xfffffffcu;
  Check(fifo.PushCheckpoint(1,invalid,0u)==NativePrefixAdmission::Invalid);
  Check(!fifo.Close(1,3,1));
  Check(fifo.Take()->payload==1u && fifo.Empty());
  Check(fifo.Begin(2));
  Check(fifo.Push({2,0,0,3,1},2u)==NativePrefixAdmission::Accepted);
  Check(fifo.PushCheckpoint(2,witnessed[0],0u)==NativePrefixAdmission::Accepted);
  Check(fifo.PushCheckpoint(2,witnessed[1],0u)==NativePrefixAdmission::Accepted);
  Check(fifo.Close(2,3,1));
  Check(fifo.Take()->payload==2u);
  Check(fifo.Take()->checkpoint==witnessed[0]);
  Check(fifo.Take()->checkpoint==witnessed[1] && fifo.Empty());
  Check(writes.RecordSubmittedBatch(1,witnessed,1));
  Check(!writes.CompletedWriteback(1,4,0xfffffffeu));
  Check(!writes.Observe(2));
  Check(!writes.CompletedWriteback(1,4,0));
  Check(writes.Observe(1));
  const auto completion=writes.CompletedWriteback(1,4,0xfffffffeu);
  Check(completion && *completion==witnessed[0] && completion->writeback->EncodedCursor()==0x2003u);
  Check(writes.CompletedWriteback(1,4,0)==witnessed[1]);
  Check(!writes.CompletedWriteback(1,4,2)); // label has no writeback evidence
  Check(!writes.CompletedWriteback(2,4,0) && !writes.CompletedWriteback(1,8,0));
  auto changed_write=witnessed;changed_write[0].writeback->cursor^=4u;
  Check(!writes.MatchesSubmittedPrefix(1,changed_write,3));
  changed_write=witnessed;changed_write[0].writeback->segment^=4u;
  Check(!writes.MatchesSubmittedPrefix(1,changed_write,3));
  changed_write=witnessed;changed_write[0].writeback->address=0xfffffffcu;
  Check(!ValidNativeSegmentBoundaries(changed_write,9,4));
  changed_write[0].writeback->address=0xfffffff8u;
  Check(ValidNativeSegmentBoundaries(changed_write,9,4));
  Check(writes.RecordSubmittedBatch(2,full,2));
  Check(!writes.CompletedWriteback(1,4,0)); // evicted completion is not authority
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
