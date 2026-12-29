#include "../native_port/src/eor_havok_native_job_queue.h"
#include "../native_port/src/eor_havok_native_finish_dispatch.h"
#include "../native_port/src/eor_havok_native_job_pop_dispatch.h"
#include <array>
#include <chrono>
#include <algorithm>
#include <bit>
#include <cfenv>
#include <cstdlib>
#include <cstring>
#include <future>
#include <iostream>
#include <stdexcept>
#include <thread>
#include <vector>

using Q=hulk::eor::havok::NativeHavokJobQueue;
using namespace std::chrono_literals;

namespace {
void CheckImpl(bool ok,const char* expression,int line) {
    if(!ok) {
        std::cerr<<"Native USA Havok job queue regression failed at line "
                 <<line<<": "<<expression<<"\n";
        std::abort();
    }
}
#define Check(expression) CheckImpl((expression),#expression,__LINE__)

Q::JobQueueEntry Job(std::uint32_t id) {
    Q::JobQueueEntry entry{};
    std::memcpy(entry.data.data()+16u,&id,sizeof(id));
    return entry;
}
std::uint32_t Id(const Q::JobQueueEntry& entry) {
    std::uint32_t value=0;
    std::memcpy(&value,entry.data.data()+16u,sizeof(value));
    return value;
}

Q::PopResult KeepTransformedRemainder(
    void* context,const Q::DynamicDataView&,
    Q::JobQueueEntry& input,Q::JobQueueEntry& output) noexcept {
    auto& keep=*static_cast<bool*>(context);
    output=input; // r6: current executable chunk
    if(keep) {
        keep=false;
        const auto id=Id(input)+1u;
        std::memcpy(input.data.data()+16u,&id,sizeof(id)); // r5: remaining work
        return Q::PopResult::DoNotPopQueueEntry;
    }
    return Q::PopResult::PopQueueEntry;
}

struct PopContext {
    std::uint32_t calls=0u;
    std::uint32_t last_input_id=0u;
    std::uint32_t last_output_id=0u;
};
struct FinishContext {
    std::uint32_t id=200u;
    bool create=true;
    std::size_t completion_bytes=0u;
    std::uint16_t completion_tag=0u;
    PopContext pop{};
};
Q::PopResult Transform(void* opaque,const Q::DynamicDataView&,
    Q::JobQueueEntry& input,Q::JobQueueEntry& output) noexcept {
    if(opaque) {
        auto& context=static_cast<FinishContext*>(opaque)->pop;
        ++context.calls;
        context.last_input_id=Id(input);
    }
    output=input;
    const auto id=Id(input)+100u;
    std::memcpy(output.data.data()+16u,&id,sizeof(id));
    if(opaque)
        static_cast<FinishContext*>(opaque)->pop.last_output_id=Id(output);
    return Q::PopResult::PopQueueEntry;
}
Q::PopResult RecordPop(void* opaque,const Q::DynamicDataView&,
    Q::JobQueueEntry& input,Q::JobQueueEntry& output) noexcept {
    auto& context=*static_cast<PopContext*>(opaque);
    ++context.calls;
    context.last_input_id=Id(input);
    output=input;
    context.last_output_id=Id(output);
    return Q::PopResult::PopQueueEntry;
}
Q::JobCreationStatus Finish(void* ptr,const Q::DynamicDataView&,
    std::span<const std::byte> completion_input,Q::JobQueueEntryBatch& out) noexcept {
    auto& context=*static_cast<FinishContext*>(ptr);
    context.completion_bytes=completion_input.size();
    context.completion_tag=0u;
    if(completion_input.size()>=2u) {
        const auto hi=std::to_integer<std::uint8_t>(completion_input[0]);
        const auto lo=std::to_integer<std::uint8_t>(completion_input[1]);
        context.completion_tag=static_cast<std::uint16_t>((hi<<8u)|lo);
    }
    if(!context.create)return Q::JobCreationStatus::NoJobCreated;
    context.create=false;
    auto& entry=out.entries[0];
    entry.queue_index=1u;
    entry.job_priority=static_cast<std::uint32_t>(Q::JobPriority::Low);
    entry.job=Job(++context.id);
    out.count=1u;
    return Q::JobCreationStatus::JobCreated;
}

struct FinishPairContext { bool create=true; };
Q::JobCreationStatus FinishPair(void* ptr,const Q::DynamicDataView&,
    std::span<const std::byte>,Q::JobQueueEntryBatch& out) noexcept {
    auto& context=*static_cast<FinishPairContext*>(ptr);
    if(!context.create)return Q::JobCreationStatus::NoJobCreated;
    context.create=false;
    // The source FinishJobFunc's tag-4 branch first inserts the tag-5
    // continuation directly at the front of ring 0, then returns the
    // primary tag-6/tag-7 descriptor. The common completion helper inserts
    // that primary record afterwards, also at the front.
    out.entries[0].queue_index=0u;
    out.entries[0].job_priority=static_cast<std::uint32_t>(Q::JobPriority::High);
    out.entries[0].job=Job(500u); // direct tag-5 continuation
    out.entries[1].queue_index=0u;
    out.entries[1].job_priority=static_cast<std::uint32_t>(Q::JobPriority::High);
    out.entries[1].job=Job(600u); // returned primary descriptor
    out.count=2u;
    return Q::JobCreationStatus::JobCreated;
}
Q::JobCreationStatus FinishInvalidSecond(void*,const Q::DynamicDataView&,
    std::span<const std::byte>,Q::JobQueueEntryBatch& out) noexcept {
    out.entries[0].queue_index=0u;
    out.entries[0].job_priority=static_cast<std::uint32_t>(Q::JobPriority::High);
    out.entries[0].job=Job(700u);
    out.entries[1].queue_index=static_cast<std::uint32_t>(Q::kQueueCount);
    out.entries[1].job_priority=static_cast<std::uint32_t>(Q::JobPriority::High);
    out.entries[1].job=Job(701u);
    out.count=2u;
    return Q::JobCreationStatus::JobCreated;
}

static_assert(sizeof(Q::JobQueueEntry)==0x80u);
static_assert(sizeof(Q::JobQueueEntryInput)==0x90u);
static_assert(offsetof(Q::JobQueueEntryInput,queue_index)==0x00u);
static_assert(offsetof(Q::JobQueueEntryInput,job_priority)==0x04u);
static_assert(offsetof(Q::JobQueueEntryInput,job)==0x10u);
static_assert(sizeof(Q::DynamicDataHeader32)==0x0Cu);
static_assert(sizeof(Q::RingQueueDescriptor32)==0x14u);
static_assert(sizeof(Q::QueueQueryRule)==3u);
static_assert(sizeof(Q::DynamicDataLayout32)==0x5Cu);
static_assert(Q::kWorkerQueryTableOffset==0x3Cu);
static_assert(sizeof(Q::WorkerQueryTable32)==6u);

void TestAbiAndPriority() {
    Q queue;
    Check(queue.GetDynamicData().active_jobs==0);
    Check(queue.AddJob(Job(1),Q::JobPriority::Low,1u));
    Check(queue.AddJob(Job(2),Q::JobPriority::High,0u));
    Check(queue.AddJob(Job(3),Q::JobPriority::Low,0u));
    Q::JobQueueEntry out{};
    Check(queue.GetNextJob(0u,out,Q::WaitStatus::DoNotWaitForNextJob)==Q::JobStatus::GotNextJob);
    Check(Id(out)==2u);
    Check(queue.FinishJobAndGetNextJob(0u,std::span<const std::byte>(out.data),out,
        Q::WaitStatus::DoNotWaitForNextJob)==Q::JobStatus::GotNextJob);
    Check(Id(out)==3u);
    Check(queue.FinishJobAndGetNextJob(0u,std::span<const std::byte>(out.data),out,
        Q::WaitStatus::DoNotWaitForNextJob)==Q::JobStatus::GotNextJob);
    Check(Id(out)==1u);
    Check(queue.FinishJobAndGetNextJob(0u,std::span<const std::byte>(out.data),out,
        Q::WaitStatus::DoNotWaitForNextJob)==Q::JobStatus::WorkerSetFinished);
}

void TestFourRingsAndWorkerRules() {
    Q queue;
    Check(queue.AddJob(Job(10),Q::JobPriority::Low,2u));
    Check(queue.AddJob(Job(11),Q::JobPriority::Low,3u));
    Q::JobQueueEntry out{};
    Check(queue.GetNextJob(0u,out,Q::WaitStatus::DoNotWaitForNextJob)==Q::JobStatus::WorkerSetFinished);
    Check(queue.GetNextJob(1u,out,Q::WaitStatus::DoNotWaitForNextJob)==Q::JobStatus::WorkerSetFinished);
    Check(queue.GetStatistics().total_queued==2u);
    bool rejected_worker=false;
    try {(void)queue.GetNextJob(2u,out,Q::WaitStatus::DoNotWaitForNextJob);}
    catch(const std::invalid_argument&){rejected_worker=true;}
    Check(rejected_worker);
    for(std::uint8_t i=0;i<Q::kQueueCount;++i)
        Check(queue.AddJob(Job(i),Q::JobPriority::Low,i));
    const auto stats=queue.GetStatistics();
    Check(stats.total_queued==6u);
    for(auto capacity:stats.capacity_by_queue)Check(capacity==128u);
}

void TestRingGrowthAndWrap() {
    Q queue;
    for(std::uint32_t i=0;i<120u;++i)
        Check(queue.AddJob(Job(i),Q::JobPriority::Low,1u));
    Q::JobQueueEntry out{};
    Check(queue.GetNextJob(0u,out,Q::WaitStatus::DoNotWaitForNextJob)==Q::JobStatus::GotNextJob);
    Check(Id(out)==0u);
    for(std::uint32_t i=1;i<7u;++i) {
        Check(queue.FinishJobAndGetNextJob(0u,std::span<const std::byte>(out.data),out,
            Q::WaitStatus::DoNotWaitForNextJob)==Q::JobStatus::GotNextJob);
        Check(Id(out)==i);
    }
    for(std::uint32_t i=120u;i<140u;++i)
        Check(queue.AddJob(Job(i),Q::JobPriority::Low,1u));
    Check(queue.GetStatistics().capacity_by_queue[1]==256u);
    for(std::uint32_t i=7;i<140u;++i) {
        const auto status=queue.FinishJobAndGetNextJob(
            0u,std::span<const std::byte>(out.data),out,Q::WaitStatus::DoNotWaitForNextJob);
        Check(status==Q::JobStatus::GotNextJob);
        Check(Id(out)==i);
    }
    Check(queue.FinishJobAndGetNextJob(
        0u,std::span<const std::byte>(out.data),out,
        Q::WaitStatus::DoNotWaitForNextJob)==Q::JobStatus::WorkerSetFinished);
}

void TestCallbacksAndTransformedRemainder() {
    bool keep_once=true;
    Q kept(&KeepTransformedRemainder,nullptr,&keep_once);
    Check(kept.AddJob(Job(41),Q::JobPriority::High,0u));
    Q::JobQueueEntry out{};
    Check(kept.GetNextJob(0u,out,Q::WaitStatus::DoNotWaitForNextJob)==Q::JobStatus::GotNextJob);
    // Return the current chunk (r6) now; preserve the mutated remainder (r5) in the ring.
    Check(Id(out)==41u);
    Check(kept.GetDynamicData().queued_by_queue[0]==1u);
    Q::JobQueueEntry next{};
    Check(kept.FinishJobAndGetNextJob(0u,std::span<const std::byte>(out.data),next,
        Q::WaitStatus::DoNotWaitForNextJob)==Q::JobStatus::GotNextJob);
    Check(Id(next)==42u);
    Check(kept.FinishJobAndGetNextJob(0u,std::span<const std::byte>(next.data),out,
        Q::WaitStatus::DoNotWaitForNextJob)==Q::JobStatus::WorkerSetFinished);

    FinishContext context{};
    Q finished(&Transform,&Finish,&context);
    Check(finished.AddJob(Job(1),Q::JobPriority::High,0u));
    Check(finished.GetNextJob(0u,out,Q::WaitStatus::DoNotWaitForNextJob)==Q::JobStatus::GotNextJob);
    Check(Id(out)==101u);
    Check(finished.FinishJobAndGetNextJob(0u,std::span<const std::byte>(out.data),out,
        Q::WaitStatus::DoNotWaitForNextJob)==Q::JobStatus::GotNextJob);
    Check(Id(out)==301u);
    Check(context.completion_bytes==Q::kJobEntryBytes);
    Check(context.pop.calls==2u);
    Check(context.pop.last_input_id==201u);
    Check(context.pop.last_output_id==301u);

    std::array<std::byte,12> descriptor{};
    descriptor[0]=std::byte{0x00};
    descriptor[1]=std::byte{0x02};
    Check(finished.FinishJobAndGetNextJob(0u,descriptor,out,
        Q::WaitStatus::DoNotWaitForNextJob)==Q::JobStatus::WorkerSetFinished);
    Check(context.completion_bytes==descriptor.size());
    Check(context.completion_tag==2u);
}

void TestFinishCallbackCanPublishTag5AndPrimaryDescriptor() {
    FinishPairContext context{};
    Q queue(nullptr,&FinishPair,&context);
    Q::JobQueueEntry current{};
    Check(queue.AddJob(Job(100u),Q::JobPriority::High,0u));
    Check(queue.GetNextJob(0u,current,Q::WaitStatus::DoNotWaitForNextJob)==
          Q::JobStatus::GotNextJob && Id(current)==100u);
    const auto completion=std::span<const std::byte>(current.data);
    // Callback emits tag-5 first, then the ordinary primary descriptor. Both
    // are pushed to the front; therefore the later primary descriptor must
    // be the next job observed by the worker.
    Check(queue.FinishJobAndGetNextJob(0u,completion,current,
        Q::WaitStatus::DoNotWaitForNextJob)==Q::JobStatus::GotNextJob);
    Check(Id(current)==600u);
    Check(queue.GetDynamicData().queued_by_queue[0]==1u);
    Q::JobQueueEntry next{};
    Check(queue.FinishJobAndGetNextJob(0u,
        std::span<const std::byte>(current.data),next,
        Q::WaitStatus::DoNotWaitForNextJob)==Q::JobStatus::GotNextJob);
    Check(Id(next)==500u);
    Check(queue.FinishJobAndGetNextJob(0u,
        std::span<const std::byte>(next.data),current,
        Q::WaitStatus::DoNotWaitForNextJob)==Q::JobStatus::WorkerSetFinished);
    Check(queue.GetDynamicData().active_jobs==0);
}

void TestFinishBatchValidatesBeforeQueueMutation() {
    Q queue(nullptr,&FinishInvalidSecond,nullptr);
    Q::JobQueueEntry current{};
    Check(queue.AddJob(Job(1u),Q::JobPriority::High,0u));
    Check(queue.GetNextJob(0u,current,Q::WaitStatus::DoNotWaitForNextJob)==
          Q::JobStatus::GotNextJob);
    bool rejected=false;
    try {
        (void)queue.FinishJobAndGetNextJob(0u,
            std::span<const std::byte>(current.data),current,
            Q::WaitStatus::DoNotWaitForNextJob);
    } catch(const std::invalid_argument&) { rejected=true; }
    Check(rejected);
    const auto stats=queue.GetStatistics();
    Check(stats.total_queued==0u && stats.active_jobs==1u);
}

void TestFinishAddAndGetNextJob() {
    PopContext callback_context{};
    Q queue(&RecordPop,nullptr,&callback_context);
    Check(queue.AddJob(Job(500),Q::JobPriority::High,0u));
    Q::JobQueueEntry active{};
    Check(queue.GetNextJob(0u,active,Q::WaitStatus::DoNotWaitForNextJob)==Q::JobStatus::GotNextJob);
    Check(Id(active)==500u);
    Check(queue.GetDynamicData().active_jobs==1);
    auto continuation=Job(501);
    Check(queue.AddJobAndGetNextJob(1u,Q::JobPriority::High,0u,continuation,
        Q::WaitStatus::DoNotWaitForNextJob)==Q::JobStatus::GotNextJob);
    Check(Id(continuation)==501u);
    Check(queue.GetDynamicData().active_jobs==1);
    Check(callback_context.calls==2u);
    Check(callback_context.last_input_id==501u && callback_context.last_output_id==501u);
    Q::JobQueueEntry output{};
    Check(queue.FinishJobAndGetNextJob(0u,std::span<const std::byte>(continuation.data),output,
        Q::WaitStatus::DoNotWaitForNextJob)==Q::JobStatus::WorkerSetFinished);
    Check(queue.GetDynamicData().active_jobs==0);
}

void PutBe16(std::span<std::byte> bytes,std::size_t offset,std::uint16_t value) {
    bytes[offset]=std::byte((value>>8u)&0xffu);
    bytes[offset+1u]=std::byte(value&0xffu);
}
void PutBe32(std::span<std::byte> bytes,std::size_t offset,std::uint32_t value) {
    bytes[offset]=std::byte((value>>24u)&0xffu);
    bytes[offset+1u]=std::byte((value>>16u)&0xffu);
    bytes[offset+2u]=std::byte((value>>8u)&0xffu);
    bytes[offset+3u]=std::byte(value&0xffu);
}
std::uint16_t ReadBe16(std::span<const std::byte> bytes,std::size_t offset) {
    return static_cast<std::uint16_t>(
        (std::uint16_t(std::to_integer<std::uint8_t>(bytes[offset]))<<8u)|
        std::uint16_t(std::to_integer<std::uint8_t>(bytes[offset+1u])));
}
std::uint32_t ReadBe32(std::span<const std::byte> bytes,std::size_t offset) {
    return (std::uint32_t(std::to_integer<std::uint8_t>(bytes[offset]))<<24u)|
        (std::uint32_t(std::to_integer<std::uint8_t>(bytes[offset+1u]))<<16u)|
        (std::uint32_t(std::to_integer<std::uint8_t>(bytes[offset+2u]))<<8u)|
        std::uint32_t(std::to_integer<std::uint8_t>(bytes[offset+3u]));
}

void TestCp356FinishTag5AndTag12() {
    using AddressSpace=hulk::eor::havok::NativeHavokCompletionAddressSpace;
    using Dispatcher=hulk::eor::havok::NativeHavokFinishDispatcher;
    constexpr std::uint32_t state_address=0x10203040u;
    std::array<std::byte,16> state{};
    PutBe32(state,4u,2u);
    AddressSpace address_space;
    address_space.Register(state_address,state);
    Dispatcher dispatcher(address_space);
    Q queue(nullptr,&Dispatcher::QueueCallback,&dispatcher);

    auto tag5=Job(501u);
    PutBe16(tag5.data,0u,5u);
    PutBe32(tag5.data,8u,state_address);
    Check(queue.AddJob(tag5,Q::JobPriority::High,0u));
    Q::JobQueueEntry active{};
    Check(queue.GetNextJob(0u,active,Q::WaitStatus::DoNotWaitForNextJob)==
          Q::JobStatus::GotNextJob);
    Q::JobQueueEntry next{};
    Check(queue.FinishJobAndGetNextJob(0u,std::span<const std::byte>(active.data),next,
        Q::WaitStatus::DoNotWaitForNextJob)==Q::JobStatus::WorkerSetFinished);
    Check(ReadBe32(state,4u)==1u);
    Check(queue.GetDynamicData().active_jobs==0);
    Check(dispatcher.LastError()==
          hulk::eor::havok::NativeHavokFinishDispatchError::None);

    // PPC unsigned dword subtraction wraps exactly as the source operation.
    PutBe32(state,4u,0u);
    Q wrap_queue(nullptr,&Dispatcher::QueueCallback,&dispatcher);
    PutBe32(tag5.data,16u,502u);
    Check(wrap_queue.AddJob(tag5,Q::JobPriority::High,0u));
    Check(wrap_queue.GetNextJob(0u,active,Q::WaitStatus::DoNotWaitForNextJob)==
          Q::JobStatus::GotNextJob);
    Check(wrap_queue.FinishJobAndGetNextJob(0u,std::span<const std::byte>(active.data),next,
        Q::WaitStatus::DoNotWaitForNextJob)==Q::JobStatus::WorkerSetFinished);
    Check(ReadBe32(state,4u)==0xffffffffu);

    // Tag 12 follows the common no-output return and does not require +0x08
    // to resolve to a state object.
    Q tag12_queue(nullptr,&Dispatcher::QueueCallback,&dispatcher);
    auto tag12=Job(512u);
    PutBe16(tag12.data,0u,12u);
    PutBe32(tag12.data,8u,0u);
    Check(tag12_queue.AddJob(tag12,Q::JobPriority::High,0u));
    Check(tag12_queue.GetNextJob(0u,active,Q::WaitStatus::DoNotWaitForNextJob)==
          Q::JobStatus::GotNextJob);
    Check(tag12_queue.FinishJobAndGetNextJob(0u,std::span<const std::byte>(active.data),next,
        Q::WaitStatus::DoNotWaitForNextJob)==Q::JobStatus::WorkerSetFinished);
    Check(tag12_queue.GetDynamicData().active_jobs==0);

    // An unmapped pointer and every not-yet-translated tag fail closed without
    // decrementing the active worker count.
    Q rejected_queue(nullptr,&Dispatcher::QueueCallback,&dispatcher);
    auto unresolved=Job(520u);
    PutBe16(unresolved.data,0u,5u);
    PutBe32(unresolved.data,8u,0xdead0000u);
    Check(rejected_queue.AddJob(unresolved,Q::JobPriority::High,0u));
    Check(rejected_queue.GetNextJob(0u,active,Q::WaitStatus::DoNotWaitForNextJob)==
          Q::JobStatus::GotNextJob);
    bool rejected=false;
    try {
        (void)rejected_queue.FinishJobAndGetNextJob(0u,
            std::span<const std::byte>(active.data),next,
            Q::WaitStatus::DoNotWaitForNextJob);
    } catch(const std::runtime_error&) {rejected=true;}
    Check(rejected);
    Check(rejected_queue.GetDynamicData().active_jobs==1);
    Check(dispatcher.LastError()==
          hulk::eor::havok::NativeHavokFinishDispatchError::UnmappedStateAddress);

    // The original 13-entry switch only handles tags 1..13. Tag 14 is
    // the terminal continuation produced by tag 13 and takes the common
    // no-output return; tag 0 and tags above 13 use that same return.
    for(const std::uint16_t no_op_tag:{0u,14u,15u,0xffffu}) {
        Q no_op_queue(nullptr,&Dispatcher::QueueCallback,&dispatcher);
        auto no_op=Job(530u+no_op_tag);
        PutBe16(no_op.data,0u,no_op_tag);
        Check(no_op_queue.AddJob(no_op,Q::JobPriority::High,0u));
        Check(no_op_queue.GetNextJob(0u,active,Q::WaitStatus::DoNotWaitForNextJob)==
              Q::JobStatus::GotNextJob);
        Check(no_op_queue.FinishJobAndGetNextJob(0u,
            std::span<const std::byte>(active.data),next,
            Q::WaitStatus::DoNotWaitForNextJob)==Q::JobStatus::WorkerSetFinished);
        Check(no_op_queue.GetDynamicData().active_jobs==0);
        Check(dispatcher.LastError()==
              hulk::eor::havok::NativeHavokFinishDispatchError::None);
    }
}
void TestCp356Tag13Tag14Continuation() {
    using AddressSpace=hulk::eor::havok::NativeHavokCompletionAddressSpace;
    using Dispatcher=hulk::eor::havok::NativeHavokFinishDispatcher;
    constexpr std::uint32_t continuation_address=0x10209000u;
    std::array<std::byte,8> continuation{};
    PutBe32(continuation,4u,2u);
    AddressSpace address_space;
    address_space.Register(continuation_address,continuation);
    Dispatcher dispatcher(address_space);

    auto tag13=Job(613u);
    PutBe16(tag13.data,0u,13u);
    PutBe16(tag13.data,2u,0x1357u);
    PutBe32(tag13.data,4u,0x2468ACE0u);
    // Tag 13 uses its own +0x28 continuation pointer. +0x08 remains an
    // opaque copied header field and is not used to resolve this counter.
    PutBe32(tag13.data,8u,0u);
    PutBe32(tag13.data,0x28u,continuation_address);

    Q::JobQueueEntryBatch batch{};
    Check(dispatcher.Process(std::span<const std::byte>(tag13.data),batch)==
          Q::JobCreationStatus::NoJobCreated);
    Check(batch.count==0u);
    Check(ReadBe32(continuation,4u)==1u);
    Check(dispatcher.LastError()==
          hulk::eor::havok::NativeHavokFinishDispatchError::None);

    Check(dispatcher.Process(std::span<const std::byte>(tag13.data),batch)==
          Q::JobCreationStatus::JobCreated);
    Check(batch.count==1u);
    Check(batch.entries[0].queue_index==0u);
    Check(batch.entries[0].job_priority==
          static_cast<std::uint32_t>(Q::JobPriority::High));
    const auto& tag14=batch.entries[0].job.data;
    Check(ReadBe16(tag14,0u)==14u);
    Check(ReadBe16(tag14,2u)==0x1357u);
    Check(ReadBe32(tag14,4u)==0x2468ACE0u);
    Check(ReadBe32(tag14,8u)==0u);
    Check(ReadBe32(tag14,0x10u)==continuation_address);
    Check(ReadBe32(continuation,4u)==0u);

    auto null_pointer=Job(614u);
    PutBe16(null_pointer.data,0u,13u);
    batch={};
    Check(dispatcher.Process(std::span<const std::byte>(null_pointer.data),batch)==
          Q::JobCreationStatus::NoJobCreated);
    Check(batch.count==0u);
    Check(dispatcher.LastError()==
          hulk::eor::havok::NativeHavokFinishDispatchError::None);

    auto unmapped=Job(615u);
    PutBe16(unmapped.data,0u,13u);
    PutBe32(unmapped.data,0x28u,0xDEAD0000u);
    batch={};
    Check(dispatcher.Process(std::span<const std::byte>(unmapped.data),batch)==
          Q::JobCreationStatus::JobRejected);
    Check(batch.count==0u);
    Check(dispatcher.LastError()==
          hulk::eor::havok::NativeHavokFinishDispatchError::UnmappedStateAddress);
}

void TestCp356Tag13IsPublishedThroughNativeQueue() {
    using AddressSpace=hulk::eor::havok::NativeHavokCompletionAddressSpace;
    using Dispatcher=hulk::eor::havok::NativeHavokFinishDispatcher;
    constexpr std::uint32_t continuation_address=0x1020A000u;
    std::array<std::byte,8> continuation{};
    PutBe32(continuation,4u,1u);

    AddressSpace address_space;
    address_space.Register(continuation_address,continuation);
    Dispatcher dispatcher(address_space);
    Q queue(nullptr,&Dispatcher::QueueCallback,&dispatcher);

    auto tag13=Job(616u);
    PutBe16(tag13.data,0u,13u);
    PutBe16(tag13.data,2u,0x4321u);
    PutBe32(tag13.data,4u,0x12345678u);
    PutBe32(tag13.data,8u,0u);
    PutBe32(tag13.data,0x28u,continuation_address);
    Check(queue.AddJob(tag13,Q::JobPriority::High,0u));

    Q::JobQueueEntry active{};
    Check(queue.GetNextJob(0u,active,Q::WaitStatus::DoNotWaitForNextJob)==
          Q::JobStatus::GotNextJob);
    Q::JobQueueEntry next{};
    Check(queue.FinishJobAndGetNextJob(0u,
        std::span<const std::byte>(active.data),next,
        Q::WaitStatus::DoNotWaitForNextJob)==Q::JobStatus::GotNextJob);

    Check(ReadBe16(next.data,0u)==14u);
    Check(ReadBe16(next.data,2u)==0x4321u);
    Check(ReadBe32(next.data,4u)==0x12345678u);
    Check(ReadBe32(next.data,0x10u)==continuation_address);
    Check(ReadBe32(continuation,4u)==0u);
    Check(queue.GetDynamicData().active_jobs==1);
    Check(queue.GetDynamicData().queued_by_queue[0]==0u);
    Check(dispatcher.LastError()==
          hulk::eor::havok::NativeHavokFinishDispatchError::None);

    // Complete the generated tag-14 record. The retail switch routes it to
    // the common no-output return, so the active count must retire normally.
    Q::JobQueueEntry completed{};
    Check(queue.FinishJobAndGetNextJob(0u,
        std::span<const std::byte>(next.data),completed,
        Q::WaitStatus::DoNotWaitForNextJob)==Q::JobStatus::WorkerSetFinished);
    Check(queue.GetDynamicData().active_jobs==0);
    Check(dispatcher.LastError()==
          hulk::eor::havok::NativeHavokFinishDispatchError::None);
}


void TestCp341ShortIntegrateCompletionDescriptor() {
    using AddressSpace=hulk::eor::havok::NativeHavokCompletionAddressSpace;
    using Dispatcher=hulk::eor::havok::NativeHavokFinishDispatcher;
    using Q=hulk::eor::havok::NativeHavokJobQueue;

    static_assert(Q::kIntegrateCompletionDescriptorBytes==12u);
    constexpr std::uint32_t state_positive_address=0x1020F000u;
    constexpr std::uint32_t state_cleanup_address=0x1020F100u;
    std::array<std::byte,0x78> state_positive{};
    PutBe32(state_positive,0x00u,2u);
    PutBe32(state_positive,0x74u,1u); // Signed-positive -> tag 3.
    std::array<std::byte,0x78> state_cleanup{};
    PutBe32(state_cleanup,0x00u,1u);
    PutBe32(state_cleanup,0x4Cu,0x4C4C4C4Cu);
    PutBe32(state_cleanup,0x68u,0x68686868u);
    state_cleanup[0x58u]=std::byte{0x58};
    PutBe32(state_cleanup,0x6Cu,0x6C6C6C6Cu);

    AddressSpace address_space;
    address_space.Register(state_positive_address,state_positive);
    address_space.Register(state_cleanup_address,state_cleanup);
    Dispatcher dispatcher(address_space);

    std::array<std::byte,Q::kIntegrateCompletionDescriptorBytes> descriptor{};
    PutBe16(descriptor,0x00u,2u); // USA INTEGRATE completion tag.
    PutBe16(descriptor,0x02u,0x1357u);
    PutBe32(descriptor,0x04u,0x2468ACE0u);
    PutBe32(descriptor,0x08u,state_positive_address);

    Q::JobQueueEntryBatch batch{};
    Check(dispatcher.Process(std::span<const std::byte>(descriptor),batch)==
          Q::JobCreationStatus::NoJobCreated);
    Check(batch.count==0u);
    Check(ReadBe32(state_positive,0x00u)==1u);
    Check(dispatcher.LastError()==
          hulk::eor::havok::NativeHavokFinishDispatchError::None);

    Check(dispatcher.Process(std::span<const std::byte>(descriptor),batch)==
          Q::JobCreationStatus::JobCreated);
    Check(batch.count==1u);
    Check(batch.entries[0].queue_index==0u);
    Check(batch.entries[0].job_priority==
          static_cast<std::uint32_t>(Q::JobPriority::High));
    const auto& tag3=batch.entries[0].job.data;
    Check(ReadBe16(tag3,0x00u)==3u);
    Check(ReadBe16(tag3,0x02u)==0x1357u);
    Check(ReadBe32(tag3,0x04u)==0x2468ACE0u);
    Check(ReadBe32(tag3,0x08u)==state_positive_address);
    Check(ReadBe32(state_positive,0x00u)==0u);

    // The non-positive source branch invokes the shared tag-4 helper. A
    // 12-byte descriptor carries only the four header words; the native
    // output is zero-initialized and the helper writes its recovered fields.
    PutBe32(descriptor,0x08u,state_cleanup_address);
    batch={};
    Check(dispatcher.Process(std::span<const std::byte>(descriptor),batch)==
          Q::JobCreationStatus::JobCreated);
    Check(batch.count==1u);
    const auto& tag4=batch.entries[0].job.data;
    Check(ReadBe16(tag4,0x00u)==4u);
    Check(ReadBe16(tag4,0x02u)==0x1357u);
    Check(ReadBe32(tag4,0x04u)==0x2468ACE0u);
    Check(ReadBe32(tag4,0x08u)==state_cleanup_address);
    Check(ReadBe32(tag4,0x10u)==0x68686868u);
    Check(ReadBe32(tag4,0x14u)==0x4C4C4C4Cu);
    Check(tag4[0x18u]==std::byte{0x58});
    Check(tag4[0x20u]==std::byte{0u});
    Check(tag4[0x7Fu]==std::byte{0u});
    Check(ReadBe32(state_cleanup,0x00u)==0x6C6C6C6Cu);

    // Only the exact source-proven tag-2/12-byte pair is allowed.
    std::array<std::byte,Q::kIntegrateCompletionDescriptorBytes-1u> short_record{};
    std::array<std::byte,Q::kIntegrateCompletionDescriptorBytes+1u> long_record{};
    PutBe16(short_record,0x00u,2u);
    PutBe16(long_record,0x00u,2u);
    PutBe16(descriptor,0x00u,1u);
    for(const auto& invalid: {std::span<const std::byte>(short_record),
                              std::span<const std::byte>(long_record),
                              std::span<const std::byte>(descriptor)}) {
        batch={};
        Check(dispatcher.Process(invalid,batch)==Q::JobCreationStatus::JobRejected);
        Check(batch.count==0u);
        Check(dispatcher.LastError()==
              hulk::eor::havok::NativeHavokFinishDispatchError::InvalidRecord);
    }

    // End-to-end queue integration: a worker owns an active 128-byte record,
    // then reports its source-proven 12-byte INTEGRATE completion descriptor.
    constexpr std::uint32_t queue_state_address=0x1020F200u;
    std::array<std::byte,0x78> queue_state{};
    PutBe32(queue_state,0x00u,1u);
    PutBe32(queue_state,0x74u,1u);
    AddressSpace queue_space;
    queue_space.Register(queue_state_address,queue_state);
    Dispatcher queue_dispatcher(queue_space);
    Q queue(nullptr,&Dispatcher::QueueCallback,&queue_dispatcher);
    auto queued=Job(818u);
    Check(queue.AddJob(queued,Q::JobPriority::High,0u));
    Q::JobQueueEntry active{};
    Check(queue.GetNextJob(0u,active,Q::WaitStatus::DoNotWaitForNextJob)==
          Q::JobStatus::GotNextJob);
    Check(queue.GetDynamicData().active_jobs==1);

    std::array<std::byte,Q::kIntegrateCompletionDescriptorBytes> queue_descriptor{};
    PutBe16(queue_descriptor,0x00u,2u);
    PutBe16(queue_descriptor,0x02u,0xABCDu);
    PutBe32(queue_descriptor,0x04u,0x10293847u);
    PutBe32(queue_descriptor,0x08u,queue_state_address);
    Q::JobQueueEntry next{};
    Check(queue.FinishJobAndGetNextJob(
        0u,std::span<const std::byte>(queue_descriptor),next,
        Q::WaitStatus::DoNotWaitForNextJob)==Q::JobStatus::GotNextJob);
    Check(ReadBe16(next.data,0x00u)==3u);
    Check(ReadBe16(next.data,0x02u)==0xABCDu);
    Check(ReadBe32(next.data,0x04u)==0x10293847u);
    Check(ReadBe32(next.data,0x08u)==queue_state_address);
    Check(ReadBe32(queue_state,0x00u)==0u);
    Check(queue.GetDynamicData().active_jobs==1);
    Check(queue.GetDynamicData().queued_by_queue[0u]==0u);
    Check(queue_dispatcher.LastError()==
          hulk::eor::havok::NativeHavokFinishDispatchError::None);
}

void TestCp356Tag1AndTag2CounterPaths() {
    using AddressSpace=hulk::eor::havok::NativeHavokCompletionAddressSpace;
    using Dispatcher=hulk::eor::havok::NativeHavokFinishDispatcher;
    constexpr std::uint32_t state1_address=0x10206000u;
    constexpr std::uint32_t state2_address=0x10207000u;
    constexpr std::uint32_t state_incomplete_address=0x10208000u;

    std::array<std::byte,0x80> state1{};
    PutBe32(state1,0x00u,1u);
    PutBe32(state1,0x74u,2u); // signed-positive -> tag3 producer
    std::array<std::byte,0x80> state2{};
    PutBe32(state2,0x00u,1u);
    PutBe32(state2,0x4cu,0x4c4c4c4cu);
    PutBe32(state2,0x68u,0x68686868u);
    state2[0x58u]=std::byte{0x58};
    PutBe32(state2,0x6cu,0x6c6c6c6cu);
    PutBe32(state2,0x74u,0u); // not signed-positive -> in-place tag4 rewrite
    std::array<std::byte,0x80> state_incomplete{};
    PutBe32(state_incomplete,0x00u,2u);
    PutBe32(state_incomplete,0x74u,1u);

    AddressSpace space;
    space.Register(state1_address,state1);
    space.Register(state2_address,state2);
    space.Register(state_incomplete_address,state_incomplete);
    Dispatcher dispatcher(space);

    auto tag1=Job(601u);
    PutBe16(tag1.data,0u,1u);
    PutBe16(tag1.data,2u,0x1357u);
    PutBe32(tag1.data,4u,0x2468ACE0u);
    PutBe32(tag1.data,8u,state1_address);
    Q::JobQueueEntryBatch batch{};
    Check(dispatcher.Process(std::span<const std::byte>(tag1.data),batch)==
          Q::JobCreationStatus::JobCreated);
    Check(batch.count==1u);
    Check(batch.entries[0].queue_index==0u);
    Check(batch.entries[0].job_priority==
          static_cast<std::uint32_t>(Q::JobPriority::High));
    const auto& tag3=batch.entries[0].job.data;
    Check(ReadBe16(tag3,0u)==3u);
    Check(ReadBe16(tag3,2u)==0x1357u);
    Check(ReadBe32(tag3,4u)==0x2468ACE0u);
    Check(ReadBe32(tag3,8u)==state1_address);
    Check(ReadBe32(state1,0u)==0u);

    auto tag2=Job(602u);
    PutBe16(tag2.data,0u,2u);
    PutBe16(tag2.data,2u,0xABCDu);
    PutBe32(tag2.data,4u,0x10293847u);
    PutBe32(tag2.data,8u,state2_address);
    // Retain an unrelated byte to prove the host-owned in-place rewrite
    // copies the full 128-byte input record rather than zero-filling it.
    tag2.data[0x70u]=std::byte{0x7A};
    batch={};
    Check(dispatcher.Process(std::span<const std::byte>(tag2.data),batch)==
          Q::JobCreationStatus::JobCreated);
    Check(batch.count==1u);
    const auto& rewritten=batch.entries[0].job.data;
    Check(ReadBe16(rewritten,0u)==4u);
    Check(ReadBe16(rewritten,2u)==0xABCDu);
    Check(ReadBe32(rewritten,4u)==0x10293847u);
    Check(ReadBe32(rewritten,8u)==state2_address);
    Check(ReadBe32(rewritten,0x10u)==0x68686868u);
    Check(ReadBe32(rewritten,0x14u)==0x4c4c4c4cu);
    Check(std::to_integer<std::uint8_t>(rewritten[0x18u])==0x58u);
    Check(rewritten[0x70u]==std::byte{0x7A});
    Check(ReadBe32(state2,0u)==0x6c6c6c6cu);

    auto incomplete=Job(603u);
    PutBe16(incomplete.data,0u,1u);
    PutBe32(incomplete.data,8u,state_incomplete_address);
    batch={};
    Check(dispatcher.Process(std::span<const std::byte>(incomplete.data),batch)==
          Q::JobCreationStatus::NoJobCreated);
    Check(batch.count==0u);
    Check(ReadBe32(state_incomplete,0u)==1u);
}
void TestCp356Tag3AndTag7Continuations() {
    using AddressSpace=hulk::eor::havok::NativeHavokCompletionAddressSpace;
    using Dispatcher=hulk::eor::havok::NativeHavokFinishDispatcher;
    constexpr std::uint32_t tag3_state_address=0x10204000u;
    constexpr std::uint32_t tag7_state_address=0x10205000u;
    std::array<std::byte,0x80> tag3_state{};
    PutBe32(tag3_state,0x00u,0x10u);
    PutBe32(tag3_state,0x4cu,0x4c4c4c4cu);
    PutBe32(tag3_state,0x68u,0x68686868u);
    tag3_state[0x58u]=std::byte{0x58};
    PutBe32(tag3_state,0x6cu,0x6c6c6c6cu);

    std::array<std::byte,0x80> tag7_state{};
    PutBe32(tag7_state,0x00u,2u);
    PutBe32(tag7_state,0x78u,0x78787878u);
    PutBe16(tag7_state,0x7cu,3u);

    AddressSpace address_space;
    address_space.Register(tag3_state_address,tag3_state);
    address_space.Register(tag7_state_address,tag7_state);
    Dispatcher dispatcher(address_space);

    Q::JobQueueEntry tag3{};
    PutBe16(tag3.data,0u,3u);
    PutBe16(tag3.data,2u,0x1234u);
    PutBe32(tag3.data,4u,0x456789abu);
    PutBe32(tag3.data,8u,tag3_state_address);
    Q::JobQueueEntryBatch batch{};
    Check(dispatcher.Process(std::span<const std::byte>(tag3.data),batch)==
          Q::JobCreationStatus::JobCreated);
    Check(batch.count==1u);
    Check(batch.entries[0].queue_index==0u);
    Check(batch.entries[0].job_priority==static_cast<std::uint32_t>(Q::JobPriority::High));
    const auto& tag4=batch.entries[0].job.data;
    Check(ReadBe32(tag3_state,0u)==0x6c6c6c6cu);
    Check(ReadBe16(tag4,0u)==4u);
    Check(ReadBe16(tag4,2u)==0x1234u);
    Check(ReadBe32(tag4,4u)==0x456789abu);
    Check(ReadBe32(tag4,8u)==tag3_state_address);
    Check(ReadBe32(tag4,0x10u)==0x68686868u);
    Check(ReadBe32(tag4,0x14u)==0x4c4c4c4cu);
    Check(std::to_integer<std::uint8_t>(tag4[0x18u])==0x58u);

    Q::JobQueueEntry tag7{};
    PutBe16(tag7.data,0u,7u);
    PutBe16(tag7.data,2u,0xABCDu);
    PutBe32(tag7.data,4u,0x10293847u);
    PutBe32(tag7.data,8u,tag7_state_address);
    batch={};
    Check(dispatcher.Process(std::span<const std::byte>(tag7.data),batch)==
          Q::JobCreationStatus::NoJobCreated);
    Check(batch.count==0u);
    Check(ReadBe32(tag7_state,0u)==1u);

    // The second completion reaches zero: tag 8 is published at queue 0/high
    // and the parent's counter is restored from its BE16 +0x7C field.
    Check(dispatcher.Process(std::span<const std::byte>(tag7.data),batch)==
          Q::JobCreationStatus::JobCreated);
    Check(batch.count==1u);
    Check(batch.entries[0].queue_index==0u);
    Check(batch.entries[0].job_priority==static_cast<std::uint32_t>(Q::JobPriority::High));
    const auto& tag8=batch.entries[0].job.data;
    Check(ReadBe16(tag8,0u)==8u);
    Check(ReadBe16(tag8,2u)==0xABCDu);
    Check(ReadBe32(tag8,4u)==0x10293847u);
    Check(ReadBe32(tag8,8u)==tag7_state_address);
    Check(ReadBe32(tag8,0x10u)==0u);
    Check(ReadBe32(tag8,0x18u)==0u);
    Check(ReadBe32(tag8,0x1cu)==0x78787878u);
    Check(ReadBe32(tag7_state,0u)==3u);
}

void TestCp356Tag4Transitions() {
    using AddressSpace=hulk::eor::havok::NativeHavokCompletionAddressSpace;
    using Dispatcher=hulk::eor::havok::NativeHavokFinishDispatcher;
    constexpr std::uint32_t tag6_address=0x10208000u;
    constexpr std::uint32_t tag7_address=0x10208100u;
    constexpr std::uint32_t tag6_no_inline_address=0x10208200u;
    constexpr std::uint32_t incomplete_address=0x10208300u;

    std::array<std::byte,0x60> tag6_state{};
    std::array<std::byte,0x60> tag7_state{};
    std::array<std::byte,0x60> tag6_no_inline_state{};
    std::array<std::byte,0x60> incomplete_state{};
    tag6_state.fill(std::byte{0xA5});
    tag7_state.fill(std::byte{0xA5});
    tag6_no_inline_state.fill(std::byte{0xA5});
    incomplete_state.fill(std::byte{0xA5});

    auto initialize_tag6=[](std::array<std::byte,0x60>& state,
                            std::uint32_t count,std::uint8_t enqueue) {
        PutBe32(state,0u,count);
        PutBe32(state,0x14u,10u);
        PutBe32(state,0x18u,20u);
        PutBe32(state,0x30u,30u);
        PutBe32(state,0x3cu,40u);
        PutBe32(state,0x40u,50u);
        PutBe32(state,0x44u,60u);
        PutBe32(state,0x48u,70u);
        PutBe16(state,0x38u,7u);
        state[0x1du]=std::byte(enqueue);
        state[0x58u]=std::byte{1};
    };
    initialize_tag6(tag6_state,1u,1u);
    initialize_tag6(tag6_no_inline_state,1u,0u);
    initialize_tag6(incomplete_state,2u,1u);

    PutBe32(tag7_state,0u,1u);
    PutBe32(tag7_state,0x30u,0x11223344u);
    PutBe32(tag7_state,0x34u,0x55667788u);
    PutBe16(tag7_state,0x38u,9u);
    tag7_state[0x1du]=std::byte{1};
    tag7_state[0x58u]=std::byte{0};

    AddressSpace address_space;
    address_space.Register(tag6_address,tag6_state);
    address_space.Register(tag7_address,tag7_state);
    address_space.Register(tag6_no_inline_address,tag6_no_inline_state);
    address_space.Register(incomplete_address,incomplete_state);
    Dispatcher dispatcher(address_space);

    auto tag4=Job(640u);
    PutBe16(tag4.data,0u,4u);
    PutBe16(tag4.data,2u,0x1234u);
    PutBe32(tag4.data,4u,0x55667788u);
    PutBe32(tag4.data,8u,tag6_address);
    Q::JobQueueEntryBatch batch{};
    Check(dispatcher.Process(std::span<const std::byte>(tag4.data),batch)==
          Q::JobCreationStatus::JobCreated);
    Check(batch.count==2u);
    Check(batch.entries[0].queue_index==0u && batch.entries[1].queue_index==0u);
    Check(batch.entries[0].job_priority==
          static_cast<std::uint32_t>(Q::JobPriority::High));
    Check(batch.entries[1].job_priority==
          static_cast<std::uint32_t>(Q::JobPriority::High));
    Check(ReadBe16(batch.entries[0].job.data,0u)==5u);
    Check(ReadBe16(batch.entries[0].job.data,2u)==0x1234u);
    Check(ReadBe32(batch.entries[0].job.data,4u)==0x55667788u);
    Check(ReadBe32(batch.entries[0].job.data,8u)==tag6_address);
    const auto& primary6=batch.entries[1].job.data;
    Check(ReadBe16(primary6,0u)==6u);
    Check(ReadBe16(primary6,2u)==0x1234u);
    Check(ReadBe32(primary6,4u)==0x55667788u);
    Check(ReadBe32(primary6,8u)==tag6_address);
    Check(ReadBe32(primary6,0x10u)==10u);
    Check(ReadBe32(primary6,0x14u)==20u);
    Check(ReadBe32(primary6,0x18u)==20u);
    Check(ReadBe32(primary6,0x1cu)==30u);
    Check(ReadBe32(primary6,0x20u)==40u);
    Check(ReadBe32(primary6,0x24u)==60u);
    Check(ReadBe32(primary6,0x28u)==70u);
    Check(ReadBe32(tag6_state,0u)==0u);

    auto tag7=Job(641u);
    PutBe16(tag7.data,0u,4u);
    PutBe16(tag7.data,2u,0x4321u);
    PutBe32(tag7.data,4u,0x88776655u);
    PutBe32(tag7.data,8u,tag7_address);
    batch={};
    Check(dispatcher.Process(std::span<const std::byte>(tag7.data),batch)==
          Q::JobCreationStatus::JobCreated);
    Check(batch.count==2u);
    Check(ReadBe16(batch.entries[0].job.data,0u)==5u);
    const auto& primary7=batch.entries[1].job.data;
    Check(ReadBe16(primary7,0u)==7u);
    Check(ReadBe16(primary7,2u)==0x4321u);
    Check(ReadBe32(primary7,4u)==0x88776655u);
    Check(ReadBe32(primary7,8u)==tag7_address);
    Check(ReadBe32(primary7,0x10u)==0x11223344u);
    Check(ReadBe32(primary7,0x14u)==0x55667788u);
    Check(ReadBe32(tag7_state,0u)==9u);

    PutBe32(tag4.data,8u,tag6_no_inline_address);
    batch={};
    Check(dispatcher.Process(std::span<const std::byte>(tag4.data),batch)==
          Q::JobCreationStatus::JobCreated);
    Check(batch.count==1u);
    Check(ReadBe16(batch.entries[0].job.data,0u)==6u);
    Check(ReadBe32(tag6_no_inline_state,0u)==0u);

    PutBe32(tag4.data,8u,incomplete_address);
    batch={};
    Check(dispatcher.Process(std::span<const std::byte>(tag4.data),batch)==
          Q::JobCreationStatus::NoJobCreated);
    Check(batch.count==0u);
    Check(ReadBe32(incomplete_state,0u)==1u);
}

void TestCp356Tag4QueuePublicationOrder() {
    using AddressSpace=hulk::eor::havok::NativeHavokCompletionAddressSpace;
    using Dispatcher=hulk::eor::havok::NativeHavokFinishDispatcher;
    constexpr std::uint32_t state_address=0x10208400u;
    std::array<std::byte,0x60> state{};
    PutBe32(state,0u,1u);
    PutBe32(state,4u,1u);
    PutBe32(state,0x14u,10u);
    PutBe32(state,0x18u,20u);
    PutBe32(state,0x30u,30u);
    PutBe32(state,0x3cu,40u);
    PutBe32(state,0x40u,50u);
    PutBe32(state,0x44u,60u);
    PutBe32(state,0x48u,70u);
    PutBe16(state,0x38u,7u);
    state[0x1du]=std::byte{1};
    state[0x58u]=std::byte{1};

    AddressSpace address_space;
    address_space.Register(state_address,state);
    Dispatcher dispatcher(address_space);
    Q queue(nullptr,&Dispatcher::QueueCallback,&dispatcher);

    auto source=Job(642u);
    PutBe16(source.data,0u,4u);
    PutBe16(source.data,2u,0x1234u);
    PutBe32(source.data,4u,0x55667788u);
    PutBe32(source.data,8u,state_address);
    Check(queue.AddJob(source,Q::JobPriority::High,0u));

    Q::JobQueueEntry active{};
    Check(queue.GetNextJob(0u,active,Q::WaitStatus::DoNotWaitForNextJob)==
          Q::JobStatus::GotNextJob);
    Check(queue.FinishJobAndGetNextJob(
        0u,std::span<const std::byte>(active.data),active,
        Q::WaitStatus::DoNotWaitForNextJob)==Q::JobStatus::GotNextJob);
    Check(ReadBe16(active.data,0u)==6u);
    Check(queue.GetDynamicData().queued_by_queue[0u]==1u);

    Q::JobQueueEntry inline_tag5{};
    Check(queue.FinishJobAndGetNextJob(
        0u,std::span<const std::byte>(active.data),inline_tag5,
        Q::WaitStatus::DoNotWaitForNextJob)==Q::JobStatus::GotNextJob);
    Check(ReadBe16(inline_tag5.data,0u)==5u);
    Check(state[0x1cu]==std::byte{1});

    Q::JobQueueEntry output{};
    Check(queue.FinishJobAndGetNextJob(
        0u,std::span<const std::byte>(inline_tag5.data),output,
        Q::WaitStatus::DoNotWaitForNextJob)==Q::JobStatus::WorkerSetFinished);
    Check(ReadBe32(state,4u)==0u);
    Check(queue.GetDynamicData().active_jobs==0);
}

void TestCp359Tags8_9_10() {
    using AddressSpace=hulk::eor::havok::NativeHavokCompletionAddressSpace;
    using Dispatcher=hulk::eor::havok::NativeHavokFinishDispatcher;
    constexpr std::uint32_t state8_segment_address=0x10212000u;
    constexpr std::uint32_t state8_next_address=0x10212100u;
    constexpr std::uint32_t state8_end_address=0x10212200u;
    constexpr std::uint32_t state8_partial_address=0x10212300u;
    constexpr std::uint32_t object8_segment_address=0x10213000u;
    constexpr std::uint32_t object8_next_address=0x10213100u;
    constexpr std::uint32_t object8_end_address=0x10213200u;

    constexpr std::uint32_t state9_normal_address=0x10214000u;
    constexpr std::uint32_t state9_alternate_address=0x10214100u;
    constexpr std::uint32_t state9_partial_address=0x10214200u;

    constexpr std::uint32_t state10_linked_address=0x10215000u;
    constexpr std::uint32_t state10_empty_address=0x10215100u;
    constexpr std::uint32_t state10_partial_address=0x10215200u;
    constexpr std::uint32_t intermediate10_linked_address=0x10216000u;
    constexpr std::uint32_t intermediate10_empty_address=0x10216100u;
    constexpr std::uint32_t intermediate10_partial_address=0x10216200u;
    constexpr std::uint32_t node10_linked_address=0x10217000u;
    constexpr std::uint32_t node10_empty_address=0x10217100u;
    constexpr std::uint32_t node10_partial_address=0x10217200u;

    std::array<std::byte,0x80> state8_segment{},state8_next{},state8_end{},state8_partial{};
    std::array<std::byte,0x24> object8_segment{},object8_next{};
    std::array<std::byte,0x20> object8_end{};
    std::array<std::byte,0x80> state9_normal{},state9_alternate{},state9_partial{};
    std::array<std::byte,0x30> state10_linked{},state10_empty{},state10_partial{};
    std::array<std::byte,0x10> intermediate10_linked{},intermediate10_empty{},intermediate10_partial{};
    std::array<std::byte,8> node10_linked{},node10_empty{},node10_partial{};

    PutBe32(state8_segment,0u,1u);
    PutBe16(object8_segment,0x1eu,3u);
    PutBe32(object8_segment,0x20u,0xAABBCCDDu);

    PutBe32(state8_next,0u,1u);
    PutBe32(state8_next,0x78u,0x77778888u);
    PutBe16(state8_next,0x7cu,0x26u);
    PutBe16(object8_next,0x1eu,0u);

    PutBe32(state8_end,0u,1u);
    PutBe32(state8_end,0x30u,0x11112222u);
    PutBe32(state8_end,0x34u,0x33334444u);
    PutBe16(state8_end,0x3au,0x39u);
    PutBe16(object8_end,0x1eu,0u);

    PutBe32(state8_partial,0u,2u);

    PutBe32(state9_normal,0u,1u);
    PutBe32(state9_normal,0x78u,0x78787878u);
    PutBe16(state9_normal,0x7cu,0x7c7cu);
    PutBe32(state9_alternate,0u,1u);
    PutBe32(state9_alternate,0x14u,0x14141414u);
    PutBe16(state9_alternate,0x54u,0x5454u);
    PutBe32(state9_alternate,0x6cu,0x6c6c6c6cu);
    PutBe32(state9_alternate,0x78u,0x78787878u);
    PutBe32(state9_partial,0u,2u);

    for(auto* state:{&state10_linked,&state10_empty,&state10_partial}) {
        PutBe32(*state,0x20u,0xABCDEF01u);
        (*state)[0x1cu]=std::byte{0x7A};
    }
    PutBe32(state10_linked,0u,1u);
    PutBe32(state10_empty,0u,1u);
    PutBe32(state10_partial,0u,2u);
    PutBe32(intermediate10_linked,0x0cu,node10_linked_address);
    PutBe32(intermediate10_empty,0x0cu,node10_empty_address);
    PutBe32(intermediate10_partial,0x0cu,node10_partial_address);
    PutBe32(node10_linked,0u,0x11111111u);
    PutBe32(node10_linked,4u,0xEEEEEEEEu);
    PutBe32(node10_empty,0u,0u);
    PutBe32(node10_empty,4u,0xEEEEEEEEu);
    PutBe32(node10_partial,0u,0x22222222u);
    PutBe32(node10_partial,4u,0xEEEEEEEEu);

    AddressSpace address_space;
    address_space.Register(state8_segment_address,state8_segment);
    address_space.Register(state8_next_address,state8_next);
    address_space.Register(state8_end_address,state8_end);
    address_space.Register(state8_partial_address,state8_partial);
    address_space.Register(object8_segment_address,object8_segment);
    address_space.Register(object8_next_address,object8_next);
    address_space.Register(object8_end_address,object8_end);
    address_space.Register(state9_normal_address,state9_normal);
    address_space.Register(state9_alternate_address,state9_alternate);
    address_space.Register(state9_partial_address,state9_partial);
    address_space.Register(state10_linked_address,state10_linked);
    address_space.Register(state10_empty_address,state10_empty);
    address_space.Register(state10_partial_address,state10_partial);
    address_space.Register(intermediate10_linked_address,intermediate10_linked);
    address_space.Register(intermediate10_empty_address,intermediate10_empty);
    address_space.Register(intermediate10_partial_address,intermediate10_partial);
    address_space.Register(node10_linked_address,node10_linked);
    address_space.Register(node10_empty_address,node10_empty);
    address_space.Register(node10_partial_address,node10_partial);
    Dispatcher dispatcher(address_space);
    Q::JobQueueEntryBatch batch{};

    auto tag8_segment=Job(801u);
    PutBe16(tag8_segment.data,0u,8u);
    PutBe16(tag8_segment.data,2u,0x1234u);
    PutBe32(tag8_segment.data,4u,0x55667788u);
    PutBe32(tag8_segment.data,8u,state8_segment_address);
    PutBe32(tag8_segment.data,0x14u,5u);
    PutBe32(tag8_segment.data,0x18u,2u);
    PutBe32(tag8_segment.data,0x1cu,object8_segment_address);
    Check(dispatcher.Process(std::span<const std::byte>(tag8_segment.data),batch)==
          Q::JobCreationStatus::JobCreated);
    Check(batch.count==1u);
    Check(batch.entries[0].queue_index==0u);
    Check(batch.entries[0].job_priority==static_cast<std::uint32_t>(Q::JobPriority::High));
    const auto& tag8_active=batch.entries[0].job.data;
    Check(ReadBe16(tag8_active,0u)==8u);
    Check(ReadBe16(tag8_active,2u)==0x1234u);
    Check(ReadBe32(tag8_active,4u)==0x55667788u);
    Check(ReadBe32(tag8_active,8u)==state8_segment_address);
    Check(ReadBe32(tag8_active,0x14u)==5u);
    Check(ReadBe32(tag8_active,0x18u)==2u);
    Check(ReadBe32(tag8_active,0x1cu)==0xAABBCCDDu);
    Check(ReadBe32(state8_segment,0u)==3u);

    auto tag8_next=Job(802u);
    PutBe16(tag8_next.data,0u,8u);
    PutBe32(tag8_next.data,8u,state8_next_address);
    PutBe32(tag8_next.data,0x14u,5u);
    PutBe32(tag8_next.data,0x18u,2u);
    PutBe32(tag8_next.data,0x1cu,object8_next_address);
    batch={};
    Check(dispatcher.Process(std::span<const std::byte>(tag8_next.data),batch)==
          Q::JobCreationStatus::JobCreated);
    Check(batch.count==1u);
    const auto& tag8_continue=batch.entries[0].job.data;
    Check(ReadBe16(tag8_continue,0u)==8u);
    Check(ReadBe32(tag8_continue,0x18u)==3u);
    Check(ReadBe32(tag8_continue,0x1cu)==0x77778888u);
    Check(ReadBe32(state8_next,0u)==0x26u);

    auto tag8_end=Job(803u);
    PutBe16(tag8_end.data,0u,8u);
    PutBe32(tag8_end.data,8u,state8_end_address);
    PutBe32(tag8_end.data,0x14u,5u);
    PutBe32(tag8_end.data,0x18u,4u);
    PutBe32(tag8_end.data,0x1cu,object8_end_address);
    batch={};
    Check(dispatcher.Process(std::span<const std::byte>(tag8_end.data),batch)==
          Q::JobCreationStatus::JobCreated);
    Check(batch.count==1u);
    const auto& tag9_from_tag8=batch.entries[0].job.data;
    Check(ReadBe16(tag9_from_tag8,0u)==9u);
    Check(ReadBe32(tag9_from_tag8,0x10u)==0x11112222u);
    Check(ReadBe32(tag9_from_tag8,0x14u)==0x33334444u);
    Check(ReadBe32(tag9_from_tag8,0x18u)==ReadBe32(tag8_end.data,0x10u));
    Check(ReadBe32(state8_end,0u)==0x39u);

    auto tag8_partial=Job(804u);
    PutBe16(tag8_partial.data,0u,8u);
    PutBe32(tag8_partial.data,8u,state8_partial_address);
    PutBe32(tag8_partial.data,0x1cu,0xFEED0000u); // intentionally unmapped: not read before final counter
    batch={};
    Check(dispatcher.Process(std::span<const std::byte>(tag8_partial.data),batch)==
          Q::JobCreationStatus::NoJobCreated);
    Check(batch.count==0u);
    Check(ReadBe32(state8_partial,0u)==1u);

    auto tag9_normal=Job(901u);
    PutBe16(tag9_normal.data,0u,9u);
    PutBe32(tag9_normal.data,8u,state9_normal_address);
    PutBe32(tag9_normal.data,0x18u,2u);
    tag9_normal.data[0x1cu]=std::byte{0};
    batch={};
    Check(dispatcher.Process(std::span<const std::byte>(tag9_normal.data),batch)==
          Q::JobCreationStatus::JobCreated);
    Check(batch.count==1u);
    const auto& tag9_continue=batch.entries[0].job.data;
    Check(ReadBe16(tag9_continue,0u)==8u);
    Check(ReadBe32(tag9_continue,0x10u)==3u);
    Check(ReadBe32(tag9_continue,0x18u)==0u);
    Check(ReadBe32(tag9_continue,0x1cu)==0x78787878u);
    Check(ReadBe32(state9_normal,0u)==0x7c7cu);

    auto tag9_alternate=Job(902u);
    PutBe16(tag9_alternate.data,0u,9u);
    PutBe32(tag9_alternate.data,8u,state9_alternate_address);
    tag9_alternate.data[0x1cu]=std::byte{1};
    batch={};
    Check(dispatcher.Process(std::span<const std::byte>(tag9_alternate.data),batch)==
          Q::JobCreationStatus::JobCreated);
    Check(batch.count==1u);
    const auto& tag11_from_tag9=batch.entries[0].job.data;
    Check(ReadBe16(tag11_from_tag9,0u)==11u);
    Check(ReadBe32(tag11_from_tag9,0x10u)==0x78787878u);
    Check(ReadBe32(tag11_from_tag9,0x20u)==0x14141414u);
    Check(ReadBe16(tag11_from_tag9,0x24u)==0x5454u);
    Check(ReadBe16(tag11_from_tag9,0x26u)==0u);
    Check(ReadBe32(state9_alternate,0u)==0x6c6c6c6cu);

    auto tag9_partial=Job(903u);
    PutBe16(tag9_partial.data,0u,9u);
    PutBe32(tag9_partial.data,8u,state9_partial_address);
    batch={};
    Check(dispatcher.Process(std::span<const std::byte>(tag9_partial.data),batch)==
          Q::JobCreationStatus::NoJobCreated);
    Check(batch.count==0u);
    Check(ReadBe32(state9_partial,0u)==1u);

    auto tag10_linked=Job(1001u);
    PutBe16(tag10_linked.data,0u,10u);
    PutBe32(tag10_linked.data,8u,state10_linked_address);
    PutBe32(tag10_linked.data,0x10u,intermediate10_linked_address);
    batch={};
    Check(dispatcher.Process(std::span<const std::byte>(tag10_linked.data),batch)==
          Q::JobCreationStatus::NoJobCreated);
    Check(batch.count==0u);
    Check(ReadBe32(state10_linked,0u)==0u);
    Check(ReadBe32(state10_linked,0x20u)==node10_linked_address);
    Check(ReadBe32(node10_linked,4u)==0xABCDEF01u);
    Check(state10_linked[0x1cu]==std::byte{1});

    auto tag10_empty=Job(1002u);
    PutBe16(tag10_empty.data,0u,10u);
    PutBe32(tag10_empty.data,8u,state10_empty_address);
    PutBe32(tag10_empty.data,0x10u,intermediate10_empty_address);
    batch={};
    Check(dispatcher.Process(std::span<const std::byte>(tag10_empty.data),batch)==
          Q::JobCreationStatus::NoJobCreated);
    Check(ReadBe32(state10_empty,0x20u)==0xABCDEF01u);
    Check(ReadBe32(node10_empty,4u)==0xEEEEEEEEu);
    Check(state10_empty[0x1cu]==std::byte{1});

    auto tag10_partial=Job(1003u);
    PutBe16(tag10_partial.data,0u,10u);
    PutBe32(tag10_partial.data,8u,state10_partial_address);
    PutBe32(tag10_partial.data,0x10u,intermediate10_partial_address);
    batch={};
    Check(dispatcher.Process(std::span<const std::byte>(tag10_partial.data),batch)==
          Q::JobCreationStatus::NoJobCreated);
    Check(ReadBe32(state10_partial,0u)==1u);
    Check(ReadBe32(state10_partial,0x20u)==node10_partial_address);
    Check(ReadBe32(node10_partial,4u)==0xABCDEF01u);
    Check(state10_partial[0x1cu]==std::byte{0x7A});
}

void TestCp359CounterOnlyMappings() {
    using AddressSpace=hulk::eor::havok::NativeHavokCompletionAddressSpace;
    using Dispatcher=hulk::eor::havok::NativeHavokFinishDispatcher;
    using Q=hulk::eor::havok::NativeHavokJobQueue;
    constexpr std::uint32_t state_address=0x10218000u;
    std::array<std::byte,4> state{};
    AddressSpace address_space;
    address_space.Register(state_address,state);
    Dispatcher dispatcher(address_space);

    // These source arms only touch the BE32 state counter while work remains.
    // The mapped state owner intentionally contains no terminal-only fields.
    constexpr std::array<std::uint16_t,6> tags{1u,2u,4u,7u,8u,9u};
    for(const auto tag:tags) {
        PutBe32(state,0u,2u);
        std::array<std::byte,Q::kJobEntryBytes> full{};
        std::array<std::byte,Q::kIntegrateCompletionDescriptorBytes> integrate{};
        std::span<const std::byte> input;
        if(tag==2u) {
            PutBe16(integrate,0u,tag);
            PutBe32(integrate,8u,state_address);
            input=integrate;
        } else {
            PutBe16(full,0u,tag);
            PutBe32(full,8u,state_address);
            PutBe32(full,0x1cu,0xDEAD0000u);
            input=full;
        }
        Q::JobQueueEntryBatch batch{};
        Check(dispatcher.Process(input,batch)==Q::JobCreationStatus::NoJobCreated);
        Check(batch.count==0u);
        Check(ReadBe32(state,0u)==1u);
        Check(dispatcher.LastError()==
              hulk::eor::havok::NativeHavokFinishDispatchError::None);
    }

    // Terminal completion needs the larger state footprint. Missing tail
    // mappings are rejected transactionally: the counter is not decremented.
    for(const auto tag:tags) {
        PutBe32(state,0u,1u);
        std::array<std::byte,Q::kJobEntryBytes> full{};
        std::array<std::byte,Q::kIntegrateCompletionDescriptorBytes> integrate{};
        std::span<const std::byte> input;
        if(tag==2u) {
            PutBe16(integrate,0u,tag);
            PutBe32(integrate,8u,state_address);
            input=integrate;
        } else {
            PutBe16(full,0u,tag);
            PutBe32(full,8u,state_address);
            input=full;
        }
        Q::JobQueueEntryBatch batch{};
        Check(dispatcher.Process(input,batch)==Q::JobCreationStatus::JobRejected);
        Check(batch.count==0u);
        Check(ReadBe32(state,0u)==1u);
        Check(dispatcher.LastError()==
              hulk::eor::havok::NativeHavokFinishDispatchError::UnmappedStateAddress);
    }
}

void TestCp356Tag6AndTag11() {
    using AddressSpace=hulk::eor::havok::NativeHavokCompletionAddressSpace;
    using Dispatcher=hulk::eor::havok::NativeHavokFinishDispatcher;
    constexpr std::uint32_t tag6_state_address=0x1020B000u;
    constexpr std::uint32_t tag11_state_address=0x1020C000u;
    constexpr std::uint32_t tag11_incomplete_address=0x1020D000u;
    constexpr std::uint32_t tag11_underflow_address=0x1020E000u;
    constexpr std::uint32_t boundary_state_base=0x10210000u;
    constexpr std::uint32_t marker_state_base=0x10211000u;

    struct LengthCase {
        std::uint16_t bytes;
        std::uint32_t blocks;
    };
    constexpr std::array<LengthCase,7> length_cases{{
        {0u,0x02000000u},{1u,1u},{127u,1u},{128u,1u},
        {129u,2u},{255u,2u},{256u,2u}
    }};
    constexpr std::array<std::int32_t,5> signed_markers{{
        -1,0,4,5,6
    }};

    std::array<std::byte,0x20> tag6_state{};
    tag6_state.fill(std::byte{0xA5});
    tag6_state[0x1Cu]=std::byte{0};
    std::array<std::byte,0x10> tag11_state{};
    PutBe32(tag11_state,4u,4u);
    PutBe32(tag11_state,8u,0xDEADBEEFu);
    std::array<std::byte,0x10> tag11_incomplete{};
    PutBe32(tag11_incomplete,4u,3u);
    PutBe32(tag11_incomplete,8u,0xCAFEBABEu);
    std::array<std::byte,0x10> tag11_underflow{};
    PutBe32(tag11_underflow,4u,0u);
    PutBe32(tag11_underflow,8u,0x0BADF00Du);

    std::array<std::array<std::byte,0x10>,length_cases.size()> boundary_states{};
    std::array<std::array<std::byte,0x10>,signed_markers.size()> marker_states{};

    AddressSpace address_space;
    address_space.Register(tag6_state_address,tag6_state);
    address_space.Register(tag11_state_address,tag11_state);
    address_space.Register(tag11_incomplete_address,tag11_incomplete);
    address_space.Register(tag11_underflow_address,tag11_underflow);
    for(std::size_t i=0;i<boundary_states.size();++i) {
        PutBe32(boundary_states[i],4u,length_cases[i].blocks);
        PutBe32(boundary_states[i],8u,0xABCD0000u+static_cast<std::uint32_t>(i));
        address_space.Register(
            boundary_state_base+static_cast<std::uint32_t>(i)*0x100u,
            boundary_states[i]);
    }
    for(std::size_t i=0;i<marker_states.size();++i) {
        PutBe32(marker_states[i],4u,1u);
        PutBe32(marker_states[i],8u,0xBCDE0000u+static_cast<std::uint32_t>(i));
        address_space.Register(
            marker_state_base+static_cast<std::uint32_t>(i)*0x100u,
            marker_states[i]);
    }
    Dispatcher dispatcher(address_space);

    auto tag6=Job(660u);
    PutBe16(tag6.data,0u,6u);
    PutBe32(tag6.data,8u,tag6_state_address);
    Q::JobQueueEntryBatch batch{};
    Check(dispatcher.Process(std::span<const std::byte>(tag6.data),batch)==
          Q::JobCreationStatus::NoJobCreated);
    Check(batch.count==0u);
    Check(tag6_state[0x1Cu]==std::byte{1});
    for(std::size_t i=0;i<tag6_state.size();++i)
        if(i!=0x1Cu)Check(tag6_state[i]==std::byte{0xA5});

    auto tag11=Job(661u);
    PutBe16(tag11.data,0u,11u);
    PutBe16(tag11.data,2u,0x1234u);
    PutBe32(tag11.data,4u,0x55667788u);
    PutBe32(tag11.data,8u,tag11_state_address);
    PutBe16(tag11.data,0x24u,129u);
    PutBe32(tag11.data,0x28u,5u);

    batch={};
    Check(dispatcher.Process(std::span<const std::byte>(tag11.data),batch)==
          Q::JobCreationStatus::NoJobCreated);
    Check(batch.count==0u);
    Check(ReadBe32(tag11_state,4u)==2u);
    Check(ReadBe32(tag11_state,8u)==0u);

    Check(dispatcher.Process(std::span<const std::byte>(tag11.data),batch)==
          Q::JobCreationStatus::JobCreated);
    Check(batch.count==1u);
    Check(batch.entries[0].queue_index==1u);
    Check(batch.entries[0].job_priority==
          static_cast<std::uint32_t>(Q::JobPriority::High));
    const auto& tag12=batch.entries[0].job.data;
    Check(ReadBe16(tag12,0u)==12u);
    Check(ReadBe16(tag12,2u)==0x1234u);
    Check(ReadBe32(tag12,4u)==0x55667788u);
    Check(ReadBe32(tag12,8u)==tag11_state_address);
    Check(ReadBe16(tag12,0x10u)==1u);
    Check(ReadBe32(tag11_state,4u)==0u);

    auto incomplete=Job(662u);
    PutBe16(incomplete.data,0u,11u);
    PutBe32(incomplete.data,8u,tag11_incomplete_address);
    PutBe16(incomplete.data,0x24u,1u);
    PutBe32(incomplete.data,0x28u,6u);
    batch={};
    Check(dispatcher.Process(std::span<const std::byte>(incomplete.data),batch)==
          Q::JobCreationStatus::NoJobCreated);
    Check(batch.count==0u);
    Check(ReadBe32(tag11_incomplete,4u)==2u);
    Check(ReadBe32(tag11_incomplete,8u)==0xCAFEBABEu);

    auto underflow=Job(663u);
    PutBe16(underflow.data,0u,11u);
    PutBe32(underflow.data,8u,tag11_underflow_address);
    PutBe16(underflow.data,0x24u,1u);
    PutBe32(underflow.data,0x28u,6u);
    batch={};
    Check(dispatcher.Process(std::span<const std::byte>(underflow.data),batch)==
          Q::JobCreationStatus::NoJobCreated);
    Check(batch.count==0u);
    Check(ReadBe32(tag11_underflow,4u)==0xFFFFFFFFu);
    Check(ReadBe32(tag11_underflow,8u)==0x0BADF00Du);

    for(std::size_t i=0;i<length_cases.size();++i) {
        auto boundary=Job(670u+static_cast<std::uint32_t>(i));
        PutBe16(boundary.data,0u,11u);
        PutBe16(boundary.data,2u,static_cast<std::uint16_t>(0x2000u+i));
        PutBe32(boundary.data,4u,0x66770000u+static_cast<std::uint32_t>(i));
        const std::uint32_t state_address=
            boundary_state_base+static_cast<std::uint32_t>(i)*0x100u;
        PutBe32(boundary.data,8u,state_address);
        PutBe16(boundary.data,0x24u,length_cases[i].bytes);
        PutBe32(boundary.data,0x28u,6u);
        batch={};
        Check(dispatcher.Process(std::span<const std::byte>(boundary.data),batch)==
              Q::JobCreationStatus::JobCreated);
        Check(batch.count==1u);
        Check(batch.entries[0].queue_index==1u);
        Check(batch.entries[0].job_priority==
              static_cast<std::uint32_t>(Q::JobPriority::High));
        Check(ReadBe16(batch.entries[0].job.data,0u)==12u);
        Check(ReadBe16(batch.entries[0].job.data,0x10u)==1u);
        Check(ReadBe32(boundary_states[i],4u)==0u);
        Check(ReadBe32(boundary_states[i],8u)==
              0xABCD0000u+static_cast<std::uint32_t>(i));
    }

    for(std::size_t i=0;i<signed_markers.size();++i) {
        auto marker=Job(690u+static_cast<std::uint32_t>(i));
        PutBe16(marker.data,0u,11u);
        PutBe32(marker.data,8u,
            marker_state_base+static_cast<std::uint32_t>(i)*0x100u);
        PutBe16(marker.data,0x24u,1u);
        PutBe32(marker.data,0x28u,
            static_cast<std::uint32_t>(signed_markers[i]));
        batch={};
        Check(dispatcher.Process(std::span<const std::byte>(marker.data),batch)==
              Q::JobCreationStatus::JobCreated);
        Check(batch.count==1u);
        const std::uint32_t expected =
            signed_markers[i]<=5 ? 0u :
            0xBCDE0000u+static_cast<std::uint32_t>(i);
        Check(ReadBe32(marker_states[i],8u)==expected);
        Check(ReadBe32(marker_states[i],4u)==0u);
    }
}

void TestCp356Tag11QueueOnePublication() {
    using AddressSpace=hulk::eor::havok::NativeHavokCompletionAddressSpace;
    using Dispatcher=hulk::eor::havok::NativeHavokFinishDispatcher;
    constexpr std::uint32_t state_address=0x1020E000u;
    std::array<std::byte,0x0Cu> state{};
    PutBe32(state,4u,1u);
    PutBe32(state,8u,0xCAFEBABEu);

    AddressSpace address_space;
    address_space.Register(state_address,state);
    Dispatcher dispatcher(address_space);
    Q queue(nullptr,&Dispatcher::QueueCallback,&dispatcher);

    auto source=Job(663u);
    PutBe16(source.data,0u,11u);
    PutBe32(source.data,8u,state_address);
    PutBe16(source.data,0x24u,1u);
    PutBe32(source.data,0x28u,6u);
    Check(queue.AddJob(source,Q::JobPriority::High,1u));

    Q::JobQueueEntry active{};
    Check(queue.GetNextJob(1u,active,Q::WaitStatus::DoNotWaitForNextJob)==
          Q::JobStatus::GotNextJob);
    Q::JobQueueEntry continuation{};
    Check(queue.FinishJobAndGetNextJob(
        1u,std::span<const std::byte>(active.data),continuation,
        Q::WaitStatus::DoNotWaitForNextJob)==Q::JobStatus::GotNextJob);
    Check(ReadBe16(continuation.data,0u)==12u);
    Check(queue.GetDynamicData().queued_by_queue[1u]==0u);
    Check(queue.FinishJobAndGetNextJob(
        1u,std::span<const std::byte>(continuation.data),continuation,
        Q::WaitStatus::DoNotWaitForNextJob)==Q::JobStatus::WorkerSetFinished);
    Check(queue.GetDynamicData().active_jobs==0);
}

void TestCp360JobPopSelector7() {
    using AddressSpace=hulk::eor::havok::NativeHavokCompletionAddressSpace;
    using Selector=hulk::eor::havok::NativeHavokJobPopSelector7;
    using Status=hulk::eor::havok::NativeHavokJobPopSelector7Status;
    using Error=hulk::eor::havok::NativeHavokJobPopSelector7Error;

    constexpr std::uint32_t context_object_address=0x10230000u;
    constexpr std::uint32_t context_data_address=0x10231000u;
    constexpr std::uint32_t mixed_array_address=0x10240000u;
    constexpr std::uint32_t mixed_array_end=mixed_array_address+0x180u;
    constexpr std::uint32_t type2_array_address=0x10241000u;
    constexpr std::uint32_t early_return_address=0x10242000u;
    constexpr std::uint32_t late_return_address=0x10243000u;
    constexpr std::uint32_t invalid_type_address=0x10244000u;
    constexpr std::uint32_t short_array_address=0x10245000u;
    constexpr std::uint32_t empty_context_address=0x10246000u;

    std::array<std::byte,4> context_object{};
    PutBe32(context_object,0u,context_data_address);
    std::array<std::byte,0x1C0> context_data{};
    PutBe32(context_data,0x1B0u,0x3F800000u); // 1.0f
    PutBe32(context_data,0x1B4u,0x40000000u); // 2.0f
    PutBe32(context_data,0x1B8u,0x40400000u); // 3.0f
    PutBe32(context_data,0x1BCu,0x40800000u); // 4.0f

    std::array<std::byte,0x180> mixed{};
    constexpr std::uint32_t dispatcher_array_address=0x10247000u;
    std::array<std::byte,0x100> type2_then_type0{};
    std::array<std::byte,0x180> early_return{};
    std::array<std::byte,0x180> late_return{};
    std::array<std::byte,0x100> invalid_type{};
    std::array<std::byte,0x60> short_array{};

    auto initialize_record=[](std::span<std::byte> bytes,std::size_t base,
                              std::uint8_t type,
                              const std::array<std::uint32_t,4>& lanes) {
        bytes[base]=std::byte(type);
        for(std::size_t lane=0;lane<lanes.size();++lane)
            PutBe32(bytes,base+0x10u+lane*4u,lanes[lane]);
        for(std::size_t i=0;i<0x10u;++i) {
            bytes[base+0x40u+i]=std::byte{0xA5};
            bytes[base+0x50u+i]=std::byte{0x5A};
        }
    };
    auto is_zero=[](std::span<const std::byte> bytes,
                    std::size_t offset,std::size_t count) {
        for(std::size_t i=0;i<count;++i)
            if(bytes[offset+i]!=std::byte{0})return false;
        return true;
    };
    const std::array<std::uint32_t,4> input0{
        0x41200000u,0x41A00000u,0x41F00000u,0x42200000u
    }; // 10,20,30,40
    const std::array<std::uint32_t,4> input1{
        0x42480000u,0x42700000u,0x428C0000u,0x42A00000u
    }; // 50,60,70,80
    const std::array<std::uint32_t,4> input2{
        0x40A00000u,0x40C00000u,0x40E00000u,0x41000000u
    }; // 5,6,7,8
    const std::array<std::uint32_t,4> expected0{
        0x41300000u,0x41B00000u,0x42040000u,0x42300000u
    }; // 11,22,33,44
    const std::array<std::uint32_t,4> expected2{
        0x40C00000u,0x41000000u,0x41200000u,0x41400000u
    }; // 6,8,10,12

    initialize_record(mixed,0u,0u,input0);
    initialize_record(mixed,0x80u,1u,input1);
    initialize_record(mixed,0x100u,0u,input2);
    auto dispatcher_array=mixed;

    initialize_record(type2_then_type0,0u,2u,input1);
    initialize_record(type2_then_type0,0x80u,0u,input2);

    initialize_record(early_return,0u,3u,input0);
    initialize_record(early_return,0x80u,0u,input2);

    initialize_record(late_return,0u,0u,input0);
    initialize_record(late_return,0x80u,3u,input1);
    initialize_record(late_return,0x100u,0u,input2);

    initialize_record(invalid_type,0u,0u,input0);
    initialize_record(invalid_type,0x80u,4u,input1);

    initialize_record(short_array,0u,0u,input2);

    AddressSpace address_space;
    address_space.Register(context_object_address,context_object);
    address_space.Register(context_data_address,context_data);
    address_space.Register(mixed_array_address,mixed);
    address_space.Register(dispatcher_array_address,dispatcher_array);
    address_space.Register(type2_array_address,type2_then_type0);
    address_space.Register(early_return_address,early_return);
    address_space.Register(late_return_address,late_return);
    address_space.Register(invalid_type_address,invalid_type);
    address_space.Register(short_array_address,short_array);
    std::array<std::byte,4> empty_context{};
    address_space.Register(empty_context_address,empty_context);

    Selector selector(address_space,context_object_address);
    auto make_record=[](std::uint32_t begin,std::uint32_t end) {
        auto job=Job(360u);
        PutBe32(job.data,0x10u,begin);
        PutBe32(job.data,0x14u,end);
        return job;
    };

    // Exercise the actual USA worker task-switch entry, not only the isolated
    // 0x829161F0 helper: callback 0x8253AA70 uses r28 as the prepared context.
    hulk::eor::havok::NativeHavokCpuTaskDispatcher cpu_dispatcher(address_space);
    auto dispatched_job=make_record(dispatcher_array_address,
                                    dispatcher_array_address+0x180u);
    PutBe16(dispatched_job.data,0u,7u);
    Check(cpu_dispatcher.Process(context_object_address,
          std::span<const std::byte>(dispatched_job.data))==
          hulk::eor::havok::NativeHavokCpuTaskDispatchStatus::Processed);
    Check(cpu_dispatcher.LastError()==
          hulk::eor::havok::NativeHavokCpuTaskDispatchError::None);
    Check(cpu_dispatcher.LastSelector7Error()==Error::None);
    for(std::size_t lane=0;lane<4u;++lane) {
        Check(ReadBe32(dispatcher_array,0x10u+lane*4u)==expected0[lane]);
        Check(ReadBe32(dispatcher_array,0x100u+0x10u+lane*4u)==expected2[lane]);
    }

    auto job=make_record(mixed_array_address,mixed_array_end);
    const int previous_rounding=std::fegetround();
    Check(previous_rounding!=-1);
    Check(selector.Process(std::span<const std::byte>(job.data))==Status::Processed);
    Check(selector.LastError()==Error::None);
    Check(std::fegetround()==previous_rounding);
    for(std::size_t lane=0;lane<4u;++lane) {
        Check(ReadBe32(mixed,0x10u+lane*4u)==expected0[lane]);
        Check(ReadBe32(mixed,0x100u+0x10u+lane*4u)==expected2[lane]);
        Check(ReadBe32(mixed,0x80u+0x10u+lane*4u)==input1[lane]);
    }
    for(const std::size_t base:{0u,0x80u,0x100u}) {
        Check(is_zero(mixed,base+0x40u,0x10u));
        Check(is_zero(mixed,base+0x50u,0x10u));
    }

    job=make_record(type2_array_address,type2_array_address+0x100u);
    Check(selector.Process(std::span<const std::byte>(job.data))==Status::Processed);
    for(std::size_t lane=0;lane<4u;++lane) {
        Check(ReadBe32(type2_then_type0,0x10u+lane*4u)==input1[lane]);
        Check(ReadBe32(type2_then_type0,0x80u+0x10u+lane*4u)==expected2[lane]);
    }
    Check(is_zero(type2_then_type0,0x40u,0x10u));
    Check(is_zero(type2_then_type0,0x50u,0x10u));
    Check(is_zero(type2_then_type0,0x80u+0x40u,0x10u));
    Check(is_zero(type2_then_type0,0x80u+0x50u,0x10u));

    job=make_record(early_return_address,early_return_address+0x100u);
    const auto early_before=early_return;
    Check(selector.Process(std::span<const std::byte>(job.data))==Status::NoOperation);
    Check(early_return==early_before);

    job=make_record(late_return_address,late_return_address+0x180u);
    Check(selector.Process(std::span<const std::byte>(job.data))==Status::Processed);
    for(std::size_t lane=0;lane<4u;++lane) {
        Check(ReadBe32(late_return,0x10u+lane*4u)==expected0[lane]);
        Check(ReadBe32(late_return,0x100u+0x10u+lane*4u)==input2[lane]);
    }
    Check(is_zero(late_return,0x40u,0x10u));
    Check(is_zero(late_return,0x50u,0x10u));
    Check(late_return[0x100u]==std::byte{0u});

    job=make_record(invalid_type_address,invalid_type_address+0x100u);
    const auto invalid_before=invalid_type;
    Check(selector.Process(std::span<const std::byte>(job.data))==Status::Rejected);
    Check(selector.LastError()==Error::UnsupportedRecordType);
    Check(invalid_type==invalid_before); // validation pass prevents partial writes

    job=make_record(short_array_address,short_array_address+1u);
    Check(selector.Process(std::span<const std::byte>(job.data))==Status::Processed);
    for(std::size_t lane=0;lane<4u;++lane)
        Check(ReadBe32(short_array,0x10u+lane*4u)==expected2[lane]);

    job=make_record(0u,0u);
    Check(selector.Process(std::span<const std::byte>(job.data))==Status::Rejected);
    Check(selector.LastError()==Error::UnboundedEndAddress);

    job=make_record(0xFFFFFFFFu,0u);
    Check(selector.Process(std::span<const std::byte>(job.data))==Status::NoOperation);

    job=make_record(mixed_array_address,mixed_array_address);
    Check(selector.Process(std::span<const std::byte>(job.data))==Status::NoOperation);

    Selector missing_context(address_space,0u);
    job=make_record(mixed_array_address,mixed_array_end);
    Check(missing_context.Process(std::span<const std::byte>(job.data))==Status::Rejected);
    Check(missing_context.LastError()==Error::NullPreparedContext);
    Selector zero_context_pointer(address_space,empty_context_address);
    Check(zero_context_pointer.Process(std::span<const std::byte>(job.data))==Status::Rejected);
    Check(zero_context_pointer.LastError()==Error::NullPreparedContext);

    // The prepared-context object is still mapped, but its data target is not.
    address_space.Unregister(context_data_address);
    const auto mixed_after= mixed;
    Check(selector.Process(std::span<const std::byte>(job.data))==Status::Rejected);
    Check(selector.LastError()==Error::UnmappedPreparedContext);
    Check(mixed==mixed_after);
}

void TestCp367BuildAccumulatorsJob() {
    using AddressSpace=hulk::eor::havok::NativeHavokCompletionAddressSpace;
    using Adapter=hulk::eor::havok::NativeHavokBuildAccumulatorsJob;
    using Status=hulk::eor::havok::NativeHavokBuildAccumulatorsJobStatus;
    using Error=hulk::eor::havok::NativeHavokBuildAccumulatorsJobError;

    constexpr std::uint32_t worker_context=0x11000000u;
    constexpr std::uint32_t entity_array=0x11001000u;
    constexpr std::uint32_t task_header=0x11002000u;
    constexpr std::uint32_t accumulator_base=0x11003000u;
    constexpr std::array<std::uint32_t,4> entities{
        0x11004000u,0x11004200u,0x11004400u,0x11004600u
    };
    auto put_float=[](std::span<std::byte> bytes,std::size_t offset,float value) {
        PutBe32(bytes,offset,std::bit_cast<std::uint32_t>(value));
    };
    auto read_float=[](std::span<const std::byte> bytes,std::size_t offset) {
        return std::bit_cast<float>(ReadBe32(bytes,offset));
    };
    auto put_vector=[&](std::span<std::byte> bytes,std::size_t offset,
                        const std::array<float,4>& values) {
        for(std::size_t lane=0;lane<4u;++lane)
            put_float(bytes,offset+lane*4u,values[lane]);
    };
    auto initialize_entity=[&](std::array<std::byte,0x1C0>& entity,
                               std::uint8_t type,std::uint8_t deactivation,
                               bool rotated) {
        std::span<std::byte> motion(entity.data()+0xD0u,0xF0u);
        motion[8u]=std::byte(type);
        const std::array<std::array<float,3>,3> matrix=rotated
            ?std::array<std::array<float,3>,3>{{
                {{0.0f,1.0f,0.0f}},{{-1.0f,0.0f,0.0f}},{{0.0f,0.0f,1.0f}}
              }}
            :std::array<std::array<float,3>,3>{{
                {{1.0f,0.0f,0.0f}},{{0.0f,1.0f,0.0f}},{{0.0f,0.0f,1.0f}}
              }};
        for(std::size_t column=0;column<3u;++column)
            for(std::size_t row=0;row<3u;++row)
                put_float(motion,0x10u+column*0x10u+row*4u,
                          matrix[column][row]);
        put_vector(motion,0x50u,{0.0f,2.0f,4.0f,10.0f});
        put_vector(motion,0x60u,{10.0f,12.0f,14.0f,0.5f});
        put_float(motion,0xB4u,0.5f);
        put_float(motion,0xB8u,0.25f);
        motion[0xBEu]=std::byte(deactivation);
        put_vector(motion,0xC0u,{1.0f,2.0f,3.0f,4.0f});
        put_vector(motion,0xD0u,{4.0f,8.0f,12.0f,16.0f});
        put_vector(motion,0xE0u,{2.0f,4.0f,6.0f,8.0f});
    };

    std::array<std::byte,0x70> context_bytes{};
    put_float(context_bytes,0x60u,11.0f);
    put_float(context_bytes,0x64u,11.5f);
    put_float(context_bytes,0x68u,0.5f);
    put_float(context_bytes,0x6Cu,2.0f);

    std::array<std::byte,0x34> task_header_bytes{};
    PutBe32(task_header_bytes,0x30u,accumulator_base);
    std::array<std::byte,16> entity_array_bytes{};
    for(std::size_t i=0;i<entities.size();++i)
        PutBe32(entity_array_bytes,i*4u,entities[i]);

    std::array<std::byte,0x1C0> entity0{},entity1{},entity2{},entity3{};
    initialize_entity(entity0,1u,1u,false);
    initialize_entity(entity1,4u,7u,true);
    initialize_entity(entity2,2u,8u,false);
    initialize_entity(entity3,6u,9u,false);

    std::array<std::byte,6u*0x80u> accumulator_bytes{};
    for(std::size_t slot=0;slot<6u;++slot) {
        auto view=std::span<std::byte>(accumulator_bytes).subspan(slot*0x80u,0x80u);
        for(std::size_t i=0;i<view.size();++i)
            view[i]=std::byte((slot*17u+i*3u)&0xFFu);
        PutBe32(view,4u,0x12345678u+static_cast<std::uint32_t>(slot));
        PutBe32(view,8u,0x41140000u);
    }
    const auto original_accumulators=accumulator_bytes;
    const auto original_entity0=entity0;
    const auto original_entity3=entity3;

    AddressSpace address_space;
    address_space.Register(worker_context,context_bytes);
    address_space.Register(entity_array,entity_array_bytes);
    address_space.Register(task_header,task_header_bytes);
    address_space.Register(accumulator_base,accumulator_bytes);
    address_space.Register(entities[0],entity0);
    address_space.Register(entities[1],entity1);
    address_space.Register(entities[2],entity2);
    address_space.Register(entities[3],entity3);

    hulk::eor::havok::NativeHavokCpuTaskDispatcher task_dispatcher(address_space);
    auto job=Job(367u);
    PutBe16(job.data,0u,1u); // USA CPU-worker switch subtype 1.
    PutBe32(job.data,0x08u,task_header);
    PutBe32(job.data,0x10u,entity_array);
    PutBe16(job.data,0x14u,1u);
    PutBe16(job.data,0x16u,3u);
    Check(task_dispatcher.Process(worker_context,
          std::span<const std::byte>(job.data))==
          hulk::eor::havok::NativeHavokCpuTaskDispatchStatus::Processed);
    Check(task_dispatcher.LastError()==
          hulk::eor::havok::NativeHavokCpuTaskDispatchError::None);
    Check(task_dispatcher.LastTaskSubtype()==1u);

    // USA worker switch subtype 2 branches directly to common completion;
    // it is a deliberate task-body no-op, not an unsupported selector.
    auto no_op_task=job;
    PutBe16(no_op_task.data,0u,2u);
    const auto no_op_accumulators_before=accumulator_bytes;
    const auto no_op_entity_before=entity1;
    Check(task_dispatcher.Process(worker_context,
          std::span<const std::byte>(no_op_task.data))==
          hulk::eor::havok::NativeHavokCpuTaskDispatchStatus::NoOperation);
    Check(task_dispatcher.LastError()==
          hulk::eor::havok::NativeHavokCpuTaskDispatchError::None);
    Check(task_dispatcher.LastTaskSubtype()==2u);
    Check(accumulator_bytes==no_op_accumulators_before);
    Check(entity1==no_op_entity_before);

    // Neighboring selector 3 is not in the recovered native task subset.
    auto unsupported_task=job;
    PutBe16(unsupported_task.data,0u,3u);
    const auto unsupported_accumulators_before=accumulator_bytes;
    const auto unsupported_entity_before=entity1;
    Check(task_dispatcher.Process(worker_context,
          std::span<const std::byte>(unsupported_task.data))==
          hulk::eor::havok::NativeHavokCpuTaskDispatchStatus::Rejected);
    Check(task_dispatcher.LastError()==
          hulk::eor::havok::NativeHavokCpuTaskDispatchError::UnsupportedTaskSubtype);
    Check(accumulator_bytes==unsupported_accumulators_before);
    Check(entity1==unsupported_entity_before);

    Check(std::equal(accumulator_bytes.begin(),accumulator_bytes.begin()+0x100u,
                     original_accumulators.begin()));
    Check(std::equal(accumulator_bytes.begin()+0x280u,accumulator_bytes.end(),
                     original_accumulators.begin()+0x280u));
    Check(accumulator_bytes[2u*0x80u]==std::byte{0u});
    Check(accumulator_bytes[2u*0x80u+1u]==std::byte{0u});
    Check(accumulator_bytes[3u*0x80u]==std::byte{0u});
    Check(accumulator_bytes[3u*0x80u+1u]==std::byte{1u});
    Check(accumulator_bytes[4u*0x80u]==std::byte{1u});
    Check(accumulator_bytes[4u*0x80u+1u]==std::byte{1u});

    for(std::size_t slot=2u;slot<=4u;++slot) {
        const std::size_t base=slot*0x80u;
        Check(ReadBe32(accumulator_bytes,base+8u)==0x41140000u);
        Check(accumulator_bytes[base+2u]==original_accumulators[base+2u]);
        Check(accumulator_bytes[base+3u]==original_accumulators[base+3u]);
        for(std::size_t byte=0x0Cu;byte<0x10u;++byte)
            Check(accumulator_bytes[base+byte]==original_accumulators[base+byte]);
    }
    Check(ReadBe32(accumulator_bytes,2u*0x80u+4u)==7u);
    Check(ReadBe32(accumulator_bytes,3u*0x80u+4u)==8u);
    Check(ReadBe32(accumulator_bytes,4u*0x80u+4u)==0x1234567Cu);

    const std::array<float,4> damped_linear{3.0f,6.0f,9.0f,12.0f};
    const std::array<float,4> damped_angular{1.75f,3.5f,5.25f,7.0f};
    auto check_vector=[&](std::span<const std::byte> bytes,std::size_t offset,
                          const std::array<float,4>& expected) {
        for(std::size_t lane=0;lane<4u;++lane)
            Check(read_float(bytes,offset+lane*4u)==expected[lane]);
    };
    check_vector(entity1,0xD0u+0xD0u,damped_linear);
    check_vector(entity1,0xD0u+0xE0u,damped_angular);
    check_vector(entity2,0xD0u+0xD0u,damped_linear);
    check_vector(entity2,0xD0u+0xE0u,damped_angular);
    Check(entity0==original_entity0);
    Check(entity3==original_entity3);

    const std::array<std::array<float,4>,3> expected_box_matrix{{
        {{0.0f,-1.0f,0.0f,1.0f}},
        {{1.0f,0.0f,0.0f,1.0f}},
        {{0.0f,0.0f,1.0f,1.0f}}
    }};
    for(std::size_t column=0;column<3u;++column)
        for(std::size_t lane=0;lane<4u;++lane)
            Check(read_float(accumulator_bytes,2u*0x80u+0x50u+
                             column*0x10u+lane*4u)==expected_box_matrix[column][lane]);
    Check(read_float(accumulator_bytes,2u*0x80u+0x40u)==5.0f);
    Check(read_float(accumulator_bytes,2u*0x80u+0x44u)==7.0f);
    Check(read_float(accumulator_bytes,2u*0x80u+0x48u)==9.0f);
    Check(read_float(accumulator_bytes,2u*0x80u+0x4Cu)==5.25f);
    Check(read_float(accumulator_bytes,4u*0x80u+0x40u)==10.0f);
    Check(read_float(accumulator_bytes,4u*0x80u+0x44u)==12.0f);
    Check(read_float(accumulator_bytes,4u*0x80u+0x48u)==14.0f);
    Check(read_float(accumulator_bytes,4u*0x80u+0x4Cu)==0.5f);

    // A later invalid source prevents any earlier source/output store.
    constexpr std::uint32_t partial_array_address=0x11005000u;
    constexpr std::uint32_t partial_task_address=0x11006000u;
    constexpr std::uint32_t partial_output_address=0x11007000u;
    constexpr std::uint32_t good_entity_address=0x11008000u;
    constexpr std::uint32_t short_entity_address=0x11008200u;
    std::array<std::byte,8> partial_array{};
    PutBe32(partial_array,0u,good_entity_address);
    PutBe32(partial_array,4u,short_entity_address);
    std::array<std::byte,0x34> partial_task{};
    PutBe32(partial_task,0x30u,partial_output_address);
    std::array<std::byte,0x100> partial_output{};
    partial_output.fill(std::byte{0xA7});
    std::array<std::byte,0x1C0> good_entity{};
    initialize_entity(good_entity,4u,3u,false);
    std::array<std::byte,1> short_type{std::byte{4u}};
    std::array<std::byte,0x70> partial_context{};
    put_float(partial_context,0x60u,11.0f);
    put_float(partial_context,0x68u,0.5f);
    AddressSpace partial_space;
    partial_space.Register(partial_array_address,partial_array);
    partial_space.Register(partial_task_address,partial_task);
    partial_space.Register(partial_output_address,partial_output);
    partial_space.Register(good_entity_address,good_entity);
    partial_space.Register(short_entity_address+0xD8u,short_type);
    partial_space.Register(worker_context,partial_context);
    Adapter partial_adapter(partial_space,worker_context);
    auto partial_job=Job(368u);
    PutBe32(partial_job.data,0x08u,partial_task_address);
    PutBe32(partial_job.data,0x10u,partial_array_address);
    PutBe16(partial_job.data,0x14u,0u);
    PutBe16(partial_job.data,0x16u,2u);
    const auto partial_output_before=partial_output;
    const auto good_entity_before=good_entity;
    Check(partial_adapter.Process(std::span<const std::byte>(partial_job.data))==Status::Rejected);
    Check(partial_adapter.LastError()==Error::UnmappedMotionState);
    Check(partial_output==partial_output_before && good_entity==good_entity_before);

    // Dynamic/unknown types only require their type byte and do not read step
    // info or output slots, matching the USA jump-table skip paths.
    constexpr std::uint32_t skip_array_address=0x11009000u;
    constexpr std::uint32_t skip_task_address=0x1100A000u;
    constexpr std::uint32_t skip_entity_address=0x1100B000u;
    std::array<std::byte,4> skip_array{};
    PutBe32(skip_array,0u,skip_entity_address);
    std::array<std::byte,0x34> skip_task{};
    PutBe32(skip_task,0x30u,0u);
    std::array<std::byte,1> dynamic_type{std::byte{1u}};
    AddressSpace skip_space;
    skip_space.Register(skip_array_address,skip_array);
    skip_space.Register(skip_task_address,skip_task);
    skip_space.Register(skip_entity_address+0xD8u,dynamic_type);
    hulk::eor::havok::NativeHavokCpuTaskDispatcher skip_dispatcher(skip_space);
    auto skip_job=Job(369u);
    PutBe16(skip_job.data,0u,1u);
    PutBe32(skip_job.data,0x08u,skip_task_address);
    PutBe32(skip_job.data,0x10u,skip_array_address);
    PutBe16(skip_job.data,0x14u,0u);
    PutBe16(skip_job.data,0x16u,1u);
    Check(skip_dispatcher.Process(worker_context,
          std::span<const std::byte>(skip_job.data))==
          hulk::eor::havok::NativeHavokCpuTaskDispatchStatus::NoOperation);
    Check(skip_dispatcher.LastError()==
          hulk::eor::havok::NativeHavokCpuTaskDispatchError::None);
}

void TestCp372JobPopSelector1Chunking() {
    using AddressSpace=hulk::eor::havok::NativeHavokCompletionAddressSpace;
    using Selector=hulk::eor::havok::NativeHavokJobPopSelector1;
    using Status=hulk::eor::havok::NativeHavokJobPopSelector1Status;
    using Error=hulk::eor::havok::NativeHavokJobPopSelector1Error;

    constexpr std::uint32_t world_user_data=0x12000000u;
    constexpr std::uint32_t pointer_table=0x12001000u;
    constexpr std::array<std::uint32_t,4> targets{
        0x82010000u,0x82020000u,0x82030000u,0x82040000u
    };
    std::array<std::byte,0x2Cu> world_data{};
    PutBe32(world_data,0x28u,pointer_table);
    std::array<std::byte,targets.size()*4u> pointer_table_bytes{};
    for(std::size_t i=0;i<targets.size();++i)
        PutBe32(pointer_table_bytes,i*4u,targets[i]);

    AddressSpace address_space;
    address_space.Register(world_user_data,world_data);
    address_space.Register(pointer_table,pointer_table_bytes);
    Selector selector(address_space,world_user_data);

    auto input=Job(372u);
    PutBe16(input.data,0u,1u); // JobPop subtype 1.
    PutBe16(input.data,2u,2u); // Resolve pointer_table[2].
    PutBe16(input.data,0x14u,5u);
    PutBe16(input.data,0x16u,300u);
    auto original=input;
    Q::JobQueueEntry output{};

    // 300 entities are split into 128 + 128 + 44. The input entry retains
    // the unprocessed tail, while each output receives the next chunk.
    Check(selector.Process(input,output)==Status::KeepRemainder);
    Check(selector.LastError()==Error::None);
    Check(ReadBe32(output.data,4u)==targets[2]);
    Check(ReadBe16(output.data,0x14u)==5u);
    Check(ReadBe16(output.data,0x16u)==0x80u);
    Check(ReadBe16(input.data,0x14u)==133u);
    Check(ReadBe16(input.data,0x16u)==172u);
    for(std::size_t i=0;i<input.data.size();++i) {
        if((i>=0x14u && i<0x18u))continue;
        Check(input.data[i]==original.data[i]);
    }

    Check(selector.Process(input,output)==Status::KeepRemainder);
    Check(ReadBe16(output.data,0x14u)==133u);
    Check(ReadBe16(output.data,0x16u)==0x80u);
    Check(ReadBe16(input.data,0x14u)==261u);
    Check(ReadBe16(input.data,0x16u)==44u);

    Check(selector.Process(input,output)==Status::PopCurrentEntry);
    Check(selector.LastError()==Error::None);
    Check(ReadBe16(output.data,0x14u)==261u);
    Check(ReadBe16(output.data,0x16u)==44u);
    Check(ReadBe16(input.data,0x14u)==261u);
    Check(ReadBe16(input.data,0x16u)==44u);
    Check(ReadBe32(output.data,4u)==targets[2]);

    // Exactly 0x80 is not split. The PPC uses a strict unsigned greater-than.
    auto boundary=Job(373u);
    PutBe16(boundary.data,0u,1u);
    PutBe16(boundary.data,2u,1u);
    PutBe16(boundary.data,0x14u,0xFF80u);
    PutBe16(boundary.data,0x16u,0x80u);
    Q::JobQueueEntry boundary_out{};
    Check(selector.Process(boundary,boundary_out)==Status::PopCurrentEntry);
    Check(ReadBe16(boundary_out.data,0x16u)==0x80u);
    Check(ReadBe16(boundary.data,0x14u)==0xFF80u);

    // An unresolved table entry is rejected without mutating either record.
    constexpr std::uint32_t missing_world_data=0x12002000u;
    constexpr std::uint32_t missing_table=0x12003000u;
    std::array<std::byte,0x2Cu> missing_world{};
    PutBe32(missing_world,0x28u,missing_table);
    AddressSpace missing_space;
    missing_space.Register(missing_world_data,missing_world);
    Selector missing_selector(missing_space,missing_world_data);
    auto missing_in=Job(374u);
    PutBe16(missing_in.data,0u,1u);
    PutBe16(missing_in.data,2u,0u);
    PutBe16(missing_in.data,0x16u,300u);
    auto missing_out=Job(375u);
    const auto missing_in_before=missing_in;
    const auto missing_out_before=missing_out;
    Check(missing_selector.Process(missing_in,missing_out)==Status::Rejected);
    Check(missing_selector.LastError()==Error::UnmappedPointerTableEntry);
    Check(missing_in.data==missing_in_before.data);
    Check(missing_out.data==missing_out_before.data);
}

void TestCp373JobPopSelector0ItemDispatch() {
    using AddressSpace=hulk::eor::havok::NativeHavokCompletionAddressSpace;
    using Selector=hulk::eor::havok::NativeHavokJobPopSelector0;
    using Status=hulk::eor::havok::NativeHavokJobPopSelector0Status;
    using Error=hulk::eor::havok::NativeHavokJobPopSelector0Error;

    constexpr std::uint32_t world_user_data=0x13000000u;
    constexpr std::uint32_t pointer_table=0x13001000u;
    constexpr std::array<std::uint32_t,4> targets{
        0x82110000u,0x82120000u,0x82130000u,0x82140000u
    };
    std::array<std::byte,0x2Cu> world_data{};
    PutBe32(world_data,0x28u,pointer_table);
    std::array<std::byte,targets.size()*4u> table_bytes{};
    for(std::size_t i=0;i<targets.size();++i)
        PutBe32(table_bytes,i*4u,targets[i]);

    AddressSpace address_space;
    address_space.Register(world_user_data,world_data);
    address_space.Register(pointer_table,table_bytes);
    Selector selector(address_space,world_user_data);

    auto input=Job(376u);
    PutBe16(input.data,0u,0u);
    PutBe16(input.data,2u,1u);
    PutBe32(input.data,0x10u,3u);
    auto output=Q::JobQueueEntry{};

    // Selector 0 emits one item each time and mutates only input remainder.
    Check(selector.Process(input,output)==Status::KeepRemainder);
    Check(selector.LastError()==Error::None);
    Check(ReadBe32(output.data,4u)==targets[1]);
    Check(ReadBe16(output.data,2u)==1u);
    Check(ReadBe32(output.data,0x10u)==1u);
    Check(ReadBe16(input.data,2u)==2u);
    Check(ReadBe32(input.data,0x10u)==2u);

    Check(selector.Process(input,output)==Status::KeepRemainder);
    Check(ReadBe16(output.data,2u)==2u);
    Check(ReadBe32(output.data,0x10u)==1u);
    Check(ReadBe16(input.data,2u)==3u);
    Check(ReadBe32(input.data,0x10u)==1u);

    Check(selector.Process(input,output)==Status::PopCurrentEntry);
    Check(ReadBe16(output.data,2u)==3u);
    Check(ReadBe32(output.data,0x10u)==1u);
    Check(ReadBe16(input.data,2u)==3u);
    Check(ReadBe32(input.data,0x10u)==1u);
    Check(ReadBe32(output.data,4u)==targets[3]);

    // PPC uses signed cmpwi against one; values with the high bit set do not
    // enter the decrement/requeue path.
    auto signed_boundary=Job(377u);
    PutBe16(signed_boundary.data,0u,0u);
    PutBe16(signed_boundary.data,2u,1u);
    PutBe32(signed_boundary.data,0x10u,0x80000000u);
    Q::JobQueueEntry signed_output{};
    Check(selector.Process(signed_boundary,signed_output)==Status::PopCurrentEntry);
    Check(ReadBe32(signed_output.data,0x10u)==0x80000000u);
    Check(ReadBe16(signed_boundary.data,2u)==1u);

    auto one=Job(378u);
    PutBe16(one.data,0u,0u);
    PutBe16(one.data,2u,0u);
    PutBe32(one.data,0x10u,1u);
    Q::JobQueueEntry one_output{};
    Check(selector.Process(one,one_output)==Status::PopCurrentEntry);
    Check(ReadBe32(one_output.data,0x10u)==1u);
    Check(ReadBe16(one.data,2u)==0u);
}

void TestCp374JobPopSimpleSelectors() {
    using AddressSpace=hulk::eor::havok::NativeHavokCompletionAddressSpace;
    using Selector=hulk::eor::havok::NativeHavokJobPopSimpleSelectors;
    using Status=hulk::eor::havok::NativeHavokJobPopSimpleSelectorsStatus;
    using Error=hulk::eor::havok::NativeHavokJobPopSimpleSelectorsError;

    constexpr std::uint32_t world_user_data=0x14000000u;
    constexpr std::uint32_t pointer_table=0x14001000u;
    constexpr std::array<std::uint32_t,16> targets{
        0x82000000u,0x82010000u,0x82020000u,0x82030000u,
        0x82040000u,0x82050000u,0x82060000u,0x82070000u,
        0x82080000u,0x82090000u,0x820A0000u,0x820B0000u,
        0x820C0000u,0x820D0000u,0x820E0000u,0x820F0000u
    };
    std::array<std::byte,0x2Cu> world_data{};
    PutBe32(world_data,0x28u,pointer_table);
    std::array<std::byte,targets.size()*4u> table_bytes{};
    for(std::size_t i=0;i<targets.size();++i)
        PutBe32(table_bytes,i*4u,targets[i]);

    constexpr std::uint32_t linked_counter=0x14002000u;
    constexpr std::uint32_t zero_counter=0x14002010u;
    std::array<std::byte,4> linked_counter_bytes{};
    std::array<std::byte,4> zero_counter_bytes{};
    PutBe32(linked_counter_bytes,0u,0xAABBCCDDu);

    constexpr std::uint32_t linked_node=0x14003000u;
    constexpr std::uint32_t linked_node_next=0x14003100u;
    std::array<std::byte,0x20> linked_node_bytes{};
    PutBe32(linked_node_bytes,0u,linked_node_next);
    linked_node_bytes[0x1Cu]=std::byte{0u};
    std::array<std::byte,0x20> linked_node_done_bytes{};
    linked_node_done_bytes[0x1Cu]=std::byte{1u};

    AddressSpace address_space;
    address_space.Register(world_user_data,world_data);
    address_space.Register(pointer_table,table_bytes);
    address_space.Register(linked_counter,linked_counter_bytes);
    address_space.Register(zero_counter,zero_counter_bytes);
    address_space.Register(linked_node,linked_node_bytes);
    Selector selector(address_space,world_user_data);
    Selector no_table_selector(address_space,0u);

    // Selector 2 is the actual no-op and does not require a world table.
    auto no_op=Job(372u);
    PutBe16(no_op.data,0u,2u);
    auto no_op_output=Job(452u);
    Check(no_table_selector.Process(no_op,no_op_output)==Status::PopCurrentEntry);
    Check(no_table_selector.LastError()==Error::None);
    Check(no_op_output.data==no_op.data);

    // Selectors 3, 6 and 14 enter the shared 0x8253DAEC helper:
    // 16 doubleword copy from job_in to job_out, then table target at +4.
    for(const std::uint16_t subtype:{3u,6u,14u}) {
        auto input=Job(370u+subtype);
        PutBe16(input.data,0u,subtype);
        PutBe16(input.data,2u,subtype);
        for(std::size_t i=0;i<input.data.size();++i)
            input.data[i]=std::byte((i*11u+subtype)&0xFFu);
        PutBe16(input.data,0u,subtype);
        PutBe16(input.data,2u,subtype);
        const auto before=input;
        Q::JobQueueEntry output{};
        Check(selector.Process(input,output)==Status::PopCurrentEntry);
        Check(selector.LastError()==Error::None);
        auto expected=before.data;
        PutBe32(expected,4u,targets[subtype]);
        Check(output.data==expected);
        Check(input.data==before.data);
    }

    // Selector 5 only resolves its indexed target to job_out+4.
    auto selector5=Job(455u);
    PutBe16(selector5.data,0u,5u);
    PutBe16(selector5.data,2u,5u);
    Q::JobQueueEntry selector5_out{};
    Check(selector.Process(selector5,selector5_out)==Status::PopCurrentEntry);
    Check(ReadBe32(selector5_out.data,4u)==targets[5]);
    Check(selector5_out.data[0x10u]==selector5.data[0x10u]);

    // Selector 4 and 10 share the exact linked-counter body at 0x8253D99C.
    for(const std::uint16_t subtype:{4u,10u}) {
        auto input=Job(374u+subtype);
        PutBe16(input.data,0u,subtype);
        PutBe16(input.data,2u,3u);
        PutBe32(input.data,0x10u,linked_counter);
        Q::JobQueueEntry output{};
        Check(selector.Process(input,output)==Status::KeepRemainder);
        Check(selector.LastError()==Error::None);
        Check(ReadBe32(output.data,4u)==targets[3]);
        Check(ReadBe32(output.data,0x10u)==linked_counter);
        Check(ReadBe32(input.data,0x10u)==0xAABBCCDDu);

        auto done=Job(380u+subtype);
        PutBe16(done.data,0u,subtype);
        PutBe16(done.data,2u,3u);
        PutBe32(done.data,0x10u,zero_counter);
        Q::JobQueueEntry done_output{};
        Check(selector.Process(done,done_output)==Status::PopCurrentEntry);
        Check(ReadBe32(done_output.data,4u)==targets[3]);
        Check(ReadBe32(done.data,0x10u)==zero_counter);
    }

    // Selectors 7 and 9 advance a cursor by 0x4000 only while next < end.
    for(const std::uint16_t subtype:{7u,9u}) {
        auto input=Job(390u+subtype);
        PutBe16(input.data,0u,subtype);
        PutBe16(input.data,2u,subtype);
        PutBe32(input.data,0x10u,0x1000u);
        PutBe32(input.data,0x14u,0x9000u);
        Q::JobQueueEntry output{};
        Check(selector.Process(input,output)==Status::KeepRemainder);
        Check(ReadBe32(output.data,4u)==targets[subtype]);
        Check(ReadBe32(input.data,0x10u)==0x5000u);
        Check(ReadBe32(output.data,0x14u)==0x5000u);

        auto edge=Job(400u+subtype);
        PutBe16(edge.data,0u,subtype);
        PutBe16(edge.data,2u,subtype);
        PutBe32(edge.data,0x10u,0x5000u);
        PutBe32(edge.data,0x14u,0x9000u);
        Q::JobQueueEntry edge_output{};
        Check(selector.Process(edge,edge_output)==Status::PopCurrentEntry);
        Check(ReadBe32(edge.data,0x10u)==0x5000u);
        Check(ReadBe32(edge_output.data,0x14u)==0x9000u);
    }

    // Selector 8 consumes a linked node only when its flag at +0x1c is zero.
    auto node_job=Job(410u);
    PutBe16(node_job.data,0u,8u);
    PutBe16(node_job.data,2u,8u);
    PutBe32(node_job.data,0x1Cu,linked_node);
    Q::JobQueueEntry node_output{};
    Check(selector.Process(node_job,node_output)==Status::KeepRemainder);
    Check(ReadBe32(node_job.data,0x1Cu)==linked_node_next);
    Check(ReadBe32(node_output.data,0x1Cu)==linked_node);
    Check(ReadBe32(node_output.data,4u)==targets[8]);

    constexpr std::uint32_t done_node_address=0x14003200u;
    address_space.Register(done_node_address,linked_node_done_bytes);
    auto done_node_job=Job(411u);
    PutBe16(done_node_job.data,0u,8u);
    PutBe16(done_node_job.data,2u,8u);
    PutBe32(done_node_job.data,0x1Cu,done_node_address);
    Q::JobQueueEntry done_node_output{};
    Check(selector.Process(done_node_job,done_node_output)==Status::PopCurrentEntry);
    Check(ReadBe32(done_node_job.data,0x1Cu)==done_node_address);

    // Selector 11 splits an unsigned 16-bit count in 128-item batches.
    auto batch11=Job(412u);
    PutBe16(batch11.data,0u,11u);
    PutBe16(batch11.data,2u,11u);
    PutBe16(batch11.data,0x24u,260u);
    PutBe16(batch11.data,0x26u,10u);
    Q::JobQueueEntry batch11_out{};
    Check(selector.Process(batch11,batch11_out)==Status::KeepRemainder);
    Check(ReadBe16(batch11_out.data,0x24u)==0x80u);
    Check(ReadBe16(batch11.data,0x24u)==132u);
    Check(ReadBe16(batch11.data,0x26u)==138u);
    Q::JobQueueEntry batch11_out2{};
    Check(selector.Process(batch11,batch11_out2)==Status::KeepRemainder);
    Check(ReadBe16(batch11_out2.data,0x24u)==0x80u);
    Check(ReadBe16(batch11.data,0x24u)==4u);
    Check(ReadBe16(batch11.data,0x26u)==266u);
    Q::JobQueueEntry batch11_out3{};
    Check(selector.Process(batch11,batch11_out3)==Status::PopCurrentEntry);
    Check(ReadBe16(batch11_out3.data,0x24u)==4u);

    // Selector 13 uses signed cmpwi and emits four records / 0x200 bytes.
    auto batch13=Job(413u);
    PutBe16(batch13.data,0u,13u);
    PutBe16(batch13.data,2u,13u);
    PutBe32(batch13.data,0x10u,20u);
    PutBe32(batch13.data,0x14u,100u);
    PutBe32(batch13.data,0x18u,11u);
    Q::JobQueueEntry batch13_out{};
    Check(selector.Process(batch13,batch13_out)==Status::KeepRemainder);
    Check(ReadBe32(batch13_out.data,0x18u)==4u);
    Check(ReadBe32(batch13_out.data,0x20u)==0x200u);
    Check(ReadBe32(batch13.data,0x10u)==21u);
    Check(ReadBe32(batch13.data,0x14u)==104u);
    Check(ReadBe32(batch13.data,0x18u)==7u);
    Q::JobQueueEntry batch13_out2{};
    Check(selector.Process(batch13,batch13_out2)==Status::KeepRemainder);
    Check(ReadBe32(batch13_out2.data,0x18u)==4u);
    Check(ReadBe32(batch13.data,0x18u)==3u);

    auto signed_negative=Job(414u);
    PutBe16(signed_negative.data,0u,13u);
    PutBe16(signed_negative.data,2u,13u);
    PutBe32(signed_negative.data,0x18u,0x80000000u);
    Q::JobQueueEntry signed_negative_out{};
    Check(selector.Process(signed_negative,signed_negative_out)==Status::PopCurrentEntry);
    Check(ReadBe32(signed_negative.data,0x18u)==0x80000000u);

    // A missing linked node is rejected without mutating either queue record.
    auto missing=Job(415u);
    PutBe16(missing.data,0u,8u);
    PutBe16(missing.data,2u,8u);
    PutBe32(missing.data,0x1Cu,0x14009900u);
    auto missing_output=Job(416u);
    const auto missing_before=missing;
    const auto missing_output_before=missing_output;
    Check(selector.Process(missing,missing_output)==Status::Rejected);
    Check(selector.LastError()==Error::UnmappedLinkedNodeFlag);
    Check(missing.data==missing_before.data);
    Check(missing_output.data==missing_output_before.data);
}

struct OwnedArrayReleaseRecord {
    std::uint32_t calls=0u,address=0u;
    std::size_t bytes=0u;
    std::uint32_t memory_class=0u;
};
void ReleaseSelector12OwnedArray(void* context,std::uint32_t address,
    std::size_t bytes,std::uint32_t memory_class) noexcept {
    auto& record=*static_cast<OwnedArrayReleaseRecord*>(context);
    ++record.calls;record.address=address;record.bytes=bytes;record.memory_class=memory_class;
}
void TestCp375JobPopSelector12Fallback() {
    using AddressSpace=hulk::eor::havok::NativeHavokCompletionAddressSpace;
    using Selector=hulk::eor::havok::NativeHavokJobPopSelector12Fallback;
    using Status=hulk::eor::havok::NativeHavokJobPopSelector12FallbackStatus;
    using Error=hulk::eor::havok::NativeHavokJobPopSelector12FallbackError;
    using DynamicBatch=hulk::eor::havok::NativeHavokDynamicJobBatch;
    constexpr std::uint32_t world_user_data=0x15000000u,pointer_table=0x15001000u;
    constexpr std::array<std::uint32_t,16> targets{
        0x83000000u,0x83010000u,0x83020000u,0x83030000u,
        0x83040000u,0x83050000u,0x83060000u,0x83070000u,
        0x83080000u,0x83090000u,0x830A0000u,0x830B0000u,
        0x830C0000u,0x830D0000u,0x830E0000u,0x830F0000u};
    std::array<std::byte,0x2Cu> world_data{};PutBe32(world_data,0x28u,pointer_table);
    std::array<std::byte,targets.size()*4u> table_bytes{};
    for(std::size_t i=0;i<targets.size();++i)PutBe32(table_bytes,i*4u,targets[i]);
    AddressSpace address_space;address_space.Register(world_user_data,world_data);
    address_space.Register(pointer_table,table_bytes);
    Selector selector(address_space,world_user_data);

    // Null and zero-count states preserve the original one-item fallback.
    auto input=Job(475u);PutBe16(input.data,0u,12u);PutBe16(input.data,2u,3u);
    PutBe32(input.data,8u,0u);PutBe16(input.data,0x10u,3u);
    Q::JobQueueEntry output{};
    Check(selector.Process(input,output)==Status::KeepRemainder);
    Check(selector.LastError()==Error::None&&ReadBe32(output.data,4u)==targets[3]);
    Check(ReadBe16(output.data,2u)==3u&&ReadBe16(output.data,0x10u)==1u);
    Check(ReadBe16(input.data,2u)==4u&&ReadBe16(input.data,0x10u)==2u);
    Q::JobQueueEntry output2{};Check(selector.Process(input,output2)==Status::KeepRemainder);
    Check(ReadBe16(output2.data,2u)==4u&&ReadBe16(input.data,2u)==5u);
    Q::JobQueueEntry output3{};Check(selector.Process(input,output3)==Status::PopCurrentEntry);
    Check(ReadBe16(output3.data,2u)==5u);

    constexpr std::uint32_t empty_state=0x15002000u;
    std::array<std::byte,0x64> empty_state_bytes{};address_space.Register(empty_state,empty_state_bytes);
    auto state_fallback=Job(476u);PutBe16(state_fallback.data,0u,12u);
    PutBe16(state_fallback.data,2u,6u);PutBe32(state_fallback.data,8u,empty_state);
    PutBe16(state_fallback.data,0x10u,2u);Q::JobQueueEntry state_output{};
    Check(selector.Process(state_fallback,state_output)==Status::KeepRemainder);
    Check(ReadBe16(state_fallback.data,2u)==7u&&ReadBe16(state_fallback.data,0x10u)==1u);

    // Non-empty state without a native owner remains unchanged and fails closed.
    constexpr std::uint32_t unavailable_state=0x15002500u;
    std::array<std::byte,0x68> unavailable_state_bytes{};
    PutBe32(unavailable_state_bytes,0x60u,1u);
    address_space.Register(unavailable_state,unavailable_state_bytes);
    auto unavailable_job=Job(477u);PutBe16(unavailable_job.data,0u,12u);
    PutBe16(unavailable_job.data,2u,7u);PutBe32(unavailable_job.data,8u,unavailable_state);
    auto unavailable_output=Job(478u);
    const auto unavailable_job_before=unavailable_job;
    const auto unavailable_output_before=unavailable_output;
    Check(selector.Process(unavailable_job,unavailable_output)==Status::Rejected);
    Check(selector.LastError()==Error::DynamicBatchUnavailable);
    Check(unavailable_job.data==unavailable_job_before.data);
    Check(unavailable_output.data==unavailable_output_before.data);

    // Borrowed source array: preserve order and duplicates in the native sink.
    constexpr std::uint32_t borrowed_state=0x15003000u,borrowed_array=0x15004000u;
    constexpr std::uint32_t object_a=0x15005000u,object_b=0x15005100u;
    std::array<std::byte,0x68> borrowed_state_bytes{};
    std::array<std::byte,12> borrowed_array_bytes{};
    std::array<std::byte,0x40> object_a_bytes{},object_b_bytes{};
    PutBe32(borrowed_state_bytes,0x0Cu,10u);PutBe32(borrowed_state_bytes,0x10u,20u);
    PutBe32(borrowed_state_bytes,0x5Cu,borrowed_array);PutBe32(borrowed_state_bytes,0x60u,3u);
    PutBe32(borrowed_state_bytes,0x64u,3u);
    PutBe32(borrowed_array_bytes,0u,object_a);PutBe32(borrowed_array_bytes,4u,object_b);
    PutBe32(borrowed_array_bytes,8u,object_a);
    address_space.Register(borrowed_state,borrowed_state_bytes);
    address_space.Register(borrowed_array,borrowed_array_bytes);
    address_space.Register(object_a,object_a_bytes);address_space.Register(object_b,object_b_bytes);
    DynamicBatch borrowed_batch{targets[7]};
    Selector borrowed_selector(address_space,world_user_data,&borrowed_batch);
    auto borrowed_job=Job(479u);PutBe16(borrowed_job.data,0u,12u);
    PutBe16(borrowed_job.data,2u,7u);PutBe32(borrowed_job.data,8u,borrowed_state);
    PutBe16(borrowed_job.data,0x10u,9u);Q::JobQueueEntry borrowed_output{};
    Check(borrowed_selector.Process(borrowed_job,borrowed_output)==Status::KeepRemainder);
    Check(borrowed_selector.LastError()==Error::None);
    Check(ReadBe32(borrowed_output.data,4u)==targets[7]&&ReadBe16(borrowed_output.data,0x10u)==9u);
    Check(ReadBe16(borrowed_job.data,0x10u)==3u);
    Check(ReadBe16(object_a_bytes,0x20u)==2u&&ReadBe16(object_b_bytes,0x20u)==1u);
    Check(ReadBe32(borrowed_state_bytes,0x0Cu)==13u&&ReadBe32(borrowed_state_bytes,0x10u)==23u);
    Check(ReadBe32(borrowed_state_bytes,0x5Cu)==0u&&ReadBe32(borrowed_state_bytes,0x60u)==0u);
    Check(ReadBe32(borrowed_state_bytes,0x64u)==0x80000003u);
    Check((borrowed_batch.Snapshot()==std::vector<std::uint32_t>{object_a,object_b,object_a}));
    // The borrowed source mapping remains registered. Fallback then emits
    // the three native-list entries one at a time using the normal selector.
    Q::JobQueueEntry borrowed_output2{};
    Check(borrowed_selector.Process(borrowed_job,borrowed_output2)==Status::KeepRemainder);
    Check(ReadBe32(borrowed_output2.data,4u)==targets[7]&&ReadBe16(borrowed_output2.data,0x10u)==1u);
    Check(ReadBe16(borrowed_job.data,2u)==8u&&ReadBe16(borrowed_job.data,0x10u)==2u);

    // Owned source: capacity is state+0x64 low 31 bits, not count. PPC frees
    // capacity*4 bytes with memory class 22 when the high ownership bit is set.
    constexpr std::uint32_t owned_state=0x15006000u,owned_array=0x15007000u,object_c=0x15007100u;
    std::array<std::byte,0x68> owned_state_bytes{};
    std::array<std::byte,16> owned_array_bytes{};
    std::array<std::byte,0x40> object_c_bytes{};
    PutBe32(owned_state_bytes,0x0Cu,100u);PutBe32(owned_state_bytes,0x10u,200u);
    PutBe32(owned_state_bytes,0x5Cu,owned_array);PutBe32(owned_state_bytes,0x60u,1u);
    PutBe32(owned_state_bytes,0x64u,0x80000004u);PutBe32(owned_array_bytes,0u,object_c);
    address_space.Register(owned_state,owned_state_bytes);address_space.Register(owned_array,owned_array_bytes);
    address_space.Register(object_c,object_c_bytes);OwnedArrayReleaseRecord released{};
    DynamicBatch owned_batch{targets[9]};
    Selector owned_selector(address_space,world_user_data,&owned_batch,&ReleaseSelector12OwnedArray,&released);
    auto owned_job=Job(480u);PutBe16(owned_job.data,0u,12u);PutBe16(owned_job.data,2u,9u);
    PutBe32(owned_job.data,8u,owned_state);Q::JobQueueEntry owned_output{};
    Check(owned_selector.Process(owned_job,owned_output)==Status::KeepRemainder);
    Check(ReadBe16(object_c_bytes,0x20u)==0u);
    Check(ReadBe32(owned_state_bytes,0x5Cu)==0u&&ReadBe32(owned_state_bytes,0x60u)==0u);
    Check(owned_batch.Snapshot()==std::vector<std::uint32_t>{object_c});
    Check(released.calls==1u&&released.address==owned_array&&released.bytes==16u&&released.memory_class==22u);
    bool removed=false;try{address_space.Unregister(owned_array);}catch(const std::out_of_range&){removed=true;}
    Check(removed);

    // No release callback or exact allocation mapping rejects before any
    // visible mutation or batch append.
    constexpr std::uint32_t no_release_state=0x15008000u,no_release_array=0x15009000u,no_release_object=0x15009100u;
    std::array<std::byte,0x68> no_release_state_bytes{};
    std::array<std::byte,4> no_release_array_bytes{};
    std::array<std::byte,0x40> no_release_object_bytes{};
    PutBe32(no_release_state_bytes,0x5Cu,no_release_array);PutBe32(no_release_state_bytes,0x60u,1u);
    PutBe32(no_release_state_bytes,0x64u,0x80000001u);PutBe32(no_release_array_bytes,0u,no_release_object);
    address_space.Register(no_release_state,no_release_state_bytes);address_space.Register(no_release_array,no_release_array_bytes);
    address_space.Register(no_release_object,no_release_object_bytes);
    DynamicBatch no_release_batch{targets[10]};
    Selector no_release_selector(address_space,world_user_data,&no_release_batch);
    auto no_release_job=Job(481u);PutBe16(no_release_job.data,0u,12u);PutBe16(no_release_job.data,2u,10u);
    PutBe32(no_release_job.data,8u,no_release_state);auto no_release_output=Job(482u);
    const auto before_job=no_release_job,before_output=no_release_output;
    Check(no_release_selector.Process(no_release_job,no_release_output)==Status::Rejected);
    Check(no_release_selector.LastError()==Error::OwnedArrayReleaseUnavailable);
    Check(no_release_job.data==before_job.data&&no_release_output.data==before_output.data);
    Check(ReadBe32(no_release_state_bytes,0x60u)==1u&&ReadBe16(no_release_object_bytes,0x20u)==0u);
    Check(no_release_batch.Size()==0u);
}

void TestCp376PopDispatcherQueueIntegration() {
    using AddressSpace=hulk::eor::havok::NativeHavokCompletionAddressSpace;
    using Dispatcher=hulk::eor::havok::NativeHavokJobPopDispatcher;
    using Q=hulk::eor::havok::NativeHavokJobQueue;

    constexpr std::uint32_t world_user_data=0x16000000u;
    constexpr std::uint32_t pointer_table=0x16001000u;
    constexpr std::array<std::uint32_t,8> targets{
        0x84000000u,0x84010000u,0x84020000u,0x84030000u,
        0x84040000u,0x84050000u,0x84060000u,0x84070000u
    };
    std::array<std::byte,0x2Cu> world_data{};
    PutBe32(world_data,0x28u,pointer_table);
    std::array<std::byte,targets.size()*4u> table_bytes{};
    for(std::size_t i=0;i<targets.size();++i)
        PutBe32(table_bytes,i*4u,targets[i]);

    AddressSpace address_space;
    address_space.Register(world_user_data,world_data);
    address_space.Register(pointer_table,table_bytes);
    Dispatcher dispatcher(address_space,world_user_data);
    Q queue(&Dispatcher::Callback,nullptr,&dispatcher);

    auto item_job=Job(476u);
    PutBe16(item_job.data,0u,0u);
    PutBe16(item_job.data,2u,4u);
    PutBe32(item_job.data,0x10u,3u);
    Check(queue.AddJob(item_job,Q::JobPriority::Low,0u));

    Q::JobQueueEntry output0{};
    Check(queue.GetNextJob(0u,output0,Q::WaitStatus::DoNotWaitForNextJob)==
          Q::JobStatus::GotNextJob);
    Check(ReadBe32(output0.data,4u)==targets[4]);
    Check(ReadBe32(output0.data,0x10u)==1u);
    Check(queue.GetStatistics().total_queued==1u);
    Check(queue.GetStatistics().active_jobs==1u);

    Q::JobQueueEntry output1{};
    Check(queue.GetNextJob(0u,output1,Q::WaitStatus::DoNotWaitForNextJob)==
          Q::JobStatus::GotNextJob);
    Check(ReadBe16(output1.data,2u)==5u);
    Check(ReadBe32(output1.data,0x10u)==1u);
    Check(queue.GetStatistics().total_queued==1u);

    Q::JobQueueEntry output2{};
    Check(queue.GetNextJob(0u,output2,Q::WaitStatus::DoNotWaitForNextJob)==
          Q::JobStatus::GotNextJob);
    Check(ReadBe16(output2.data,2u)==6u);
    Check(ReadBe32(output2.data,0x10u)==1u);
    Check(queue.GetStatistics().total_queued==0u);
    Check(dispatcher.LastError()==
          hulk::eor::havok::NativeHavokJobPopDispatcherError::None);

    // A malformed subtype is rejected without becoming an active job and
    // without an infinite front-of-queue requeue loop.
    Dispatcher invalid_dispatcher(address_space,world_user_data);
    Q invalid_queue(&Dispatcher::Callback,nullptr,&invalid_dispatcher);
    auto invalid=Job(477u);
    PutBe16(invalid.data,0u,0x7FFFu);
    Check(invalid_queue.AddJob(invalid,Q::JobPriority::Low,0u));
    Q::JobQueueEntry invalid_output{};
    Check(invalid_queue.GetNextJob(0u,invalid_output,Q::WaitStatus::DoNotWaitForNextJob)==
          Q::JobStatus::JobInvalid);
    Check(invalid_queue.GetStatistics().total_queued==0u);
    Check(invalid_queue.GetStatistics().active_jobs==0u);
    Check(invalid_dispatcher.LastError()==
          hulk::eor::havok::NativeHavokJobPopDispatcherError::UnsupportedSubtype);
    Check(invalid_dispatcher.LastRejectedSubtype()==0x7FFFu);

    // Callback without a context returns RejectQueueEntry; a valid queue
    // turns that host validation failure into the source's JobInvalid status.
    Q null_context_queue(&Dispatcher::Callback,nullptr,nullptr);
    Check(null_context_queue.AddJob(item_job,Q::JobPriority::Low,0u));
    Q::JobQueueEntry null_context_output{};
    Check(null_context_queue.GetNextJob(0u,null_context_output,
          Q::WaitStatus::DoNotWaitForNextJob)==Q::JobStatus::JobInvalid);
}

void TestCp377SharedQueuePopAndFinishCallbacks() {
    using AddressSpace=hulk::eor::havok::NativeHavokCompletionAddressSpace;
    using Dispatcher=hulk::eor::havok::NativeHavokJobPopDispatcher;
    using Q=hulk::eor::havok::NativeHavokJobQueue;

    constexpr std::uint32_t world_user_data=0x17000000u;
    constexpr std::uint32_t pointer_table=0x17001000u;
    constexpr std::uint32_t completion_state=0x17002000u;
    std::array<std::byte,0x2Cu> world_data{};
    PutBe32(world_data,0x28u,pointer_table);
    std::array<std::byte,4u*4u> table_bytes{};
    for(std::size_t i=0;i<4u;++i)
        PutBe32(table_bytes,i*4u,0x85000000u+static_cast<std::uint32_t>(i)*0x10000u);
    std::array<std::byte,0x20> state_bytes{};

    AddressSpace address_space;
    address_space.Register(world_user_data,world_data);
    address_space.Register(pointer_table,table_bytes);
    address_space.Register(completion_state,state_bytes);

    Dispatcher callbacks(address_space,world_user_data);
    // Both function pointers share one callback context. Pop uses the
    // selector router; completion uses the FinishJobFunc tag state machine.
    Q queue(&Dispatcher::Callback,&Dispatcher::FinishCallback,&callbacks);

    auto queued=Job(477u);
    PutBe16(queued.data,0u,2u); // no-op JobPop selector
    Check(queue.AddJob(queued,Q::JobPriority::High,0u));

    Q::JobQueueEntry acquired{};
    Check(queue.GetNextJob(0u,acquired,Q::WaitStatus::DoNotWaitForNextJob)==
          Q::JobStatus::GotNextJob);
    Check(queue.GetStatistics().active_jobs==1u);

    auto finished=Job(478u);
    PutBe16(finished.data,0u,6u);
    PutBe32(finished.data,8u,completion_state);
    Q::JobQueueEntry next{};
    Check(queue.FinishJobAndGetNextJob(
        0u,std::span<const std::byte>(finished.data),next,
        Q::WaitStatus::DoNotWaitForNextJob)==Q::JobStatus::WorkerSetFinished);
    Check(state_bytes[0x1Cu]==std::byte{1u});
    Check(queue.GetStatistics().active_jobs==0u);
    Check(queue.GetStatistics().total_queued==0u);
    Check(callbacks.LastFinishError()==
          hulk::eor::havok::NativeHavokFinishDispatchError::None);
}

void TestWaitAndOpaqueWord() {
    Q queue;
    Check(queue.GetDynamicData().opaque_word==0u);
    Check(queue.AddJob(Job(1),Q::JobPriority::High,0u));
    Q::JobQueueEntry first{};
    Check(queue.GetNextJob(0u,first,Q::WaitStatus::DoNotWaitForNextJob)==Q::JobStatus::GotNextJob);
    Q::JobQueueEntry no_job{};
    Check(queue.GetNextJob(1u,no_job,Q::WaitStatus::DoNotWaitForNextJob)==Q::JobStatus::NoJobsAvailable);
    std::promise<void> ready;
    Q::JobQueueEntry worker_out{};
    Q::JobStatus worker_status=Q::JobStatus::NoJobsAvailable;
    std::thread worker_thread([&]{
        worker_status=queue.GetNextJob(0u,worker_out);
        ready.set_value();
    });
    for(unsigned i=0;i<1000u && queue.GetDynamicData().threads_waiting==0u;++i)
        std::this_thread::sleep_for(1ms);
    Check(queue.GetDynamicData().threads_waiting==1u);
    Check(queue.AddJob(Job(2),Q::JobPriority::High,0u));
    Check(ready.get_future().wait_for(2s)==std::future_status::ready);
    worker_thread.join();
    Check(worker_status==Q::JobStatus::GotNextJob && Id(worker_out)==2u);
    Check(queue.FinishJobAndGetNextJob(0u,std::span<const std::byte>(first.data),worker_out,
        Q::WaitStatus::DoNotWaitForNextJob)==Q::JobStatus::NoJobsAvailable);
    Check(queue.FinishJobAndGetNextJob(0u,std::span<const std::byte>(worker_out.data),worker_out,
        Q::WaitStatus::DoNotWaitForNextJob)==Q::JobStatus::WorkerSetFinished);
}
}

int main() {
    TestAbiAndPriority();
    TestFourRingsAndWorkerRules();
    TestRingGrowthAndWrap();
    TestCallbacksAndTransformedRemainder();
    TestFinishCallbackCanPublishTag5AndPrimaryDescriptor();
    TestFinishBatchValidatesBeforeQueueMutation();
    TestFinishAddAndGetNextJob();
    TestCp356FinishTag5AndTag12();
    TestCp356Tag13Tag14Continuation();
    TestCp356Tag13IsPublishedThroughNativeQueue();
    TestCp356Tag1AndTag2CounterPaths();
    TestCp341ShortIntegrateCompletionDescriptor();
    TestCp356Tag3AndTag7Continuations();
    TestCp356Tag4Transitions();
    TestCp356Tag4QueuePublicationOrder();
    TestCp359Tags8_9_10();
    TestCp359CounterOnlyMappings();
    TestCp356Tag6AndTag11();
    TestCp356Tag11QueueOnePublication();
    TestCp360JobPopSelector7();
    TestCp367BuildAccumulatorsJob();
    TestCp372JobPopSelector1Chunking();
    TestCp373JobPopSelector0ItemDispatch();
    TestCp374JobPopSimpleSelectors();
    TestCp375JobPopSelector12Fallback();
    TestCp376PopDispatcherQueueIntegration();
    TestCp377SharedQueuePopAndFinishCallbacks();
    TestWaitAndOpaqueWord();
    std::cout<<"Native USA Havok 4-queue core PASS\n";
}
