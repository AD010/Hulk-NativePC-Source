#include "eor_havok_native_job_queue.h"

#include <algorithm>
#include <limits>
#include <stdexcept>

namespace hulk::eor::havok {

void NativeHavokJobQueue::RingQueue::Grow() {
    const std::size_t old_capacity=data_.size();
    if(old_capacity>(std::numeric_limits<std::size_t>::max)()/2u)
        throw std::length_error("Havok ring capacity overflow");
    const std::size_t next=old_capacity ? old_capacity*2u : 8u;
    std::vector<JobQueueEntry> replacement(next);
    for(std::size_t i=0;i<count_;++i)
        replacement[i]=data_[(head_+i)%old_capacity];
    data_.swap(replacement);
    head_=0u;
    tail_=count_;
}

void NativeHavokJobQueue::RingQueue::PushBack(const JobQueueEntry& job) {
    if(count_>=data_.size())Grow();
    if(tail_==data_.size())tail_=0u;
    data_[tail_++]=job;
    ++count_;
}

void NativeHavokJobQueue::RingQueue::PushFront(const JobQueueEntry& job) {
    if(count_>=data_.size())Grow();
    if(head_==0u)head_=data_.size();
    data_[--head_]=job;
    ++count_;
}

NativeHavokJobQueue::JobQueueEntry NativeHavokJobQueue::RingQueue::PopFront() {
    if(!count_)throw std::logic_error("empty Havok ring queue");
    JobQueueEntry result=data_[head_];
    if(++head_==data_.size())head_=0u;
    --count_;
    return result;
}

NativeHavokJobQueue::NativeHavokJobQueue(
    JobPopFunction pop,FinishJobFunction finish,void* context)
    :pop_(pop),finish_(finish),context_(context) {
    // USA constructor 0x828E7598 writes two three-byte rules at +0x3C:
    // selector 0 -> [queue 0, queue 1], selector 1 -> [queue 1, queue 0].
    query_rules_[0].count=2u;
    query_rules_[0].queue_indices={0u,1u};
    query_rules_[1].count=2u;
    query_rules_[1].queue_indices={1u,0u};
}

std::uint8_t NativeHavokJobQueue::ValidateQueueIndex(std::uint8_t index) {
    if(index>=kQueueCount)throw std::invalid_argument("Havok queue index is outside 0..3");
    return index;
}

void NativeHavokJobQueue::ConfigureQueueQuery(
    std::uint8_t worker_selector,std::span<const std::uint8_t> queue_indices) {
    if(worker_selector>=kWorkerSelectorCount)
        throw std::invalid_argument("USA has exactly two worker query selectors");
    if(queue_indices.size()>kMaxQueuesPerWorker)
        throw std::invalid_argument("USA queue-query rows contain at most two queue indices");
    QueueQueryRule rule{};
    rule.count=static_cast<std::uint8_t>(queue_indices.size());
    for(std::size_t i=0;i<queue_indices.size();++i)
        rule.queue_indices[i]=ValidateQueueIndex(queue_indices[i]);
    {
        std::lock_guard lock(mutex_);
        query_rules_[worker_selector]=rule;
    }
    WakeWaitingWorkersLocked();
}

NativeHavokJobQueue::DynamicDataView NativeHavokJobQueue::ViewLocked() const noexcept {
    DynamicDataView view{};
    view.active_jobs=data_.header.active_jobs;
    view.threads_waiting=data_.header.threads_waiting;
    view.control_word=data_.header.control_word;
    for(std::size_t i=0;i<kQueueCount;++i)
        view.queued_by_queue[i]=data_.queues[i].Size();
    return view;
}

bool NativeHavokJobQueue::HasJobForWorkerLocked(std::uint8_t worker) const noexcept {
    const auto& rule=query_rules_[worker];
    for(std::size_t i=0;i<rule.count;++i)
        if(!data_.queues[rule.queue_indices[i]].Empty())return true;
    return false;
}

bool NativeHavokJobQueue::HasAnyQueuedJobLocked() const noexcept {
    for(const auto& queue:data_.queues)
        if(!queue.Empty())return true;
    return false;
}

void NativeHavokJobQueue::EnqueueLocked(
    const JobQueueEntry& job,JobPriority priority,std::uint8_t queue_index) {
    auto& queue=data_.queues[ValidateQueueIndex(queue_index)];
    switch(priority) {
      case JobPriority::High:queue.PushFront(job);break;
      case JobPriority::Low:queue.PushBack(job);break;
      default:throw std::invalid_argument("invalid USA Havok job priority");
    }
}

void NativeHavokJobQueue::WakeWaitingWorkersLocked() noexcept {
    state_changed_.notify_all();
}

bool NativeHavokJobQueue::AddJob(
    const JobQueueEntry& job,JobPriority priority,std::uint8_t queue_index) {
    const auto checked_queue_index=ValidateQueueIndex(queue_index);
    {
        std::lock_guard lock(mutex_);
        EnqueueLocked(job,priority,checked_queue_index);
        WakeWaitingWorkersLocked();
    }
    return true;
}

NativeHavokJobQueue::JobStatus NativeHavokJobQueue::FindNextLocked(
    std::uint8_t worker,JobQueueEntry& output) {
    const auto& rule=query_rules_[worker];
    for(std::size_t i=0;i<rule.count;++i) {
        const std::uint8_t queue_index=rule.queue_indices[i];
        auto& queue=data_.queues[queue_index];
        if(queue.Empty())continue;

        JobQueueEntry candidate=queue.PopFront();
        output=candidate;
        PopResult result=PopResult::PopQueueEntry;
        if(pop_)result=pop_(context_,ViewLocked(),queue_index,candidate,output);

        if(result==PopResult::DoNotPopQueueEntry) {
            queue.PushFront(candidate);
            // The USA checks the queue again when the callback retains an
            // entry; another worker may be waiting for this same queue.
            WakeWaitingWorkersLocked();
        } else if(result!=PopResult::PopQueueEntry) {
            throw std::logic_error("invalid Havok pop callback result");
        }

        if(data_.header.active_jobs==(std::numeric_limits<std::int32_t>::max)())
            throw std::overflow_error("Havok active-job counter overflow");
        ++data_.header.active_jobs;
        return JobStatus::GotNextJob;
    }

    if(HasAnyQueuedJobLocked())
        return JobStatus::JobsAvailableButNotForCurrentWorker;
    if(data_.header.active_jobs==0 &&
       wait_policy_==WaitPolicy::WaitUntilAllWorkComplete)
        return JobStatus::AllJobsFinished;
    return JobStatus::NoJobsAvailable;
}

NativeHavokJobQueue::JobStatus NativeHavokJobQueue::GetNextLocked(
    std::uint8_t worker,JobQueueEntry& output,WaitStatus wait,
    std::unique_lock<std::mutex>& lock) {
    for(;;) {
        const auto status=FindNextLocked(worker,output);
        if(status==JobStatus::GotNextJob ||
           status==JobStatus::AllJobsFinished ||
           wait==WaitStatus::DoNotWaitForNextJob)
            return status;

        ++data_.header.threads_waiting;
        state_changed_.wait(lock,[&]{
            return HasJobForWorkerLocked(worker) ||
                (!HasAnyQueuedJobLocked() && data_.header.active_jobs==0 &&
                 wait_policy_==WaitPolicy::WaitUntilAllWorkComplete);
        });
        --data_.header.threads_waiting;
    }
}

NativeHavokJobQueue::JobStatus NativeHavokJobQueue::GetNextJob(
    std::uint8_t worker,JobQueueEntry& output,WaitStatus wait) {
    std::unique_lock lock(mutex_);
    return GetNextLocked(worker,output,wait,lock);
}

NativeHavokJobQueue::JobStatus NativeHavokJobQueue::FinishJobAndGetNextJob(
    std::uint8_t worker,const JobQueueEntry* finished,JobQueueEntry& output,
    WaitStatus wait) {
    std::unique_lock lock(mutex_);
    if(finished) {
        if(finish_) {
            JobQueueEntryInput created{};
            const auto status=finish_(context_,ViewLocked(),*finished,created);
            if(status==JobCreationStatus::JobCreated) {
                if(created.job_priority>static_cast<std::uint32_t>(JobPriority::Low))
                    throw std::invalid_argument("finish callback returned an invalid priority");
                if(created.queue_index>=kQueueCount)
                    throw std::invalid_argument("finish callback returned an invalid queue index");
                EnqueueLocked(created.job,
                    static_cast<JobPriority>(created.job_priority),
                    static_cast<std::uint8_t>(created.queue_index));
                WakeWaitingWorkersLocked();
            } else if(status!=JobCreationStatus::NoJobCreated) {
                throw std::logic_error("invalid Havok finish callback result");
            }
        }
        if(data_.header.active_jobs<=0)
            throw std::logic_error("Havok active-job completion underflow");
        --data_.header.active_jobs;
        if(data_.header.active_jobs==0)WakeWaitingWorkersLocked();
    }
    return GetNextLocked(worker,output,wait,lock);
}

NativeHavokJobQueue::JobStatus NativeHavokJobQueue::AddJobAndGetNextJob(
    std::uint8_t queue_index,JobPriority priority,std::uint8_t worker,
    JobQueueEntry& inout,WaitStatus wait) {
    const auto checked_queue_index=ValidateQueueIndex(queue_index);
    std::unique_lock lock(mutex_);
    EnqueueLocked(inout,priority,checked_queue_index);
    WakeWaitingWorkersLocked();
    return GetNextLocked(worker,inout,wait,lock);
}

void NativeHavokJobQueue::SetWaitPolicy(WaitPolicy policy) {
    if(policy!=WaitPolicy::WaitUntilAllWorkComplete &&
       policy!=WaitPolicy::WaitIndefinitely)
        throw std::invalid_argument("invalid USA Havok wait policy");
    std::lock_guard lock(mutex_);
    wait_policy_=policy;
    WakeWaitingWorkersLocked();
}

void NativeHavokJobQueue::SetControlWord(std::uint32_t value) {
    std::lock_guard lock(mutex_);
    data_.header.control_word=value;
}

NativeHavokJobQueue::DynamicDataView NativeHavokJobQueue::GetDynamicData() const {
    std::lock_guard lock(mutex_);
    return ViewLocked();
}

NativeHavokJobQueue::Statistics NativeHavokJobQueue::GetStatistics() const {
    std::lock_guard lock(mutex_);
    Statistics statistics{};
    statistics.active_jobs=static_cast<std::size_t>(data_.header.active_jobs);
    statistics.threads_waiting=data_.header.threads_waiting;
    for(std::size_t i=0;i<kQueueCount;++i) {
        statistics.total_queued+=data_.queues[i].Size();
        statistics.capacity_by_queue[i]=data_.queues[i].Capacity();
    }
    return statistics;
}

} // namespace hulk::eor::havok
