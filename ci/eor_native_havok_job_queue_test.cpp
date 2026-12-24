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
void CheckImpl(bool ok,const char* expression,int line){
    if(!ok){
        std::cerr<<"Native Havok CPU job queue regression failed at line "
                 <<line<<": "<<expression<<"\n";
        std::abort();
    }
}
#define Check(expression) CheckImpl((expression),#expression,__LINE__)
Q::JobQueueEntry Job(std::uint32_t id){Q::JobQueueEntry e{};std::memcpy(e.data.data(),&id,4);return e;}
std::uint32_t Id(const Q::JobQueueEntry& e){std::uint32_t x=0;std::memcpy(&x,e.data.data(),4);return x;}
Q::PopResult Keep(void*,const Q::DynamicDataView&,Q::JobQueueEntry& in,Q::JobQueueEntry& out) noexcept {
    auto id=Id(in)+1;std::memcpy(in.data.data(),&id,4);out=in;return Q::PopResult::DoNotPopQueueEntry;
}
Q::PopResult Transform(void*,const Q::DynamicDataView&,Q::JobQueueEntry& in,Q::JobQueueEntry& out) noexcept {
    auto id=Id(in)+1;
    std::memcpy(in.data.data(),&id,4);
    out=in;
    id=Id(out)+99;
    std::memcpy(out.data.data(),&id,4);
    return Q::PopResult::PopQueueEntry;
}
struct FinishContext{std::uint32_t id=200;bool create=true;};
Q::JobCreationStatus Finish(void* p,const Q::DynamicDataView&,const Q::JobQueueEntry&,Q::JobQueueEntryInput& out) noexcept {
    auto& c=*static_cast<FinishContext*>(p);if(!c.create)return Q::JobCreationStatus::NoJobCreated;
    c.create=false;out.job_thread_type=static_cast<std::uint32_t>(Q::JobType::CpuBroadphase);
    out.job_priority=static_cast<std::uint32_t>(Q::JobPriority::Low);out.job=Job(++c.id);
    Check(out.job_thread_type.value()==static_cast<std::uint32_t>(Q::JobType::CpuBroadphase));
    Check(out.job_priority.value()==static_cast<std::uint32_t>(Q::JobPriority::Low));
    return Q::JobCreationStatus::JobCreated;
}
static_assert(sizeof(Q::JobQueueEntryInput)==160u);
static_assert(offsetof(Q::JobQueueEntryInput,job_thread_type)==0u);
static_assert(offsetof(Q::JobQueueEntryInput,job_priority)==16u);
static_assert(offsetof(Q::JobQueueEntryInput,job)==32u);

void TestPriorityAndRules() {
    Q q;Check(q.AddJob(Job(1),Q::JobPriority::High,Q::JobType::Cpu));
    Check(q.AddJob(Job(2),Q::JobPriority::Low,Q::JobType::Cpu));
    Check(q.AddJob(Job(3),Q::JobPriority::High,Q::JobType::Cpu));
    Q::JobQueueEntry out{};
    Check(q.GetNextJob(Q::ThreadType::Cpu,out,Q::WaitStatus::DoNotWaitForNextJob)==Q::JobStatus::GotNextJob&&Id(out)==3);
    Check(q.GetNextJob(Q::ThreadType::Cpu,out,Q::WaitStatus::DoNotWaitForNextJob)==Q::JobStatus::GotNextJob&&Id(out)==1);
    Check(q.GetNextJob(Q::ThreadType::Cpu,out,Q::WaitStatus::DoNotWaitForNextJob)==Q::JobStatus::GotNextJob&&Id(out)==2);
    Q q2;Check(q2.AddJob(Job(10),Q::JobPriority::High,Q::JobType::CpuBroadphase));
    Check(q2.AddJob(Job(20),Q::JobPriority::High,Q::JobType::Cpu));
    Check(q2.GetNextJob(Q::ThreadType::Cpu,out,Q::WaitStatus::DoNotWaitForNextJob)==Q::JobStatus::GotNextJob&&Id(out)==20);
    Check(q2.GetNextJob(Q::ThreadType::CpuBroadphase,out,Q::WaitStatus::DoNotWaitForNextJob)==Q::JobStatus::GotNextJob&&Id(out)==10);
}
void TestRingGrowth() {
    Q q;Q::JobQueueEntry out{};
    const auto initial=q.GetStatistics();
    for(const auto capacity:initial.capacity_by_type)Check(capacity==128u);
    // Wrap the original 128-entry ring, then force the exact 128->256 growth.
    for(std::uint32_t i=0;i<120;i++)
        Check(q.AddJob(Job(i),Q::JobPriority::Low,Q::JobType::Cpu));
    for(std::uint32_t i=0;i<7;i++){
        Check(q.GetNextJob(Q::ThreadType::Cpu,out,Q::WaitStatus::DoNotWaitForNextJob)==Q::JobStatus::GotNextJob);
        Check(Id(out)==i);
    }
    for(std::uint32_t i=120;i<140;i++)
        Check(q.AddJob(Job(i),Q::JobPriority::Low,Q::JobType::Cpu));
    Check(q.GetStatistics().capacity_by_type[0]==256u);
    for(std::uint32_t i=7;i<140;i++){
        Check(q.GetNextJob(Q::ThreadType::Cpu,out,Q::WaitStatus::DoNotWaitForNextJob)==Q::JobStatus::GotNextJob);
        Check(Id(out)==i);
    }
}
void TestCallbacks() {
    Q q(&Keep);Check(q.AddJob(Job(41),Q::JobPriority::High,Q::JobType::Cpu));
    Q::JobQueueEntry out{};Check(q.GetNextJob(Q::ThreadType::Cpu,out,Q::WaitStatus::DoNotWaitForNextJob)==Q::JobStatus::GotNextJob);
    auto v=q.GetDynamicData();Check(Id(out)==42&&v.queued_by_type[0]==1&&v.active_jobs==1);
    Q::JobQueueEntry requeued{};
    Check(q.GetNextJob(Q::ThreadType::Cpu,requeued,Q::WaitStatus::DoNotWaitForNextJob)==Q::JobStatus::GotNextJob);
    Check(Id(requeued)==43);
    FinishContext context{};Q q2(&Transform,&Finish,&context);
    Check(q2.AddJob(Job(1),Q::JobPriority::High,Q::JobType::Cpu));
    Check(q2.GetNextJob(Q::ThreadType::Cpu,out,Q::WaitStatus::DoNotWaitForNextJob)==Q::JobStatus::GotNextJob&&Id(out)==101);
    const auto finished=Job(1);
    Check(q2.FinishJobAndGetNextJob(Q::ThreadType::CpuBroadphase,&finished,out,Q::WaitStatus::DoNotWaitForNextJob)==Q::JobStatus::GotNextJob);
    Check(Id(out)==301&&q2.GetDynamicData().active_jobs==1);
}
void TestWaitAndCompound() {
    Q q;Q::JobQueueEntry first{},out{};
    Check(q.AddJob(Job(1),Q::JobPriority::High,Q::JobType::Cpu));
    Check(q.GetNextJob(Q::ThreadType::Cpu,first,Q::WaitStatus::DoNotWaitForNextJob)==Q::JobStatus::GotNextJob);
    std::promise<void> ready;Q::JobQueueEntry worker_out{};Q::JobStatus worker_status=Q::JobStatus::NoJobsAvailable;
    std::thread worker([&]{worker_status=q.GetNextJob(Q::ThreadType::Cpu,worker_out);ready.set_value();});
    for(unsigned i=0;i<1000&&q.GetDynamicData().cpu_threads_waiting==0;i++)std::this_thread::sleep_for(1ms);
    Check(q.GetDynamicData().cpu_threads_waiting==1);
    Check(q.AddJob(Job(2),Q::JobPriority::High,Q::JobType::Cpu));
    Check(ready.get_future().wait_for(2s)==std::future_status::ready);worker.join();
    Check(worker_status==Q::JobStatus::GotNextJob&&Id(worker_out)==2);
    Check(q.FinishJobAndGetNextJob(Q::ThreadType::Cpu,&first,out,Q::WaitStatus::DoNotWaitForNextJob)==Q::JobStatus::NoJobsAvailable);
    Check(q.FinishJobAndGetNextJob(Q::ThreadType::Cpu,&worker_out,out,Q::WaitStatus::DoNotWaitForNextJob)==Q::JobStatus::AllJobsFinished);
    Q q2;auto inout=Job(7);
    Check(q2.AddJobAndGetNextJob(Q::JobType::Cpu,Q::JobPriority::High,Q::ThreadType::Cpu,inout,Q::WaitStatus::DoNotWaitForNextJob)==Q::JobStatus::GotNextJob);
    Check(Id(inout)==7&&q2.GetDynamicData().active_jobs==1);
}
}
int main(){TestPriorityAndRules();TestRingGrowth();TestCallbacks();TestWaitAndCompound();
    std::cout<<"Native Havok CPU job queue PASS\n";
}
