#include "../native_port/src/eor_havok_native_job_queue.h"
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

Q::PopResult KeepOnce(void* context,const Q::DynamicDataView&,std::uint32_t,
    Q::JobQueueEntry& in,Q::JobQueueEntry& out) noexcept {
    auto& keep=*static_cast<bool*>(context);
    if(keep) {
        keep=false;
        const auto id=Id(in)+1u;
        std::memcpy(in.data.data()+16u,&id,4u);
        out=in;
        return Q::PopResult::DoNotPopQueueEntry;
    }
    out=in;
    return Q::PopResult::PopQueueEntry;
}
struct PopContext {std::uint32_t callback_argument=0u;std::uint32_t calls=0u;};
struct FinishContext {
    std::uint32_t id=200;
    bool create=true;
    PopContext pop{};
};
Q::PopResult RecordCallbackArgument(void* opaque,const Q::DynamicDataView&,
    std::uint32_t callback_argument,Q::JobQueueEntry& in,Q::JobQueueEntry& out) noexcept {
    if(opaque) {
        auto& context=static_cast<PopContext*>(opaque)[0];
        context.callback_argument=callback_argument;
        ++context.calls;
    }
    out=in;
    return Q::PopResult::PopQueueEntry;
}
Q::PopResult Transform(void* opaque,const Q::DynamicDataView&,std::uint32_t callback_argument,
    Q::JobQueueEntry& in,Q::JobQueueEntry& out) noexcept {
    if(opaque) {
        auto& context=static_cast<FinishContext*>(opaque)->pop;
        context.callback_argument=callback_argument;
        ++context.calls;
    }
    auto id=Id(in)+1u;
    std::memcpy(in.data.data()+16u,&id,4u);
    out=in;
    id=Id(out)+99u;
    std::memcpy(out.data.data()+16u,&id,4u);
    return Q::PopResult::PopQueueEntry;
}
Q::JobCreationStatus Finish(void* ptr,const Q::DynamicDataView&,
    const Q::JobQueueEntry&,Q::JobQueueEntryInput& out) noexcept {
    auto& context=*static_cast<FinishContext*>(ptr);
    if(!context.create)return Q::JobCreationStatus::NoJobCreated;
    context.create=false;
    out.queue_index=1u;
    out.job_priority=static_cast<std::uint32_t>(Q::JobPriority::Low);
    out.job=Job(++context.id);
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
    // USA selector 0 searches queue0 before queue1.
    Check(queue.GetNextJob(0u,out,Q::WaitStatus::DoNotWaitForNextJob)==Q::JobStatus::GotNextJob);
    Check(Id(out)==2u);
    Check(queue.FinishJobAndGetNextJob(0u,&out,out,Q::WaitStatus::DoNotWaitForNextJob)==Q::JobStatus::GotNextJob);
    Check(Id(out)==3u);
    Check(queue.FinishJobAndGetNextJob(0u,&out,out,Q::WaitStatus::DoNotWaitForNextJob)==Q::JobStatus::GotNextJob);
    Check(Id(out)==1u);
    Check(queue.FinishJobAndGetNextJob(0u,&out,out,Q::WaitStatus::DoNotWaitForNextJob)==Q::JobStatus::WorkerSetFinished);
}

void TestFourRingsAndWorkerRules() {
    Q queue;
    Check(queue.AddJob(Job(10),Q::JobPriority::Low,2u));
    Check(queue.AddJob(Job(11),Q::JobPriority::Low,3u));
    Q::JobQueueEntry out{};
    // Both USA query rows contain only queues 0 and 1. Queues 2/3 are
    // independent ring storage and are not returned by these two selectors.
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
        Check(queue.FinishJobAndGetNextJob(0u,&out,out,Q::WaitStatus::DoNotWaitForNextJob)==Q::JobStatus::GotNextJob);
        Check(Id(out)==i);
    }
    for(std::uint32_t i=120u;i<140u;++i)
        Check(queue.AddJob(Job(i),Q::JobPriority::Low,1u));
    Check(queue.GetStatistics().capacity_by_queue[1]==256u);
    for(std::uint32_t i=7;i<140u;++i) {
        const auto status=queue.FinishJobAndGetNextJob(
            0u,&out,out,Q::WaitStatus::DoNotWaitForNextJob);
        Check(status==Q::JobStatus::GotNextJob);
        Check(Id(out)==i);
    }
    Check(queue.FinishJobAndGetNextJob(
        0u,&out,out,Q::WaitStatus::DoNotWaitForNextJob)==Q::JobStatus::WorkerSetFinished);
}

void TestCallbacksAndSplitRemainder() {
    bool keep_once=true;
    Q kept(&KeepOnce,nullptr,&keep_once);
    Check(kept.AddJob(Job(41),Q::JobPriority::High,0u));
    Q::JobQueueEntry out{};
    Check(kept.GetNextJob(0u,out,Q::WaitStatus::DoNotWaitForNextJob)==Q::JobStatus::GotNextJob);
    Check(Id(out)==42u);
    Check(kept.GetDynamicData().queued_by_queue[0]==1u);
    Q::JobQueueEntry next{};
    Check(kept.FinishJobAndGetNextJob(0u,&out,next,Q::WaitStatus::DoNotWaitForNextJob)==Q::JobStatus::GotNextJob);
    Check(Id(next)==42u);
    Check(kept.FinishJobAndGetNextJob(0u,&next,out,Q::WaitStatus::DoNotWaitForNextJob)==Q::JobStatus::WorkerSetFinished);

    FinishContext context{};
    Q finished(&Transform,&Finish,&context);
    Check(finished.AddJob(Job(1),Q::JobPriority::High,0u));
    Check(finished.GetNextJob(0u,out,Q::WaitStatus::DoNotWaitForNextJob,0x12345678u)==Q::JobStatus::GotNextJob);
    Check(Id(out)==101u);
    Check(finished.FinishJobAndGetNextJob(0u,&out,out,Q::WaitStatus::DoNotWaitForNextJob,0x87654321u)==Q::JobStatus::GotNextJob);
    Check(Id(out)==301u);
    Check(context.pop.callback_argument==0x87654321u && context.pop.calls==2u);
    Check(finished.FinishJobAndGetNextJob(0u,&out,out,Q::WaitStatus::DoNotWaitForNextJob)==Q::JobStatus::WorkerSetFinished);
}

void TestFinishAddAndGetNextJob() {
    PopContext callback_context{};
    Q queue(&RecordCallbackArgument,nullptr,&callback_context);
    Check(queue.AddJob(Job(500),Q::JobPriority::High,0u));
    Q::JobQueueEntry active{};
    Check(queue.GetNextJob(0u,active,Q::WaitStatus::DoNotWaitForNextJob)==Q::JobStatus::GotNextJob);
    Check(Id(active)==500u);
    Check(queue.GetDynamicData().active_jobs==1);
    auto continuation=Job(501);
    Check(queue.AddJobAndGetNextJob(1u,Q::JobPriority::High,0u,continuation,
        Q::WaitStatus::DoNotWaitForNextJob,0xCAFEBABEu)==Q::JobStatus::GotNextJob);
    // finishAddAndGetNextJob decrements the caller's active job, enqueues
    // the continuation, and forwards its original r6 callback token.
    Check(Id(continuation)==501u);
    Check(queue.GetDynamicData().active_jobs==1);
    Check(callback_context.calls==2u &&
          callback_context.callback_argument==0xCAFEBABEu);
    Q::JobQueueEntry output{};
    Check(queue.FinishJobAndGetNextJob(0u,&continuation,output,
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
    // A worker blocks while another job is active and wakes after a new job
    // is pushed into one of its eligible rings.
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
    Check(queue.FinishJobAndGetNextJob(0u,&first,worker_out,Q::WaitStatus::DoNotWaitForNextJob)==Q::JobStatus::NoJobsAvailable);
    Check(queue.FinishJobAndGetNextJob(0u,&worker_out,worker_out,Q::WaitStatus::DoNotWaitForNextJob)==Q::JobStatus::WorkerSetFinished);
}

}

int main() {
    TestAbiAndPriority();
    TestFourRingsAndWorkerRules();
    TestRingGrowthAndWrap();
    TestCallbacksAndSplitRemainder();
    TestFinishAddAndGetNextJob();
    TestWaitAndOpaqueWord();
    std::cout<<"Native USA Havok 4-queue core PASS\n";
}
