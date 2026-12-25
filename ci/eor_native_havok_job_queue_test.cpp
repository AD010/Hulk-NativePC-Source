#include "../native_port/src/eor_havok_native_job_queue.h"
#include <array>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <future>
#include <iostream>
#include <stdexcept>
#include <thread>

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
    TestWaitAndOpaqueWord();
    std::cout<<"Native USA Havok 4-queue core PASS\n";
}
