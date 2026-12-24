#include "eor_havok_native_job_queue.h"
#include <limits>
#include <stdexcept>
namespace hulk::eor::havok {
void NativeHavokJobQueue::RingQueue::Grow() {
    const auto old=data_.size();
    std::size_t next=kInitialQueueCapacity;
    if(old) {
        if(old>(std::numeric_limits<std::size_t>::max)()/2u)
            throw std::length_error("Havok job queue capacity overflow");
        next=old*2u;
    }
    std::vector<JobQueueEntry> replacement(next);
    for(std::size_t i=0;i<count_;++i) replacement[i]=data_[(head_+i)%old];
    data_.swap(replacement);head_=0u;tail_=count_;
}
void NativeHavokJobQueue::RingQueue::PushBack(const JobQueueEntry& e) {
    if(count_>=data_.size()) Grow();
    if(tail_==data_.size()) tail_=0u;
    data_[tail_++]=e;++count_;
}
void NativeHavokJobQueue::RingQueue::PushFront(const JobQueueEntry& e) {
    if(count_>=data_.size()) Grow();
    if(head_==0u) head_=data_.size();
    data_[--head_]=e;++count_;
}
NativeHavokJobQueue::JobQueueEntry NativeHavokJobQueue::RingQueue::PopFront() {
    if(!count_) throw std::logic_error("empty Havok job queue");
    auto e=data_[head_];if(++head_==data_.size())head_=0u;--count_;return e;
}
NativeHavokJobQueue::NativeHavokJobQueue(JobPopFunction p,FinishJobFunction f,void* c) noexcept
    :pop_(p),finish_(f),context_(c){}
std::size_t NativeHavokJobQueue::QueueIndex(JobType t) {
    const auto i=static_cast<std::uint32_t>(t);
    if(i>=kQueueCount) throw std::invalid_argument("invalid Havok job type");
    return static_cast<std::size_t>(i);
}
std::size_t NativeHavokJobQueue::ThreadIndex(ThreadType t) {
    const auto i=static_cast<std::uint32_t>(t);
    if(i>=kTypeOrder.size()) throw std::invalid_argument("invalid Havok thread type");
    return static_cast<std::size_t>(i);
}
NativeHavokJobQueue::DynamicDataView NativeHavokJobQueue::ViewLocked() const noexcept {
    DynamicDataView v{};v.active_jobs=data_.active_jobs;
    v.cpu_threads_waiting=data_.cpu_waiters;v.spu_threads_waiting=data_.spu_waiters;
    for(std::size_t i=0;i<kQueueCount;++i)v.queued_by_type[i]=data_.queues[i].Size();
    return v;
}
bool NativeHavokJobQueue::HasCpuJobLocked(ThreadType t) const noexcept {
    const auto i=static_cast<std::size_t>(t);if(i>=kTypeOrder.size())return false;
    for(auto type:kTypeOrder[i])if(!data_.queues[static_cast<std::size_t>(type)].Empty())return true;
    return false;
}
bool NativeHavokJobQueue::HasSpuJobLocked() const noexcept {
    return !data_.queues[2].Empty()||!data_.queues[3].Empty();
}
void NativeHavokJobQueue::EnqueueLocked(const JobQueueEntry& j,JobPriority p,JobType t) {
    auto& q=data_.queues[QueueIndex(t)];
    switch(p) {
      // hkJobQueue::JobPriority selects the end of the underlying hkQueue:
      // high priority is inserted at the front, low priority at the back.
      case JobPriority::High:q.PushFront(j);break;
      case JobPriority::Low:q.PushBack(j);break;
      default:throw std::invalid_argument("invalid Havok job priority");
    }
}
void NativeHavokJobQueue::WakeOneLocked() noexcept {
    if(data_.cpu_waiters>0)state_changed_.notify_one();
}
bool NativeHavokJobQueue::AddJob(const JobQueueEntry& j,JobPriority p,JobType t) {
    (void)QueueIndex(t);
    std::lock_guard lock(mutex_);
    EnqueueLocked(j,p,t);WakeOneLocked();
    if(t==JobType::Spu||t==JobType::SpuCollisionDetection)state_changed_.notify_all();
    return true;
}
NativeHavokJobQueue::JobStatus NativeHavokJobQueue::FindNextLocked(ThreadType thread,JobQueueEntry& output) {
    for(auto type:kTypeOrder[ThreadIndex(thread)]) {
        auto& q=data_.queues[QueueIndex(type)];
        if(q.Empty())continue;
        auto candidate=q.PopFront();
        PopResult result=PopResult::PopQueueEntry;
        if(pop_)result=pop_(context_,ViewLocked(),candidate,output);else output=candidate;
        if(result==PopResult::DoNotPopQueueEntry)q.PushFront(candidate);
        else if(result!=PopResult::PopQueueEntry)throw std::logic_error("invalid Havok pop result");
        if(data_.active_jobs==(std::numeric_limits<std::int32_t>::max)())
            throw std::overflow_error("Havok active jobs overflow");
        ++data_.active_jobs;return JobStatus::GotNextJob;
    }
    if(HasSpuJobLocked())return JobStatus::JobsAvailableButNotForCurrentWorker;
    return data_.active_jobs==0?JobStatus::AllJobsFinished:JobStatus::NoJobsAvailable;
}
NativeHavokJobQueue::JobStatus NativeHavokJobQueue::GetNextLocked(
    ThreadType thread,JobQueueEntry& output,WaitStatus wait,std::unique_lock<std::mutex>& lock) {
    for(;;) {
        const auto status=FindNextLocked(thread,output);
        if(status!=JobStatus::NoJobsAvailable||wait==WaitStatus::DoNotWaitForNextJob)return status;
        ++data_.cpu_waiters;
        state_changed_.wait(lock,[&]{return HasCpuJobLocked(thread)||HasSpuJobLocked()||data_.active_jobs==0;});
        --data_.cpu_waiters;
    }
}
NativeHavokJobQueue::JobStatus NativeHavokJobQueue::GetNextJob(ThreadType t,JobQueueEntry& out,WaitStatus w) {
    (void)ThreadIndex(t);std::unique_lock lock(mutex_);return GetNextLocked(t,out,w,lock);
}
NativeHavokJobQueue::JobStatus NativeHavokJobQueue::FinishJobAndGetNextJob(
    ThreadType t,const JobQueueEntry* finished,JobQueueEntry& out,WaitStatus w) {
    (void)ThreadIndex(t);std::unique_lock lock(mutex_);
    if(finished) {
        if(data_.active_jobs<=0)throw std::logic_error("Havok active job completion underflow");
        if(finish_) {
            JobQueueEntryInput created{};
            const auto s=finish_(context_,ViewLocked(),*finished,created);
            if(s==JobCreationStatus::JobCreated) {
                EnqueueLocked(created.job,
                    static_cast<JobPriority>(created.job_priority.value()),
                    static_cast<JobType>(created.job_thread_type.value()));WakeOneLocked();
            } else if(s!=JobCreationStatus::NoJobCreated)throw std::logic_error("invalid Havok finish result");
        }
        --data_.active_jobs;if(data_.active_jobs==0)state_changed_.notify_all();
    }
    return GetNextLocked(t,out,w,lock);
}
NativeHavokJobQueue::JobStatus NativeHavokJobQueue::AddJobAndGetNextJob(
    JobType jt,JobPriority p,ThreadType tt,JobQueueEntry& inout,WaitStatus w) {
    (void)QueueIndex(jt);(void)ThreadIndex(tt);std::unique_lock lock(mutex_);
    EnqueueLocked(inout,p,jt);WakeOneLocked();return GetNextLocked(tt,inout,w,lock);
}
NativeHavokJobQueue::DynamicDataView NativeHavokJobQueue::GetDynamicData() const {
    std::lock_guard lock(mutex_);return ViewLocked();
}
NativeHavokJobQueue::Statistics NativeHavokJobQueue::GetStatistics() const {
    std::lock_guard lock(mutex_);Statistics s{};
    s.active_jobs=static_cast<std::size_t>(data_.active_jobs);
    s.cpu_threads_waiting=static_cast<std::size_t>(data_.cpu_waiters);
    s.spu_threads_waiting=static_cast<std::size_t>(data_.spu_waiters);
    for(std::size_t i=0;i<kQueueCount;++i) {
        s.total_queued+=data_.queues[i].Size();s.capacity_by_type[i]=data_.queues[i].Capacity();
    }
    return s;
}
} // namespace hulk::eor::havok
