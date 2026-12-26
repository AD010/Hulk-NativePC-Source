#include "eor_havok_native_finish_dispatch.h"

#include <iterator>
#include <limits>
#include <stdexcept>

namespace hulk::eor::havok {
namespace {

std::uint16_t ReadBe16(std::span<const std::byte> bytes,std::size_t offset) noexcept {
    return static_cast<std::uint16_t>(
        (std::uint16_t(std::to_integer<std::uint8_t>(bytes[offset]))<<8u) |
        std::uint16_t(std::to_integer<std::uint8_t>(bytes[offset+1u])));
}

std::uint32_t ReadBe32(std::span<const std::byte> bytes,std::size_t offset) noexcept {
    return (std::uint32_t(std::to_integer<std::uint8_t>(bytes[offset]))<<24u) |
        (std::uint32_t(std::to_integer<std::uint8_t>(bytes[offset+1u]))<<16u) |
        (std::uint32_t(std::to_integer<std::uint8_t>(bytes[offset+2u]))<<8u) |
        std::uint32_t(std::to_integer<std::uint8_t>(bytes[offset+3u]));
}

void WriteBe32(std::span<std::byte> bytes,std::uint32_t value) noexcept {
    bytes[0]=std::byte((value>>24u)&0xffu);
    bytes[1]=std::byte((value>>16u)&0xffu);
    bytes[2]=std::byte((value>>8u)&0xffu);
    bytes[3]=std::byte(value&0xffu);
}

} // namespace

void NativeHavokCompletionAddressSpace::Register(
    std::uint32_t address,std::span<std::byte> bytes) {
    if(!address || bytes.empty())
        throw std::invalid_argument("Havok completion mapping needs a nonzero USA address and nonempty storage");
    const std::uint64_t end=std::uint64_t(address)+bytes.size();
    if(end>(std::uint64_t(std::numeric_limits<std::uint32_t>::max())+1u))
        throw std::invalid_argument("Havok completion mapping wraps the 32-bit USA address space");

    std::lock_guard lock(mutex_);
    const auto next=regions_.lower_bound(address);
    if(next!=regions_.end() && std::uint64_t(next->first)<end)
        throw std::invalid_argument("Havok completion mapping overlaps the next registered region");
    if(next!=regions_.begin()) {
        const auto previous=std::prev(next);
        const std::uint64_t previous_end=
            std::uint64_t(previous->first)+previous->second.size();
        if(previous_end>address)
            throw std::invalid_argument("Havok completion mapping overlaps a registered region");
    }
    if(!regions_.emplace(address,bytes).second)
        throw std::invalid_argument("Havok completion USA address is already registered");
}

void NativeHavokCompletionAddressSpace::Unregister(std::uint32_t address) {
    std::lock_guard lock(mutex_);
    if(regions_.erase(address)==0u)
        throw std::out_of_range("Havok completion USA address is not registered");
}

std::size_t NativeHavokCompletionAddressSpace::RegionCount() const noexcept {
    std::lock_guard lock(mutex_);
    return regions_.size();
}

std::span<std::byte> NativeHavokCompletionAddressSpace::ResolveLocked(
    std::uint32_t address,std::size_t byte_count) noexcept {
    if(!address || byte_count==0u)return {};
    const auto next=regions_.upper_bound(address);
    if(next==regions_.begin())return {};
    const auto region=std::prev(next);
    const std::uint64_t offset=std::uint64_t(address)-region->first;
    if(offset>region->second.size() ||
       byte_count>region->second.size()-static_cast<std::size_t>(offset))
        return {};
    return region->second.subspan(static_cast<std::size_t>(offset),byte_count);
}

NativeHavokJobQueue::JobCreationStatus
NativeHavokFinishDispatcher::QueueCallback(
    void* context,const NativeHavokJobQueue::DynamicDataView&,
    std::span<const std::byte> input,
    NativeHavokJobQueue::JobQueueEntryBatch& created) noexcept {
    if(!context) {
        created={};
        return NativeHavokJobQueue::JobCreationStatus::JobRejected;
    }
    return static_cast<NativeHavokFinishDispatcher*>(context)->Process(input,created);
}

NativeHavokJobQueue::JobCreationStatus NativeHavokFinishDispatcher::Process(
    std::span<const std::byte> input,
    NativeHavokJobQueue::JobQueueEntryBatch& created) noexcept {
    using Status=NativeHavokJobQueue::JobCreationStatus;
    created={};
    last_error_.store(NativeHavokFinishDispatchError::None,std::memory_order_relaxed);

    if(input.size()<2u) {
        last_error_.store(NativeHavokFinishDispatchError::InvalidRecord,
                          std::memory_order_relaxed);
        return Status::JobRejected;
    }

    const std::uint16_t tag=ReadBe16(input,0u);
    if(tag==12u) {
        // CP356 tag 12 is the common r3=1 return path and has no state writes.
        return Status::NoJobCreated;
    }
    if(tag!=5u) {
        last_error_.store(NativeHavokFinishDispatchError::UnsupportedTag,
                          std::memory_order_relaxed);
        return Status::JobRejected;
    }
    if(input.size()<12u) {
        last_error_.store(NativeHavokFinishDispatchError::InvalidRecord,
                          std::memory_order_relaxed);
        return Status::JobRejected;
    }

    // CP356: tag 5 loads the state-object address from record+0x08 and
    // subtracts the default amount 1 from the pointed BE32 field at +0x04.
    // Validate the complete mapped field before changing any bytes.
    const std::uint32_t state_address=ReadBe32(input,8u);
    if(!state_address ||
       state_address>(std::numeric_limits<std::uint32_t>::max)()-4u) {
        last_error_.store(NativeHavokFinishDispatchError::NullStateAddress,
                          std::memory_order_relaxed);
        return Status::JobRejected;
    }

    try {
        std::lock_guard lock(address_space_.mutex_);
        auto counter=address_space_.ResolveLocked(state_address+4u,4u);
        if(counter.size()!=4u) {
            last_error_.store(NativeHavokFinishDispatchError::UnmappedStateAddress,
                              std::memory_order_relaxed);
            return Status::JobRejected;
        }
        const std::uint32_t current=ReadBe32(counter,0u);
        WriteBe32(counter,current-1u); // PPC dword arithmetic wraps modulo 2^32.
        return Status::NoJobCreated;
    } catch(...) {
        last_error_.store(NativeHavokFinishDispatchError::UnmappedStateAddress,
                          std::memory_order_relaxed);
        return Status::JobRejected;
    }
}

} // namespace hulk::eor::havok
