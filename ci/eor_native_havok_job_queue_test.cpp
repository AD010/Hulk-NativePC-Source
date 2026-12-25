#include "../native_port/src/eor_havok_native_job_queue.h"
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <future>
#include <iostream>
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

Q::PopResult KeepOnce(void* context,const Q::DynamicDataView&,std::uint8_t,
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
Q::PopResult Transform(void*,const Q::DynamicDataView&,std::uint8_t,
    Q::JobQueueEntry& in,Q::JobQueueEntry& out) noexcept {
    auto id=Id(in)+1u;
    std::memcpy(in.data.data()+16u,&id,4u);
    out=in;
    id=Id(out)+99u;
    std::memcpy(out.data.data()+16u,&id,4u);
    return Q::PopResult::PopQueueEntry;
}
struct FinishContext {std::uint32_t id=200;bool create=true;};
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
    const std::array<std::uint8_t,2> worker0{0u,1u};
    queue.ConfigureQueueQuery(0u,worker0);
    Check(queue.AddJob(Job(1),Q::JobPriority::High,0u));
    Check(queue.AddJob(Job(2),Q::JobPriority::Low,0u));
    Check(queue.AddJob(Job(3),Q::JobPriority::High,0u));
    Q::JobQueueEntry out{};
    Check(queue.GetNextJob(0u,out,Q::WaitStatus::DoNotWaitForNextJob)==Q::JobStatus::GotNextJob);
    Check(Id(out)==3u);
    Check(queue.FinishJobAndGetNextJob(0u,&out,out,Q::WaitStatus::DoNotWaitForNextJob)==Q::JobStatus::GotNextJob);
    Check(Id(out)==1u);
    Check(queue.FinishJobAndGetNextJob(0u,&out,out,Q::WaitStatus::DoNotWaitForNextJob)==Q::JobStatus::GotNextJob);
    Check(Id(out)==2u);
    Check(queue.FinishJobAndGetNextJob(0u,&out,out,Q::WaitStatus::DoNotWaitForNextJob)==Q::JobStatus::AllJobsFinished);
}

void TestFourIndependentQueues() {
    Q queue;
    const std::array<std::uint8_t,2> workerA{0u,1u};
    const std::array<std::uint8_t,1> workerB{2u};
    queue.ConfigureQueueQuery(0u,workerA);
    queue.ConfigureQueueQuery(1u,workerB);
    Check(queue.AddJob(Job(90),Q::JobPriority::Low,2u));
    Q::JobQueueEntry out{};
    Check(queue.GetNextJob(0u,out,Q::WaitStatus::DoNotWaitForNextJob)==
          Q::JobStatus::JobsAvailableButNotForCurrentWorker);
    Check(queue.GetNextJob(1u,out,Q::WaitStatus::DoNotWaitForNextJob)==
          Q::JobStatus::GotNextJob);
    Check(Id(out)==90u);
    Check(queue.FinishJobAndGetNextJob(1u,&out,out,Q::WaitStatus::DoNotWaitForNextJob)==
          Q::JobStatus::AllJobsFinished);
    for(std::uint8_t i=0;i<Q::kQueueCount;++i)
        Check(queue.AddJob(Job(i),Q::JobPriority::Low,i));
    const auto stats=queue.GetStatistics();
    Check(stats.total_queued==Q::kQueueCount);
    for(auto capacity:stats.capacity_by_queue)Check(capacity==128u);
}

void TestRingGrowthAndWrap() {
    Q queue;
    const std::array<std::uint8_t,1> worker{1u};
    queue.ConfigureQueueQuery(1u,worker);
    for(std::uint32_t i=0;i<120u;++i)
        Check(queue.AddJob(Job(i),Q::JobPriority::Low,1u));
    Q::JobQueueEntry out{};
    Check(queue.GetNextJob(1u,out,Q::WaitStatus::DoNotWaitForNextJob)==Q::JobStatus::GotNextJob);
    Check(Id(out)==0u);
    for(std::uint32_t i=1;i<7u;++i) {
        Check(queue.FinishJobAndGetNextJob(1u,&out,out,Q::WaitStatus::DoNotWaitForNextJob)==Q::JobStatus::GotNextJob);
        Check(Id(out)==i);
    }
    for(std::uint32_t i=120u;i<140u;++i)
        Check(queue.AddJob(Job(i),Q::JobPriority::Low,1u));
    Check(queue.GetStatistics().capacity_by_queue[1]==256u);
    for(std::uint32_t i=7;i<140u;++i) {
        const auto status=queue.FinishJobAndGetNextJob(
            3u,&out,out,Q::WaitStatus::DoNotWaitForNextJob);
        Check(status==Q::JobStatus::GotNextJob);
        Check(Id(out)==i);
    }
    Check(queue.FinishJobAndGetNextJob(
        3u,&out,out,Q::WaitStatus::DoNotWaitForNextJob)==Q::JobStatus::AllJobsFinished);
}

void TestCallbacks() {
    const std::array<std::uint8_t,1> worker{0u};
    bool keep_once=true;
    Q kept(&KeepOnce,nullptr,&keep_once);
    kept.ConfigureQueueQuery(0u,worker);
    Check(kept.AddJob(Job(41),Q::JobPriority::High,0u));
    Q::JobQueueEntry out{};
    Check(kept.GetNextJob(0u,out,Q::WaitStatus::DoNotWaitForNextJob)==Q::JobStatus::GotNextJob);
    Check(Id(out)==42u);
    Check(kept.GetDynamicData().queued_by_queue[0]==1u);
    Q::JobQueueEntry next{};
    Check(kept.FinishJobAndGetNextJob(0u,&out,next,Q::WaitStatus::DoNotWaitForNextJob)==Q::JobStatus::GotNextJob);
    Check(Id(next)==42u);
    Check(kept.FinishJobAndGetNextJob(0u,&next,out,Q::WaitStatus::DoNotWaitForNextJob)==Q::JobStatus::AllJobsFinished);

    FinishContext context{};
    Q finished(&Transform,&Finish,&context);
    const std::array<std::uint8_t,2> finish_worker{0u,1u};
    finished.ConfigureQueueQuery(0u,finish_worker);
    Check(finished.AddJob(Job(1),Q::JobPriority::High,0u));
    Check(finished.GetNextJob(0u,out,Q::WaitStatus::DoNotWaitForNextJob)==Q::JobStatus::GotNextJob);
    Check(Id(out)==101u);
    Check(finished.FinishJobAndGetNextJob(0u,&out,out,Q::WaitStatus::DoNotWaitForNextJob)==Q::JobStatus::GotNextJob);
    Check(Id(out)==201u);
    Check(finished.FinishJobAndGetNextJob(0u,&out,out,Q::WaitStatus::DoNotWaitForNextJob)==Q::JobStatus::AllJobsFinished);
}

void TestWorkerWaitAndControlWord() {
    Q queue;
    const std::array<std::uint8_t,1> worker{0u};
    queue.ConfigureQueueQuery(0u,worker);
    queue.SetControlWord(0x12345678u);
    Check(queue.GetDynamicData().control_word==0x12345678u);
    Check(queue.AddJob(Job(1),Q::JobPriority::High,0u));
    Q::JobQueueEntry first{};
    Check(queue.GetNextJob(0u,first,Q::WaitStatus::DoNotWaitForNextJob)==Q::JobStatus::GotNextJob);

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
    Check(queue.FinishJobAndGetNextJob(0u,&first,worker_out,Q::WaitStatus::DoNotWaitForNextJob)==
          Q::JobStatus::NoJobsAvailable);
    Check(queue.FinishJobAndGetNextJob(0u,&worker_out,worker_out,Q::WaitStatus::DoNotWaitForNextJob)==
          Q::JobStatus::AllJobsFinished);
}

void TestWaitPolicy() {
    Q queue;
    const std::array<std::uint8_t,1> worker{1u};
    queue.ConfigureQueueQuery(1u,worker);
    queue.SetWaitPolicy(Q::WaitPolicy::WaitIndefinitely);
    Q::JobQueueEntry output{};
    Check(queue.GetNextJob(1u,output,Q::WaitStatus::DoNotWaitForNextJob)==
          Q::JobStatus::NoJobsAvailable);
    queue.SetWaitPolicy(Q::WaitPolicy::WaitUntilAllWorkComplete);
    Check(queue.GetNextJob(1u,output,Q::WaitStatus::DoNotWaitForNextJob)==
          Q::JobStatus::AllJobsFinished);
}
}

int main() {
    TestAbiAndPriority();
    TestFourIndependentQueues();
    TestRingGrowthAndWrap();
    TestCallbacks();
    TestWorkerWaitAndControlWord();
    TestWaitPolicy();
    std::cout<<"Native USA Havok 4-queue core PASS\n";
}
