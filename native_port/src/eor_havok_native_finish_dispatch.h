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

// Legacy host-side FinishJobFunc candidate, currently quarantined by CP398.
// CP398 proved that the CP335/340/341/342/343 and dependent FinishJob byte
// hashes were produced by reading the decrypted raw PE at VA-ImageBase instead
// of resolving the owning section's PointerToRawData. Therefore the tag map,
// callback ABI and state transitions below are NOT source-verified and must not
// be wired into the production game path. Existing tests validate this host
// candidate's internal behavior only; they do not prove USA binary equivalence.
// Re-admit only after a fresh section-correct caller/ABI/dataflow audit.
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
