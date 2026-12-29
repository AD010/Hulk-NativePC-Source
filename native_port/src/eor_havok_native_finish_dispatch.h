#pragma once

#include "eor_havok_native_job_queue.h"

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <map>
#include <mutex>
#include <span>

namespace hulk::eor::havok {

// Explicit mapping from recovered 32-bit USA addresses to host-owned byte
// regions. This is a data bridge only: addresses are never cast to pointers.
// The owner must keep each registered byte span alive and at a stable address
// until it is unregistered or the address space is destroyed.
class NativeHavokCompletionAddressSpace final {
public:
    void Register(std::uint32_t usa_address,std::span<std::byte> host_bytes);
    void Unregister(std::uint32_t usa_address);
    std::size_t RegionCount() const noexcept;

private:
    friend class NativeHavokFinishDispatcher;
    friend class NativeHavokJobPopSelector7;
    friend class NativeHavokJobPopSelector1;
    friend class NativeHavokJobPopSelector0;
    friend class NativeHavokJobPopSimpleSelectors;
    friend class NativeHavokJobPopSelector12Fallback;
    friend class NativeHavokBuildAccumulatorsJob;
    friend class NativeHavokWorkerTaskContextBuilder;
    friend class NativeHavokSolverExportJob;
    [[nodiscard]] std::span<std::byte> ResolveLocked(
        std::uint32_t usa_address,std::size_t byte_count) noexcept;

    mutable std::mutex mutex_;
    std::map<std::uint32_t,std::span<std::byte>> regions_;
};

enum class NativeHavokFinishDispatchError : std::uint8_t {
    None,
    InvalidRecord,
    UnsupportedTag,
    NullStateAddress,
    UnmappedStateAddress
};

// USA FinishJobFunc tags 1..13 are translated into a source-verified native
// state machine. All guest pointers are resolved through explicit caller-owned
// host mappings. This dispatcher handles completion records only; it does not
// claim that the surrounding Havok worker pool, task bodies, hkpWorld or solver
// have been ported.
class NativeHavokFinishDispatcher final {
public:
    explicit NativeHavokFinishDispatcher(
        NativeHavokCompletionAddressSpace& address_space) noexcept
        :address_space_(address_space) {}

    [[nodiscard]] static NativeHavokJobQueue::JobCreationStatus QueueCallback(
        void* context,const NativeHavokJobQueue::DynamicDataView&,
        std::span<const std::byte> completion_input,
        NativeHavokJobQueue::JobQueueEntryBatch& created_jobs) noexcept;

    [[nodiscard]] NativeHavokJobQueue::JobCreationStatus Process(
        std::span<const std::byte> completion_input,
        NativeHavokJobQueue::JobQueueEntryBatch& created_jobs) noexcept;

    [[nodiscard]] NativeHavokFinishDispatchError LastError() const noexcept {
        return last_error_.load(std::memory_order_relaxed);
    }

private:
    NativeHavokCompletionAddressSpace& address_space_;
    std::atomic<NativeHavokFinishDispatchError> last_error_{
        NativeHavokFinishDispatchError::None};
};

} // namespace hulk::eor::havok
