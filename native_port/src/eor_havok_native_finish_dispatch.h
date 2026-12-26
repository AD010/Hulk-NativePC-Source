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

// Source-proven subset of USA FinishJobFunc CP356. It implements tags
// 1/2/3/5/7/12/13 using explicit host-owned mappings for the referenced
// 32-bit USA data regions. Tag 13's independent +0x28 continuation pointer
// can emit tag 14. Tags 4/6/8/9/10/11 still fail closed because their complete
// callback-register, linked-list or batch field effects are not mapped here.
// This class never casts a USA address to a native pointer.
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
