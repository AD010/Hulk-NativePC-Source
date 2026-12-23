#include "eor_havok_native_thread_memory.h"

#include <algorithm>
#include <array>
#include <exception>
#include <limits>
#include <new>
#include <utility>

namespace hulk::eor::havok {
namespace {
constexpr std::array<std::size_t, NativeHavokThreadMemory::kCacheRowCount>
    kRowBlockBytes{{0u, 8u, 16u, 32u, 48u, 64u, 96u, 128u, 160u,
                    192u, 256u, 320u, 512u, 1024u, 2048u, 4096u, 8192u}};
constexpr std::array<std::size_t, 12> kSmallRowMaximum{{
    8u, 16u, 32u, 48u, 64u, 96u, 128u, 160u, 192u, 256u, 320u, 512u}};
constexpr std::array<std::size_t, 8> kLargeRowByBucket{{
    13u, 14u, 15u, 15u, 16u, 16u, 16u, 16u}};

bool IsPowerOfTwo(std::size_t value) noexcept {
    return value != 0u && (value & (value - 1u)) == 0u;
}

bool AddWouldOverflow(std::size_t left, std::size_t right) noexcept {
    return left > (std::numeric_limits<std::size_t>::max)() - right;
}
} // namespace

thread_local NativeHavokThreadMemory*
    NativeHavokThreadMemory::current_thread_memory_ = nullptr;

NativeHavokThreadMemory::NativeHavokThreadMemory(
    NativeHavokBackend& backend, std::uint32_t max_cached_blocks_per_row)
    : backend_(backend),
      owner_thread_(std::this_thread::get_id()),
      max_cached_blocks_per_row_(max_cached_blocks_per_row) {
    // hkThreadMemory clamps this constructor value to an unsigned 16-bit row limit.
    max_cached_blocks_per_row_ = (std::min)(max_cached_blocks_per_row_, 0xFFFFu);
}

NativeHavokThreadMemory::~NativeHavokThreadMemory() {
    // A bound thread owner must be destroyed on the thread whose TLS slot it
    // occupies; silently leaving a dangling thread_local pointer is unsafe.
    if (!OnOwnerThread()) {
        std::terminate();
    }
    if (installed_ && current_thread_memory_ == this) {
        (void)UninstallCurrentThread();
    }
    // Even if a provider free failed during teardown, never leave a dangling
    // thread_local pointer to an object whose lifetime is ending.
    if (current_thread_memory_ == this) {
        current_thread_memory_ = nullptr;
    }
    installed_ = false;

    // Outstanding aligned allocations are still client-owned. The owner is
    // being destroyed, so return their raw blocks directly to the shared
    // backend rather than leaving them in a cache that is about to disappear.
    for (const auto& [user_pointer, allocation] : aligned_allocations_) {
        (void)user_pointer;
        (void)backend_.Free(allocation.raw_memory, allocation.raw_bytes);
    }
    aligned_allocations_.clear();

    // Normally UninstallCurrentThread() has already emptied these lists.
    // Direct backend release is the final no-throw safety path at destruction.
    for (std::size_t row = 1u; row <= kActiveCacheRows; ++row) {
        auto& free_list = free_lists_[row];
        while (!free_list.empty()) {
            void* memory = free_list.back();
            if (!backend_.Free(memory, kRowBlockBytes[row])) {
                break;
            }
            free_list.pop_back();
        }
    }
}

bool NativeHavokThreadMemory::OnOwnerThread() const noexcept {
    return owner_thread_ == std::this_thread::get_id();
}

bool NativeHavokThreadMemory::InstallCurrentThread() noexcept {
    if (!OnOwnerThread() ||
        (current_thread_memory_ != nullptr &&
         current_thread_memory_ != this)) {
        return false;
    }
    current_thread_memory_ = this;
    installed_ = true;
    return true;
}

bool NativeHavokThreadMemory::UninstallCurrentThread() noexcept {
    if (!OnOwnerThread() || !installed_ || current_thread_memory_ != this) {
        return false;
    }
    // The USA worker teardown releases every row before clearing its owner.
    if (!ReleaseCachedMemory()) {
        return false;
    }
    current_thread_memory_ = nullptr;
    installed_ = false;
    return true;
}

NativeHavokThreadMemory* NativeHavokThreadMemory::Current() noexcept {
    return current_thread_memory_;
}

void* NativeHavokThreadMemory::AllocateCurrentThread(
    std::size_t bytes, std::uint32_t memory_class) noexcept {
    return current_thread_memory_
        ? current_thread_memory_->AllocateChunk(bytes, memory_class)
        : nullptr;
}

bool NativeHavokThreadMemory::DeallocateCurrentThread(
    void* memory, std::size_t bytes,
    std::uint32_t memory_class) noexcept {
    return current_thread_memory_
        ? current_thread_memory_->DeallocateChunk(memory, bytes, memory_class)
        : false;
}

std::size_t NativeHavokThreadMemory::RowForBytes(
    std::size_t bytes) noexcept {
    if (bytes == 0u) {
        return 0u; // The recovered row zero is initialized but unused.
    }
    for (std::size_t index = 0; index < kSmallRowMaximum.size(); ++index) {
        if (bytes <= kSmallRowMaximum[index]) {
            return index + 1u;
        }
    }
    if (bytes <= kDirectAllocationThreshold) {
        const std::size_t bucket = (bytes - 1u) >> 10u;
        return bucket < kLargeRowByBucket.size()
            ? kLargeRowByBucket[bucket] : kCacheRowCount;
    }
    return kCacheRowCount;
}

void* NativeHavokThreadMemory::AllocateChunk(
    std::size_t bytes, std::uint32_t memory_class) noexcept {
    (void)memory_class; // NativeHavokBackend currently has no memory-class ABI.
    if (!OnOwnerThread() || bytes == 0u) {
        return nullptr;
    }

    const std::size_t row = RowForBytes(bytes);
    if (row == 0u) {
        return nullptr;
    }
    if (row >= kCacheRowCount) {
        ++statistics_.direct_allocations;
        return backend_.Allocate(bytes);
    }

    auto& free_list = free_lists_[row];
    if (!free_list.empty()) {
        void* memory = free_list.back();
        free_list.pop_back();
        ++statistics_.cache_hits;
        return memory;
    }

    const std::size_t row_bytes = kRowBlockBytes[row];
    const std::size_t batch_count = (std::min)(
        static_cast<std::size_t>(max_cached_blocks_per_row_),
        kRefillBatchSize);
    if (batch_count == 0u) {
        ++statistics_.direct_allocations;
        return backend_.Allocate(row_bytes);
    }

    std::array<void*, kRefillBatchSize> blocks{};
    try {
        free_list.reserve(free_list.size() + batch_count - 1u);
    } catch (...) {
        return nullptr;
    }
    if (!backend_.AllocateBatch(
            row_bytes, std::span<void*>(blocks.data(), batch_count))) {
        return nullptr;
    }

    // out[0] is returned to the caller; out[1..n-1] are pushed in order,
    // making the last batch element the next LIFO cache hit.
    for (std::size_t index = 1u; index < batch_count; ++index) {
        free_list.push_back(blocks[index]);
    }
    ++statistics_.refill_batches;
    return blocks[0];
}

bool NativeHavokThreadMemory::FlushRow(
    std::size_t row, std::size_t count) noexcept {
    if (row == 0u || row >= kCacheRowCount) {
        return false;
    }
    auto& free_list = free_lists_[row];
    if (count > free_list.size()) {
        return false;
    }
    const std::size_t row_bytes = kRowBlockBytes[row];
    std::size_t remaining = count;
    while (remaining != 0u) {
        const std::size_t batch_count =
            (std::min)(remaining, kRefillBatchSize);
        std::array<void*, kRefillBatchSize> batch{};
        for (std::size_t index = 0; index < batch_count; ++index) {
            batch[index] = free_list[free_list.size() - 1u - index];
        }
        const std::size_t released = backend_.FreeBatch(
            std::span<void*>(batch.data(), batch_count), row_bytes);
        for (std::size_t index = 0; index < released; ++index) {
            free_list.pop_back();
            ++statistics_.released_blocks;
        }
        if (released != batch_count) {
            return false;
        }
        ++statistics_.flush_batches;
        remaining -= released;
    }
    return true;
}

bool NativeHavokThreadMemory::DeallocateChunk(
    void* memory, std::size_t bytes, std::uint32_t memory_class) noexcept {
    (void)memory_class; // Retained in the API; provider memory classes are not ported yet.
    if (!memory) {
        return true;
    }
    if (!OnOwnerThread() || bytes == 0u) {
        return false;
    }

    const std::size_t row = RowForBytes(bytes);
    if (row == 0u) {
        return false;
    }
    if (row >= kCacheRowCount) {
        ++statistics_.direct_allocations;
        return backend_.Free(memory, bytes);
    }

    const std::size_t row_bytes = kRowBlockBytes[row];
    if (max_cached_blocks_per_row_ == 0u) {
        ++statistics_.direct_allocations;
        return backend_.Free(memory, row_bytes);
    }

    auto& free_list = free_lists_[row];
    if (free_list.size() >= max_cached_blocks_per_row_) {
        const std::size_t half_limit =
            (static_cast<std::size_t>(max_cached_blocks_per_row_) + 1u) / 2u;
        const std::size_t available_to_flush =
            free_list.size() > half_limit
                ? free_list.size() - half_limit : 0u;
        const std::size_t flush_count = (std::min)(
            available_to_flush, kRefillBatchSize);
        if (flush_count == 0u) {
            // The retail title uses 16. For smaller custom limits, keep the
            // cache bounded rather than growing beyond the source limit.
            ++statistics_.direct_allocations;
            return backend_.Free(memory, row_bytes);
        }
        if (!FlushRow(row, flush_count)) {
            return false;
        }
    }

    try {
        free_list.push_back(memory);
        return true;
    } catch (...) {
        ++statistics_.direct_allocations;
        return backend_.Free(memory, row_bytes);
    }
}

bool NativeHavokThreadMemory::ReleaseCachedMemory() noexcept {
    if (!OnOwnerThread()) {
        return false;
    }
    for (std::size_t row = kActiveCacheRows; row > 0u; --row) {
        if (!FlushRow(row, free_lists_[row].size())) {
            return false;
        }
    }
    return true;
}

void* NativeHavokThreadMemory::AllocateAligned(
    std::size_t bytes, std::size_t alignment,
    std::uint32_t memory_class) noexcept {
    if (!OnOwnerThread() || bytes == 0u || alignment < 16u ||
        !IsPowerOfTwo(alignment) ||
        AddWouldOverflow(bytes, alignment) ||
        AddWouldOverflow(bytes + alignment, sizeof(AlignedHeader))) {
        return nullptr;
    }

    const std::size_t payload_plus_alignment = bytes + alignment;
    if (payload_plus_alignment >
        (std::numeric_limits<std::uint32_t>::max)()) {
        return nullptr;
    }
    const std::size_t raw_bytes = payload_plus_alignment + sizeof(AlignedHeader);
    void* raw_memory = AllocateChunk(raw_bytes, memory_class);
    if (!raw_memory) {
        return nullptr;
    }

    const auto raw_address = reinterpret_cast<std::uintptr_t>(raw_memory);
    constexpr auto address_max =
        (std::numeric_limits<std::uintptr_t>::max)();
    if (raw_address > address_max - sizeof(AlignedHeader) ||
        raw_address + sizeof(AlignedHeader) > address_max - (alignment - 1u)) {
        (void)DeallocateChunk(raw_memory, raw_bytes, memory_class);
        return nullptr;
    }
    const auto user_address =
        (raw_address + sizeof(AlignedHeader) + alignment - 1u) &
        ~(static_cast<std::uintptr_t>(alignment) - 1u);
    const auto header_address = user_address - sizeof(AlignedHeader);
    const std::uintptr_t offset = header_address - raw_address;
    if (offset > (std::numeric_limits<std::uint32_t>::max)()) {
        (void)DeallocateChunk(raw_memory, raw_bytes, memory_class);
        return nullptr;
    }

    auto* header = reinterpret_cast<AlignedHeader*>(header_address);
    header->magic = kAlignedHeaderMagic;
    header->payload_plus_alignment =
        static_cast<std::uint32_t>(payload_plus_alignment);
    header->memory_class = memory_class;
    header->raw_to_header_offset = static_cast<std::uint32_t>(offset);

    void* user_memory = reinterpret_cast<void*>(user_address);
    try {
        const auto [it, inserted] = aligned_allocations_.emplace(
            user_memory,
            AlignedAllocation{
                raw_memory, raw_bytes, memory_class,
                static_cast<std::uint32_t>(payload_plus_alignment),
                static_cast<std::uint32_t>(offset)});
        (void)it;
        if (!inserted) {
            header->magic = kAlignedHeaderDead;
            (void)DeallocateChunk(raw_memory, raw_bytes, memory_class);
            return nullptr;
        }
    } catch (...) {
        header->magic = kAlignedHeaderDead;
        (void)DeallocateChunk(raw_memory, raw_bytes, memory_class);
        return nullptr;
    }
    return user_memory;
}

bool NativeHavokThreadMemory::DeallocateAligned(
    void* aligned_memory) noexcept {
    if (!OnOwnerThread() || !aligned_memory) {
        return false;
    }
    const auto found = aligned_allocations_.find(aligned_memory);
    if (found == aligned_allocations_.end()) {
        return false;
    }

    const AlignedAllocation allocation = found->second;
    const auto user_address =
        reinterpret_cast<std::uintptr_t>(aligned_memory);
    if (user_address < sizeof(AlignedHeader)) {
        return false;
    }
    auto* header = reinterpret_cast<AlignedHeader*>(
        user_address - sizeof(AlignedHeader));
    if (header->magic != kAlignedHeaderMagic ||
        header->payload_plus_alignment != allocation.payload_plus_alignment ||
        header->memory_class != allocation.memory_class ||
        header->raw_to_header_offset != allocation.raw_to_header_offset) {
        return false;
    }

    const auto header_address =
        reinterpret_cast<std::uintptr_t>(header);
    const auto raw_address =
        reinterpret_cast<std::uintptr_t>(allocation.raw_memory);
    if (header_address < raw_address ||
        header_address - raw_address != allocation.raw_to_header_offset ||
        static_cast<std::size_t>(header->payload_plus_alignment) +
                sizeof(AlignedHeader) != allocation.raw_bytes) {
        return false;
    }

    header->magic = kAlignedHeaderDead;
    if (!DeallocateChunk(allocation.raw_memory, allocation.raw_bytes,
                         allocation.memory_class)) {
        header->magic = kAlignedHeaderMagic;
        return false;
    }
    aligned_allocations_.erase(found);
    return true;
}

NativeHavokThreadMemory::Statistics
NativeHavokThreadMemory::GetStatistics() const noexcept {
    Statistics result = statistics_;
    result.cached_blocks = 0u;
    for (std::size_t row = 1u; row <= kActiveCacheRows; ++row) {
        result.cached_by_row[row] = free_lists_[row].size();
        result.cached_blocks += free_lists_[row].size();
    }
    return result;
}

} // namespace hulk::eor::havok
