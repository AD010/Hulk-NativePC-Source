#pragma once
#include <array>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <vector>
namespace hulk::eor::havok {
class NativeHavokJobQueue final {
public:
    static constexpr std::size_t kJobEntryBytes=128u,kQueueCount=4u,kInitialQueueCapacity=128u;
    struct alignas(16) JobQueueEntry { std::array<std::byte,kJobEntryBytes> data{}; };
    static_assert(sizeof(JobQueueEntry)==kJobEntryBytes && alignof(JobQueueEntry)==16u);
    enum class JobType:std::uint32_t { Cpu=0u,CpuBroadphase=1u,Spu=2u,SpuCollisionDetection=3u };
    enum class ThreadType:std::uint32_t { Cpu=0u,CpuBroadphase=1u };
    enum class JobPriority:std::uint32_t { High=0u,Low=1u };
    enum class PopResult:std::uint32_t { PopQueueEntry=0u,DoNotPopQueueEntry=1u };
    enum class JobCreationStatus:std::uint32_t { JobCreated=0u,NoJobCreated=1u };
    enum class WaitStatus:std::uint32_t { WaitForNextJob=0u,DoNotWaitForNextJob=1u };
    enum class JobStatus:std::uint32_t { GotNextJob=0u,NoJobsAvailable=1u,JobsAvailableButNotForCurrentWorker=2u,AllJobsFinished=3u };
    struct DynamicDataView {
        std::int32_t active_jobs=0,cpu_threads_waiting=0,spu_threads_waiting=0;
        std::array<std::size_t,kQueueCount> queued_by_type{};
    };
    // Xbox 360 builds define HK_PLATFORM_HAS_SPU: each hkPadSpu<u32>
    // therefore occupies one 16-byte slot even when the native host has no SPU.
    struct alignas(16) PaddedU32 {
        std::uint32_t storage=0u;
        std::array<std::byte,12u> padding{};
        constexpr PaddedU32& operator=(std::uint32_t value) noexcept {
            storage=value;return *this;
        }
        [[nodiscard]] constexpr std::uint32_t value() const noexcept {
            return storage;
        }
        [[nodiscard]] constexpr operator std::uint32_t() const noexcept {
            return storage;
        }
    };
    static_assert(sizeof(PaddedU32)==16u && alignof(PaddedU32)==16u);
    struct JobQueueEntryInput {
        PaddedU32 job_thread_type{};
        PaddedU32 job_priority{};
        JobQueueEntry job{};
    };
    static_assert(offsetof(JobQueueEntryInput,job_thread_type)==0u);
    static_assert(offsetof(JobQueueEntryInput,job_priority)==16u);
    static_assert(offsetof(JobQueueEntryInput,job)==32u);
    static_assert(sizeof(JobQueueEntryInput)==160u && alignof(JobQueueEntryInput)==16u);
    // Native callback adapters, deliberately separate from the original PPC ABI.
    using JobPopFunction=PopResult (*)(void*,const DynamicDataView&,JobQueueEntry&,JobQueueEntry&) noexcept;
    using FinishJobFunction=JobCreationStatus (*)(void*,const DynamicDataView&,const JobQueueEntry&,JobQueueEntryInput&) noexcept;
    struct Statistics {
        std::size_t total_queued=0u;
        std::array<std::size_t,kQueueCount> capacity_by_type{};
        std::size_t active_jobs=0u,cpu_threads_waiting=0u,spu_threads_waiting=0u;
    };
    explicit NativeHavokJobQueue(JobPopFunction=nullptr,FinishJobFunction=nullptr,void* context=nullptr);
    NativeHavokJobQueue(const NativeHavokJobQueue&)=delete;
    NativeHavokJobQueue& operator=(const NativeHavokJobQueue&)=delete;
    NativeHavokJobQueue(NativeHavokJobQueue&&)=delete;
    NativeHavokJobQueue& operator=(NativeHavokJobQueue&&)=delete;
    [[nodiscard]] bool AddJob(const JobQueueEntry&,JobPriority,JobType);
    [[nodiscard]] JobStatus GetNextJob(ThreadType,JobQueueEntry&,WaitStatus=WaitStatus::WaitForNextJob);
    [[nodiscard]] JobStatus FinishJobAndGetNextJob(ThreadType,const JobQueueEntry*,JobQueueEntry&,WaitStatus=WaitStatus::WaitForNextJob);
    [[nodiscard]] JobStatus AddJobAndGetNextJob(JobType,JobPriority,ThreadType,JobQueueEntry&,WaitStatus=WaitStatus::WaitForNextJob);
    [[nodiscard]] DynamicDataView GetDynamicData() const;
    [[nodiscard]] Statistics GetStatistics() const;
private:
    class RingQueue final {
    public:
        RingQueue() : data_(kInitialQueueCapacity) {}
        [[nodiscard]] bool Empty() const noexcept{return count_==0u;}
        [[nodiscard]] std::size_t Size() const noexcept{return count_;}
        [[nodiscard]] std::size_t Capacity() const noexcept{return data_.size();}
        void PushBack(const JobQueueEntry&);
        void PushFront(const JobQueueEntry&);
        [[nodiscard]] JobQueueEntry PopFront();
    private:
        void Grow();
        std::vector<JobQueueEntry> data_;
        std::size_t head_=0u,tail_=0u,count_=0u;
    };
    struct DynamicData {
        std::int32_t active_jobs=0,cpu_waiters=0,spu_waiters=0;
        std::array<RingQueue,kQueueCount> queues{};
    };
    static constexpr std::array<std::array<JobType,2u>,2u> kTypeOrder{{
        {JobType::Cpu,JobType::CpuBroadphase},
        {JobType::CpuBroadphase,JobType::Cpu}
    }};
    [[nodiscard]] static std::size_t QueueIndex(JobType);
    [[nodiscard]] static std::size_t ThreadIndex(ThreadType);
    [[nodiscard]] DynamicDataView ViewLocked() const noexcept;
    [[nodiscard]] bool HasCpuJobLocked(ThreadType) const noexcept;
    [[nodiscard]] bool HasSpuJobLocked() const noexcept;
    void EnqueueLocked(const JobQueueEntry&,JobPriority,JobType);
    void WakeOneLocked() noexcept;
    [[nodiscard]] JobStatus FindNextLocked(ThreadType,JobQueueEntry&);
    [[nodiscard]] JobStatus GetNextLocked(ThreadType,JobQueueEntry&,WaitStatus,std::unique_lock<std::mutex>&);
    mutable std::mutex mutex_;
    std::condition_variable state_changed_;
    DynamicData data_{};
    JobPopFunction pop_=nullptr;
    FinishJobFunction finish_=nullptr;
    void* context_=nullptr;
};
} // namespace hulk::eor::havok
