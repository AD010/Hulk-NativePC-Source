#pragma once

#include <array>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <span>
#include <vector>

namespace hulk::eor::havok {

// Native Win64 job-queue core reconstructed from USA PPC 0x828E77E0,
// 0x828E7B80, the 0x8253EEE0/0x828E8128 ring helpers and the
// 128-byte queue-entry copy loops. Queue index and job type are separate:
// the queue selects a worker route, while the job header selects a handler.
class NativeHavokJobQueue final {
public:
    static constexpr std::size_t kJobEntryBytes=128u;
    static constexpr std::size_t kQueueCount=4u;
    static constexpr std::size_t kWorkerSelectorCount=2u;
    static constexpr std::size_t kInitialQueueCapacity=128u;
    static constexpr std::size_t kMaxQueuesPerWorker=2u;

    struct alignas(16) JobQueueEntry {
        std::array<std::byte,kJobEntryBytes> data{};
    };
    static_assert(sizeof(JobQueueEntry)==0x80u && alignof(JobQueueEntry)==16u);

    // Havok job header crosswalk. Entries are copied by the USA queue as
    // 0x80 bytes, independent of the per-job payload size.
    struct alignas(16) JobHeader {
        std::uint8_t sub_type=0;
        std::uint8_t job_type=0;
        std::uint8_t spu_type=0;
        std::uint8_t reserved_03=0;
        std::uint16_t size=0;
        std::int16_t thread_affinity=0;
        std::array<std::byte,8> padding{};
    };
    static_assert(sizeof(JobHeader)==16u && alignof(JobHeader)==16u);
    static_assert(offsetof(JobHeader,sub_type)==0x00u);
    static_assert(offsetof(JobHeader,job_type)==0x01u);
    static_assert(offsetof(JobHeader,spu_type)==0x02u);
    static_assert(offsetof(JobHeader,size)==0x04u);
    static_assert(offsetof(JobHeader,thread_affinity)==0x06u);

    enum class JobPriority : std::uint32_t { High=0u,Low=1u };
    enum class PopResult : std::uint32_t { PopQueueEntry=0u,DoNotPopQueueEntry=1u };
    enum class JobCreationStatus : std::uint32_t { JobCreated=0u,NoJobCreated=1u };
    enum class WaitStatus : std::uint32_t { WaitForNextJob=0u,DoNotWaitForNextJob=1u };
    enum class WaitPolicy : std::uint32_t { WaitUntilAllWorkComplete=0u,WaitIndefinitely=1u };
    enum class JobStatus : std::int32_t {
        JobInvalid=-1,
        GotNextJob=0,
        NoJobsAvailable=1,
        AllJobsFinished=2,
        JobsAvailableButNotForCurrentWorker=3
    };

    // USA DynamicData starts with three 32-bit words. The ring table starts
    // at +0x0C; each ring descriptor is 0x14 bytes.
    struct DynamicDataHeader32 {
        std::int32_t active_jobs=0;
        std::uint32_t threads_waiting=0;
        std::uint32_t control_word=0;
    };
    static_assert(sizeof(DynamicDataHeader32)==0x0Cu);
    static_assert(offsetof(DynamicDataHeader32,active_jobs)==0x00u);
    static_assert(offsetof(DynamicDataHeader32,threads_waiting)==0x04u);
    static_assert(offsetof(DynamicDataHeader32,control_word)==0x08u);

    struct RingQueueDescriptor32 {
        std::uint32_t data_pointer=0;
        std::uint32_t capacity=0;
        std::uint32_t head=0;
        std::uint32_t tail=0;
        std::uint32_t elements_in_use=0;
    };
    static_assert(sizeof(RingQueueDescriptor32)==0x14u);
    static_assert(offsetof(RingQueueDescriptor32,data_pointer)==0x00u);
    static_assert(offsetof(RingQueueDescriptor32,capacity)==0x04u);
    static_assert(offsetof(RingQueueDescriptor32,head)==0x08u);
    static_assert(offsetof(RingQueueDescriptor32,tail)==0x0Cu);
    static_assert(offsetof(RingQueueDescriptor32,elements_in_use)==0x10u);

    struct DynamicDataLayout32 {
        DynamicDataHeader32 header{};
        std::array<RingQueueDescriptor32,kQueueCount> queues{};
    };
    static_assert(offsetof(DynamicDataLayout32,queues)==0x0Cu);
    static_assert(sizeof(DynamicDataLayout32)==0x5Cu);

    // Constructor 0x828E7598 writes query rows [2,0,1] and [2,1,0]
    // at the outer queue object offset +0x3C.
    struct WorkerQueryTable32 {
        std::array<QueueQueryRule,kWorkerSelectorCount> rows{};
    };
    static_assert(sizeof(WorkerQueryTable32)==6u);
    static constexpr std::size_t kWorkerQueryTableOffset=0x3Cu;

    // The finish callback fills the queue index at +0, priority at +4 and
    // the 128-byte entry at +0x10. This 0x90-byte layout is read directly
    // by the USA dispatch before front/back insertion.
    struct alignas(16) JobQueueEntryInput {
        std::uint32_t queue_index=0;
        std::uint32_t job_priority=0;
        std::array<std::byte,8> padding{};
        JobQueueEntry job{};
    };
    static_assert(offsetof(JobQueueEntryInput,queue_index)==0x00u);
    static_assert(offsetof(JobQueueEntryInput,job_priority)==0x04u);
    static_assert(offsetof(JobQueueEntryInput,job)==0x10u);
    static_assert(sizeof(JobQueueEntryInput)==0x90u);
    static_assert(alignof(JobQueueEntryInput)==16u);

    // USA query-rule row is three bytes: count, then up to two queue indices.
    // The PPC computes row = queue_object + 0x3C + selector*3.
    struct QueueQueryRule {
        std::uint8_t count=0;
        std::array<std::uint8_t,kMaxQueuesPerWorker> queue_indices{};
    };
    static_assert(sizeof(QueueQueryRule)==3u);
    static_assert(offsetof(QueueQueryRule,count)==0u);
    static_assert(offsetof(QueueQueryRule,queue_indices)==1u);

    struct DynamicDataView {
        std::int32_t active_jobs=0;
        std::uint32_t threads_waiting=0;
        std::uint32_t control_word=0;
        std::array<std::size_t,kQueueCount> queued_by_queue{};
    };
    struct Statistics {
        std::size_t total_queued=0;
        std::array<std::size_t,kQueueCount> capacity_by_queue{};
        std::size_t active_jobs=0;
        std::size_t threads_waiting=0;
    };

    using JobPopFunction=PopResult (*)(void*,const DynamicDataView&,
        std::uint8_t queue_index,JobQueueEntry& job_in,JobQueueEntry& job_out) noexcept;
    using FinishJobFunction=JobCreationStatus (*)(void*,const DynamicDataView&,
        const JobQueueEntry& finished_job,JobQueueEntryInput& created_job) noexcept;

    explicit NativeHavokJobQueue(JobPopFunction=nullptr,
        FinishJobFunction=nullptr,void* context=nullptr);
    NativeHavokJobQueue(const NativeHavokJobQueue&)=delete;
    NativeHavokJobQueue& operator=(const NativeHavokJobQueue&)=delete;
    NativeHavokJobQueue(NativeHavokJobQueue&&)=delete;
    NativeHavokJobQueue& operator=(NativeHavokJobQueue&&)=delete;

    // Install one of the two three-byte USA worker query rows.
    void ConfigureQueueQuery(std::uint8_t worker_selector,
        std::span<const std::uint8_t> queue_indices);

    [[nodiscard]] bool AddJob(const JobQueueEntry&,JobPriority,std::uint8_t queue_index);
    [[nodiscard]] JobStatus GetNextJob(std::uint8_t worker_selector,JobQueueEntry&,
        WaitStatus=WaitStatus::WaitForNextJob);
    [[nodiscard]] JobStatus FinishJobAndGetNextJob(std::uint8_t worker_selector,
        const JobQueueEntry* finished,JobQueueEntry&,
        WaitStatus=WaitStatus::WaitForNextJob);
    [[nodiscard]] JobStatus AddJobAndGetNextJob(std::uint8_t queue_index,
        JobPriority,std::uint8_t worker_selector,JobQueueEntry&,
        WaitStatus=WaitStatus::WaitForNextJob);

    void SetWaitPolicy(WaitPolicy);
    void SetControlWord(std::uint32_t);
    [[nodiscard]] DynamicDataView GetDynamicData() const;
    [[nodiscard]] Statistics GetStatistics() const;

private:
    class RingQueue final {
    public:
        RingQueue() : data_(kInitialQueueCapacity) {}
        [[nodiscard]] bool Empty() const noexcept {return count_==0u;}
        [[nodiscard]] std::size_t Size() const noexcept {return count_;}
        [[nodiscard]] std::size_t Capacity() const noexcept {return data_.size();}
        void PushBack(const JobQueueEntry&);
        void PushFront(const JobQueueEntry&);
        [[nodiscard]] JobQueueEntry PopFront();
    private:
        void Grow();
        std::vector<JobQueueEntry> data_;
        std::size_t head_=0u,tail_=0u,count_=0u;
    };

    struct DynamicData {
        DynamicDataHeader32 header{};
        std::array<RingQueue,kQueueCount> queues{};
    };

    [[nodiscard]] static std::uint8_t ValidateQueueIndex(std::uint8_t);
    [[nodiscard]] DynamicDataView ViewLocked() const noexcept;
    [[nodiscard]] bool HasJobForWorkerLocked(std::uint8_t) const noexcept;
    [[nodiscard]] bool HasAnyQueuedJobLocked() const noexcept;
    void EnqueueLocked(const JobQueueEntry&,JobPriority,std::uint8_t);
    void WakeWaitingWorkersLocked() noexcept;
    [[nodiscard]] JobStatus FindNextLocked(std::uint8_t,JobQueueEntry&);
    [[nodiscard]] JobStatus GetNextLocked(std::uint8_t,JobQueueEntry&,
        WaitStatus,std::unique_lock<std::mutex>&);

    mutable std::mutex mutex_;
    std::condition_variable state_changed_;
    DynamicData data_{};
    std::array<QueueQueryRule,kWorkerSelectorCount> query_rules_{};
    WaitPolicy wait_policy_=WaitPolicy::WaitUntilAllWorkComplete;
    JobPopFunction pop_=nullptr;
    FinishJobFunction finish_=nullptr;
    void* context_=nullptr;
};

} // namespace hulk::eor::havok
