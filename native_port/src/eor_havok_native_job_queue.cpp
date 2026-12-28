#include "eor_havok_native_job_queue.h"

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
    // Exact USA ctor 0x828E7598 byte stores:
    // row 0 at +0x3C = {count=2, queues 0,1};
    // row 1 at +0x3F = {count=2, queues 1,0}.
    query_table_.rows[0]=QueueQueryRule{2u,{0u,1u}};
    query_table_.rows[1]=QueueQueryRule{2u,{1u,0u}};
}

std::uint8_t NativeHavokJobQueue::ValidateQueueIndex(std::uint8_t index) {
    if(index>=kQueueCount)throw std::invalid_argument("Havok queue index is outside 0..3");
    return index;
}

std::uint8_t NativeHavokJobQueue::ValidateWorkerSelector(std::uint8_t worker) {
    if(worker>=kWorkerSelectorCount)
        throw std::invalid_argument("USA job queue exposes exactly two worker selectors");
    return worker;
}

NativeHavokJobQueue::DynamicDataView NativeHavokJobQueue::ViewLocked() const noexcept {
    DynamicDataView view{};
    view.active_jobs=data_.header.active_jobs;
    view.threads_waiting=data_.header.threads_waiting;
    view.opaque_word=data_.header.opaque_word;
    for(std::size_t i=0;i<kQueueCount;++i)
        view.queued_by_queue[i]=data_.queues[i].Size();
    return view;
}

bool NativeHavokJobQueue::HasJobForWorkerLocked(std::uint8_t worker) const noexcept {
    const auto& rule=query_table_.rows[worker];
    for(std::size_t i=0;i<rule.count;++i)
        if(!data_.queues[rule.queue_indices[i]].Empty())return true;
    return false;
}

bool NativeHavokJobQueue::HasAnyWorkerQueuedJobLocked() const noexcept {
    // USA 0x828E77E0 checks DynamicData +0x1C (ring 0 count) and
    // +0x30 (ring 1 count) for this CPU worker set. Rings 2/3 remain
    // separate storage and do not prevent this worker set from completing.
    return !data_.queues[0].Empty() || !data_.queues[1].Empty();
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
    const auto& rule=query_table_.rows[worker];
    for(std::size_t i=0;i<rule.count;++i) {
        const std::uint8_t queue_index=rule.queue_indices[i];
        auto& queue=data_.queues[queue_index];
        if(queue.Empty())continue;

        JobQueueEntry candidate=queue.PopFront();
        output=candidate;
        PopResult result=PopResult::PopQueueEntry;
        if(pop_)result=pop_(context_,ViewLocked(),candidate,output);

        if(result==PopResult::DoNotPopQueueEntry) {
            // USA JobPop return 1 requeues its mutated r5/job_in remainder.
            // r6/job_out is the current executable chunk returned to the worker.
            queue.PushFront(candidate);
        } else if(result==PopResult::RejectQueueEntry) {
            // Host-only fail-closed extension: malformed/unmapped guest records
            // are removed and surfaced as JobInvalid; they must not increment
            // the active count or spin forever at the queue front.
            return JobStatus::JobInvalid;
        } else if(result!=PopResult::PopQueueEntry) {
            throw std::logic_error("invalid Havok pop callback result");
        }

        if(data_.header.active_jobs==(std::numeric_limits<std::int32_t>::max)())
            throw std::overflow_error("Havok active-job counter overflow");
        ++data_.header.active_jobs;
        return JobStatus::GotNextJob;
    }

    // 0x828E77E0 distinguishes "nothing for this selector right now" from
    // "the global queue and all active jobs are empty". Other worker queues
    // can contain work while this worker selector still has no matching job.
    if(!HasAnyWorkerQueuedJobLocked() && data_.header.active_jobs==0) {
        WakeWaitingWorkersLocked();
        return JobStatus::WorkerSetFinished;
    }
    return JobStatus::NoJobsAvailable;
}

NativeHavokJobQueue::JobStatus NativeHavokJobQueue::GetNextLocked(
    std::uint8_t worker,JobQueueEntry& output,WaitStatus wait,
    std::unique_lock<std::mutex>& lock) {
    for(;;) {
        const auto status=FindNextLocked(worker,output);
        if(status!=JobStatus::NoJobsAvailable ||
           wait==WaitStatus::DoNotWaitForNextJob)
            return status;

        ++data_.header.threads_waiting;
        state_changed_.wait(lock,[&]{
            return HasJobForWorkerLocked(worker) ||
                (!HasAnyWorkerQueuedJobLocked() && data_.header.active_jobs==0);
        });
        --data_.header.threads_waiting;
    }
}

NativeHavokJobQueue::JobStatus NativeHavokJobQueue::GetNextJob(
    std::uint8_t worker,JobQueueEntry& output,WaitStatus wait) {
    worker=ValidateWorkerSelector(worker);
    if(wait!=WaitStatus::WaitForNextJob && wait!=WaitStatus::DoNotWaitForNextJob)
        throw std::invalid_argument("invalid USA Havok get-next wait argument");
    std::unique_lock lock(mutex_);
    return GetNextLocked(worker,output,wait,lock);
}

NativeHavokJobQueue::JobStatus NativeHavokJobQueue::FinishJobAndGetNextJob(
    std::uint8_t worker,std::span<const std::byte> finished,JobQueueEntry& output,
    WaitStatus wait) {
    worker=ValidateWorkerSelector(worker);
    if(wait!=WaitStatus::WaitForNextJob && wait!=WaitStatus::DoNotWaitForNextJob)
        throw std::invalid_argument("invalid USA Havok finish wait argument");
    std::unique_lock lock(mutex_);
    if(!finished.empty()) {
        if(finished.size()!=kIntegrateCompletionDescriptorBytes &&
           finished.size()!=kJobEntryBytes)
            throw std::invalid_argument("Havok completion input must be a 12-byte descriptor or 128-byte task record");
        if(finish_) {
            JobQueueEntryBatch created{};
            const auto status=finish_(context_,ViewLocked(),finished,created);
            if(status==JobCreationStatus::JobCreated) {
                // Validate the complete batch before mutating any ring. A
                // malformed second descriptor must not leave the first
                // record committed to the queue.
                if(created.count==0u || created.count>kMaxFinishJobs)
                    throw std::logic_error("finish callback returned an invalid job count");
                for(std::uint32_t i=0u;i<created.count;++i) {
                    const auto& entry=created.entries[i];
                    if(entry.job_priority>static_cast<std::uint32_t>(JobPriority::Low))
                        throw std::invalid_argument("finish callback returned an invalid priority");
                    if(entry.queue_index>=kQueueCount)
                        throw std::invalid_argument("finish callback returned an invalid queue index");
                }
                // Keep callback order. CP343's tag-4 transition performs its
                // direct tag-5 push-front first; the primary tag-6/tag-7
                // completion descriptor is inserted second and therefore
                // sits ahead of the tag-5 continuation in ring 0.
                for(std::uint32_t i=0u;i<created.count;++i) {
                    const auto& entry=created.entries[i];
                    EnqueueLocked(entry.job,
                        static_cast<JobPriority>(entry.job_priority),
                        static_cast<std::uint8_t>(entry.queue_index));
                }
                WakeWaitingWorkersLocked();
            } else if(status==JobCreationStatus::NoJobCreated) {
                if(created.count!=0u)
                    throw std::logic_error("finish callback returned records with NoJobCreated");
            } else if(status==JobCreationStatus::JobRejected) {
                if(created.count!=0u)
                    throw std::logic_error("rejected Havok completion callback returned jobs");
                // Preserve the active-job count and all queue records. The
                // caller may repair/register the source-proven host mapping
                // and retry this completion; never silently discard it.
                throw std::runtime_error("Havok FinishJob callback rejected completion record");
            } else {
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
    worker=ValidateWorkerSelector(worker);
    if(wait!=WaitStatus::WaitForNextJob && wait!=WaitStatus::DoNotWaitForNextJob)
        throw std::invalid_argument("invalid USA Havok add-and-get-next wait argument");
    std::unique_lock lock(mutex_);
    // USA finishAddAndGetNextJob completes the caller's active job first,
    // then inserts the supplied continuation into the selected ring.
    if(data_.header.active_jobs<=0)
        throw std::logic_error("Havok finish-add called without an active job");
    --data_.header.active_jobs;
    EnqueueLocked(inout,priority,checked_queue_index);
    WakeWaitingWorkersLocked();
    return GetNextLocked(worker,inout,wait,lock);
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
