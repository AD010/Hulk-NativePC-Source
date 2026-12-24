#include "eor_havok_native_thread_memory.h"

#include <algorithm>
#include <array>
#include <cstring>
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
    if (!OnOwnerThread()) {
        std::terminate();
    }
    if (installed_ && current_thread_memory_ == this) {
        (void)UninstallCurrentThread();
    }
    // A TLS reference can remain only when teardown failed. Remove this
    // object's slot before C++ storage disappears; never clear a newer owner.
    if (current_thread_memory_ == this) {
        current_thread_memory_ = nullptr;
        if (source_reference_count_ != 0u) {
            --source_reference_count_;
        }
    }
    installed_ = false;

    // C++ owns the host object's storage. Drop its initial source-equivalent
    // reference separately from the TLS reference above. A final source owner
    // destructor drains the cache; backend allocation ownership is then
    // released by the host destructor below, not by a guest allocator call.
    if (source_reference_count_ == 1u && !source_finalized_) {
        (void)ReleaseCachedMemory();
    }
    if (source_reference_count_ != 0u) {
        --source_reference_count_;
    }
    if (source_reference_count_ != 0u) {
        std::terminate(); // an untracked native owner still references this object
    }
    source_finalized_ = true;

    // Release any still-owned overflow segments through the same thread
    // allocator path used at the source callsites. DeallocateChunk preserves
    // the row-size mapping; a raw backend Free with the requested byte count
    // would be wrong for cached rows whose physical block is larger.
    for (auto it = stack_segments_.rbegin(); it != stack_segments_.rend(); ++it) {
        (void)DeallocateChunk(it->raw_memory, it->allocation_bytes,
                              it->memory_class);
    }
    stack_segments_.clear();

    for (const auto& [user_pointer, allocation] : stack_area_allocations_) {
        (void)user_pointer;
        (void)DeallocateChunk(allocation.raw_memory,
                              allocation.requested_bytes + 16u,
                              allocation.memory_class);
    }
    stack_area_allocations_.clear();

    for (const auto& [user_pointer, allocation] : aligned_allocations_) {
        (void)user_pointer;
        (void)DeallocateChunk(allocation.raw_memory, allocation.raw_bytes,
                              allocation.memory_class);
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
    if (!OnOwnerThread() || source_finalized_ ||
        source_reference_count_ == 0u ||
        source_reference_count_ == (std::numeric_limits<std::uint32_t>::max)()) {
        return false;
    }

    NativeHavokThreadMemory* const previous = current_thread_memory_;
    if (previous == this) {
        // USA increments the incoming reference and then decrements the same
        // previous owner. The net reference count is unchanged.
        return installed_;
    }
    if (previous &&
        (!previous->OnOwnerThread() || !previous->installed_ ||
         previous->source_finalized_ || previous->source_reference_count_ == 0u)) {
        return false;
    }

    // USA 0x824DAE48 increments the incoming +0x14 before releasing the old
    // owner. Keep that order and roll back the incoming count if finalization
    // of a zero-reference old owner cannot drain its host cache.
    ++source_reference_count_;
    if (previous) {
        if (previous->source_reference_count_ == 1u) {
            // The USA vslot +0x10 destructor starts by calling +0x0C to drain
            // rows 16..1. Its object storage remains owned by C++ here.
            if (previous->attached_stack_area_ != nullptr ||
                !previous->stack_area_allocations_.empty() ||
                !previous->stack_segments_.empty() ||
                !previous->aligned_allocations_.empty() ||
                !previous->ReleaseCachedMemory()) {
                --source_reference_count_;
                return false;
            }
        }
        --previous->source_reference_count_;
        previous->installed_ = false;
        if (previous->source_reference_count_ == 0u) {
            previous->source_finalized_ = true;
        }
    }

    current_thread_memory_ = this;
    installed_ = true;
    return true;
}

bool NativeHavokThreadMemory::UninstallCurrentThread() noexcept {
    if (!OnOwnerThread() || !installed_ || current_thread_memory_ != this ||
        source_finalized_ || source_reference_count_ == 0u ||
        attached_stack_area_ != nullptr || !stack_area_allocations_.empty() ||
        !stack_segments_.empty()) {
        return false;
    }

    // Wrapper 0x828F42E0 calls vslot +0x0C before 0x824DAE48(0).
    if (!ReleaseCachedMemory()) {
        return false;
    }
    const std::uint32_t next_references = source_reference_count_ - 1u;
    // If the TLS owner was the last source reference, vslot +0x10 runs and
    // drains the same rows once more before the underlying object is released.
    if (next_references == 0u && !ReleaseCachedMemory()) {
        return false;
    }

    current_thread_memory_ = nullptr;
    installed_ = false;
    source_reference_count_ = next_references;
    source_finalized_ = next_references == 0u;
    return true;
}

NativeHavokThreadMemory* NativeHavokThreadMemory::Current() noexcept {
    return current_thread_memory_;
}

bool NativeHavokThreadMemory::SetErrorReporter(
    ErrorReporter reporter, void* context) noexcept {
    if (!OnOwnerThread() || !installed_) {
        return false;
    }
    error_reporter_ = reporter;
    error_reporter_context_ = context;
    return true;
}

void NativeHavokThreadMemory::ReportMissingRootStackArea() noexcept {
    if (!error_reporter_) {
        return;
    }
    static constexpr char kDescription[] =
        "The system needs to use a local stack for simulation.\n"
        "You need to call hkThreadMemory::setStackArea() to set up a buffer "
        "for this stack. Failure to do this results in lots of heap "
        "allocations which can lead to large slowdowns.";
    static constexpr char kSourceFile[] = ".\\Memory\\hkThreadMemory.cpp";
    (void)error_reporter_(error_reporter_context_, kSourceMessageError,
        kMissingRootStackAreaErrorId, kDescription, kSourceFile, 301);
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
    if (!OnOwnerThread() || bytes == 0u) {
        return nullptr;
    }

    const std::size_t row = RowForBytes(bytes);
    if (row == 0u) {
        return nullptr;
    }
    if (row >= kCacheRowCount) {
        // USA hkMemory::allocateChunk receives the caller's memory class
        // only on this >8192-byte direct-provider route. Cache refill uses
        // allocateChunkBatch and deliberately has no class argument.
        ++statistics_.direct_allocations;
        return backend_.Allocate(bytes, memory_class);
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
        // Pair the provider's deallocateChunk(ptr,size,class) with the exact
        // memory class recorded by the matching direct allocation.
        ++statistics_.direct_allocations;
        return backend_.Free(memory, bytes, memory_class);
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
        if (available_to_flush == 0u) {
            // The retail title uses 16. For smaller custom limits, keep the
            // cache bounded rather than growing beyond the source limit.
            ++statistics_.direct_allocations;
            return backend_.Free(memory, row_bytes);
        }
        // The source 0x824DB2E8 drains enough entries to reach half capacity,
        // not merely one four-block provider batch. FlushRow owns the provider
        // batching and emits calls of at most kRefillBatchSize. With the retail
        // limit 16, this is eight blocks in two batches of four, then the new
        // block is inserted as the ninth cached entry.
        if (!FlushRow(row, available_to_flush)) {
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

void* NativeHavokThreadMemory::AllocateStackArea(
    std::size_t bytes, std::uint32_t memory_class) noexcept {
    if (!OnOwnerThread() || !installed_ || bytes == 0u ||
        bytes > (std::numeric_limits<std::uint32_t>::max)() ||
        AddWouldOverflow(bytes, 16u)) {
        return nullptr;
    }
    const std::size_t raw_bytes = bytes + 16u;
    void* raw_memory = AllocateChunk(raw_bytes, memory_class);
    if (!raw_memory) {
        return nullptr;
    }
    const auto raw_address = reinterpret_cast<std::uintptr_t>(raw_memory);
    if ((raw_address & 15u) != 0u ||
        raw_address > (std::numeric_limits<std::uintptr_t>::max)() - 16u) {
        (void)DeallocateChunk(raw_memory, raw_bytes, memory_class);
        return nullptr;
    }

    // USA 0x824DB638 writes exactly these first three words at raw+0.
    // The fourth word in the 16-byte prefix is not initialized by that body.
    const std::array<std::uint32_t, 3> header{{
        kAlignedHeaderMagic, static_cast<std::uint32_t>(bytes), memory_class}};
    std::memcpy(raw_memory, header.data(), sizeof(header));
    void* user_memory = reinterpret_cast<void*>(raw_address + 16u);
    try {
        const auto [it, inserted] = stack_area_allocations_.emplace(
            user_memory, StackAreaAllocation{raw_memory, bytes, memory_class});
        (void)it;
        if (!inserted) {
            auto* magic = static_cast<std::uint32_t*>(raw_memory);
            *magic = kAlignedHeaderDead;
            (void)DeallocateChunk(raw_memory, raw_bytes, memory_class);
            return nullptr;
        }
    } catch (...) {
        auto* magic = static_cast<std::uint32_t*>(raw_memory);
        *magic = kAlignedHeaderDead;
        (void)DeallocateChunk(raw_memory, raw_bytes, memory_class);
        return nullptr;
    }
    return user_memory;
}

bool NativeHavokThreadMemory::DeallocateStackArea(void* stack_memory) noexcept {
    if (!OnOwnerThread() || !installed_ || !stack_memory ||
        stack_memory == attached_stack_area_ || !stack_segments_.empty()) {
        return false;
    }
    const auto found = stack_area_allocations_.find(stack_memory);
    if (found == stack_area_allocations_.end()) {
        return false;
    }
    const StackAreaAllocation allocation = found->second;
    const auto user_address = reinterpret_cast<std::uintptr_t>(stack_memory);
    if (user_address < 16u ||
        reinterpret_cast<std::uintptr_t>(allocation.raw_memory) !=
            user_address - 16u) {
        return false;
    }
    std::array<std::uint32_t, 3> header{};
    std::memcpy(header.data(), allocation.raw_memory, sizeof(header));
    if (header[0] != kAlignedHeaderMagic ||
        header[1] != allocation.requested_bytes ||
        header[2] != allocation.memory_class) {
        return false;
    }

    auto* magic = static_cast<std::uint32_t*>(allocation.raw_memory);
    *magic = kAlignedHeaderDead;
    if (!DeallocateChunk(allocation.raw_memory,
                         allocation.requested_bytes + 16u,
                         allocation.memory_class)) {
        *magic = kAlignedHeaderMagic;
        return false;
    }
    stack_area_allocations_.erase(found);
    return true;
}

bool NativeHavokThreadMemory::SetStackArea(
    void* stack_memory, std::size_t bytes) noexcept {
    if (!OnOwnerThread() || !installed_ || !stack_segments_.empty()) {
        return false;
    }
    constexpr auto kSentinel = static_cast<std::uintptr_t>(-1);
    if (!stack_memory) {
        if (bytes != 0u) {
            return false;
        }
        stack_area_.current = 0u;
        stack_area_.base = kSentinel;
        stack_area_.end = 0u;
        stack_area_.size_bytes = 0u;
        attached_stack_area_ = nullptr;
        stack_extent_valid_ = false;
        // The source routine does not write +0x24 when the stack is cleared.
        return true;
    }
    if (bytes == 0u ||
        bytes > (std::numeric_limits<std::uint32_t>::max)()) {
        return false;
    }

    const auto start = reinterpret_cast<std::uintptr_t>(stack_memory);
    const auto maximum = (std::numeric_limits<std::uintptr_t>::max)();
    const std::uintptr_t remainder = start & 15u;
    if (start > maximum - 16u ||
        bytes > maximum - start - 16u) {
        return false;
    }
    // Literal source arithmetic from USA 0x824DAE00. The normal worker
    // path is 16-byte aligned; the non-aligned branch is retained as well.
    const std::uintptr_t current =
        (start - remainder) + (remainder ? 16u : 0u);
    if (remainder > current || bytes > maximum - (current - remainder)) {
        return false;
    }
    const std::uintptr_t end = current - remainder + bytes;
    if (end < current) {
        return false;
    }
    stack_area_.current = current;
    stack_area_.base = kSentinel;
    stack_area_.end = end;
    stack_area_.size_bytes = static_cast<std::uint32_t>(bytes);
    attached_stack_area_ = stack_memory;
    stack_extent_valid_ = true;
    return true;
}

bool NativeHavokThreadMemory::OverflowStack(
    std::size_t requested_bytes, std::uint32_t memory_class) noexcept {
    constexpr auto kSentinel = static_cast<std::uintptr_t>(-1);
    const bool first_root_overflow =
        attached_stack_area_ == nullptr && stack_segments_.empty() &&
        stack_area_.current == 0u && stack_area_.base == kSentinel;
    const bool attached_stack_overflow =
        attached_stack_area_ != nullptr && stack_extent_valid_ &&
        stack_area_.current != 0u;
    const bool active_segment_overflow =
        !stack_segments_.empty() && stack_extent_valid_ &&
        stack_area_.current != 0u;
    if (!OnOwnerThread() || !installed_ ||
        (!first_root_overflow && !attached_stack_overflow &&
         !active_segment_overflow) ||
        requested_bytes == 0u ||
        requested_bytes >
            (std::numeric_limits<std::uint32_t>::max)() - 1024u) {
        return false;
    }
    if (first_root_overflow) {
        // USA hkError::message(MESSAGE_ERROR, 0x02BEBA62, ..., line 301)
        // is reported before the ordinary class-22 overflow block is created.
        ReportMissingRootStackArea();
    }
    try {
        stack_segments_.reserve(stack_segments_.size() + 1u);
    } catch (...) {
        return false;
    }

    const std::size_t capacity =
        (std::max)(requested_bytes + 1024u, std::size_t{4096u});
    if (AddWouldOverflow(capacity, 16u)) {
        return false;
    }
    const std::size_t allocation_bytes = capacity + 16u;
    void* raw_memory = AllocateChunk(allocation_bytes, memory_class);
    if (!raw_memory) {
        return false;
    }
    const auto raw_address = reinterpret_cast<std::uintptr_t>(raw_memory);
    if ((raw_address & 15u) != 0u ||
        raw_address > (std::numeric_limits<std::uintptr_t>::max)() -
                          allocation_bytes) {
        (void)DeallocateChunk(raw_memory, allocation_bytes, memory_class);
        return false;
    }

    const std::uintptr_t payload = raw_address + 16u;
    const std::uintptr_t previous_current = stack_area_.current;
    const std::uintptr_t previous_base = stack_area_.base;
    const std::array<std::uintptr_t, 2> saved{{previous_current, previous_base}};
    std::memcpy(raw_memory, saved.data(), sizeof(saved));

    stack_segments_.push_back(StackOverflowSegment{
        raw_memory, payload, allocation_bytes, capacity, requested_bytes,
        memory_class, previous_current, previous_base});
    stack_area_.base = payload;
    stack_area_.current = payload + requested_bytes;
    stack_area_.end = payload + capacity;
    stack_area_.previous_allocation = raw_address;
    // A freshly-created overflow segment is a valid active bump extent until
    // a source underflow leaves its end field stale.
    stack_extent_valid_ = true;
    return true;
}

void* NativeHavokThreadMemory::AllocateStack(
    std::size_t requested_bytes, std::uint32_t memory_class) noexcept {
    constexpr auto kSentinel = static_cast<std::uintptr_t>(-1);
    const bool root_without_external_area =
        attached_stack_area_ == nullptr && stack_segments_.empty() &&
        stack_area_.current == 0u && stack_area_.base == kSentinel;
    const bool active_segment =
        !stack_segments_.empty() && stack_extent_valid_;
    if (!OnOwnerThread() || !installed_ ||
        (!root_without_external_area && !active_segment &&
         (!attached_stack_area_ || !stack_extent_valid_)) ||
        requested_bytes >
            (std::numeric_limits<std::uint32_t>::max)() - 16u) {
        return nullptr;
    }
    const std::size_t actual_bytes =
        (requested_bytes + 16u) & ~std::size_t{15u};
    if (actual_bytes == 0u) {
        return nullptr;
    }

    // The retail root-thread path starts with current == 0 and base == -1.
    // Its onStackOverflow emits MESSAGE_ERROR 0x02BEBA62 if a sink is set, then
    // still obtains a class-22 overflow segment from allocateChunk().
    if (root_without_external_area) {
        if (!OverflowStack(actual_bytes, memory_class)) {
            return nullptr;
        }
        return reinterpret_cast<void*>(stack_area_.base);
    }

    if (stack_area_.current > stack_area_.end) {
        return nullptr;
    }
    const std::uintptr_t start = stack_area_.current;
    const std::size_t available =
        static_cast<std::size_t>(stack_area_.end - start);
    if (actual_bytes <= available) {
        stack_area_.current = start + actual_bytes;
        return reinterpret_cast<void*>(start);
    }
    if (!OverflowStack(actual_bytes, memory_class)) {
        return nullptr;
    }
    return reinterpret_cast<void*>(stack_area_.base);
}

bool NativeHavokThreadMemory::ShrinkAllocatedStack(
    void* allocation, std::size_t new_bytes) noexcept {
    const bool segment_backed = !stack_segments_.empty();
    if (!OnOwnerThread() || !installed_ ||
        ((!attached_stack_area_ || !stack_extent_valid_) && !segment_backed) ||
        !allocation ||
        new_bytes >
            (std::numeric_limits<std::uint32_t>::max)() - 16u) {
        return false;
    }
    const std::size_t actual_bytes =
        (new_bytes + 16u) & ~std::size_t{15u};
    const std::uintptr_t start =
        reinterpret_cast<std::uintptr_t>(allocation);
    const std::uintptr_t lower_bound = stack_segments_.empty()
        ? reinterpret_cast<std::uintptr_t>(attached_stack_area_)
        : stack_area_.base;
    if (start < lower_bound || start > stack_area_.end ||
        actual_bytes > stack_area_.end - start) {
        return false;
    }
    stack_area_.current = start + actual_bytes;
    return true;
}

bool NativeHavokThreadMemory::DeallocateStack(void* allocation) noexcept {
    const bool segment_backed = !stack_segments_.empty();
    if (!OnOwnerThread() || !installed_ ||
        ((!attached_stack_area_ || !stack_extent_valid_) && !segment_backed) ||
        !allocation) {
        return false;
    }
    const std::uintptr_t address =
        reinterpret_cast<std::uintptr_t>(allocation);
    const std::uintptr_t lower_bound = stack_segments_.empty()
        ? reinterpret_cast<std::uintptr_t>(attached_stack_area_)
        : stack_area_.base;
    if (address < lower_bound || address > stack_area_.end) {
        return false;
    }
    // hkThreadMemory::deallocateStack rewinds current before testing base.
    stack_area_.current = address;
    if (!stack_segments_.empty() && address == stack_area_.base) {
        return UnderflowStack();
    }
    return true;
}

bool NativeHavokThreadMemory::UnderflowStack() noexcept {
    if (!OnOwnerThread() || !installed_ || stack_segments_.empty()) {
        return false;
    }
    const StackOverflowSegment& segment = stack_segments_.back();
    if (stack_area_.base != segment.payload ||
        stack_area_.end < stack_area_.base ||
        stack_area_.end - stack_area_.base != segment.capacity_bytes ||
        segment.payload < 16u ||
        segment.payload - 16u !=
            reinterpret_cast<std::uintptr_t>(segment.raw_memory)) {
        // The original PPC underflow restores +0x20 and +0x28 but does not
        // restore +0x2C/+0x24. After a nested underflow this can leave the
        // outer segment's end pointer mismatched. Never free it with a
        // size derived from another segment's stale end pointer.
        return false;
    }

    std::array<std::uintptr_t, 2> saved{};
    std::memcpy(saved.data(), segment.raw_memory, sizeof(saved));
    if (saved[0] != segment.previous_current ||
        saved[1] != segment.previous_base) {
        return false;
    }
    const auto previous_current = saved[0];
    const auto previous_base = saved[1];
    if (!DeallocateChunk(segment.raw_memory, segment.allocation_bytes,
                         segment.memory_class)) {
        return false;
    }

    // Match the USA body: restore only current (+0x20) and base (+0x28).
    // Do not synthesize writes to previous allocation (+0x24) or end (+0x2C).
    stack_area_.current = previous_current;
    stack_area_.base = previous_base;
    stack_segments_.pop_back();
    // The title does not restore +0x2C. Do not permit further bump allocations
    // against that stale end until the owner explicitly resets the stack area.
    stack_extent_valid_ = false;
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


NativeHavokWorkerJobMemoryScope::NativeHavokWorkerJobMemoryScope(
    NativeHavokBackend& backend)
    : memory_(backend, NativeHavokThreadMemory::kDefaultCacheLimit) {}

NativeHavokWorkerJobMemoryScope::~NativeHavokWorkerJobMemoryScope() noexcept {
    if (installed_ && !Finish()) {
        std::terminate();
    }
}

bool NativeHavokWorkerJobMemoryScope::Start(
    std::size_t worker_stack_bytes, std::size_t scratch_bytes) noexcept {
    if (installed_ || started_ || worker_stack_bytes == 0u ||
        worker_stack_bytes > (std::numeric_limits<std::uint32_t>::max)()) {
        return false;
    }

    // USA 0x8297719C constructs hkThreadMemory with cache limit 16;
    // 0x829771A4 publishes it to the current worker thread.
    if (!memory_.InstallCurrentThread()) {
        return false;
    }
    installed_ = true;

    // The USA wrapper 0x828F42B8 first publishes the TLS owner and then
    // calls 0x828F04B8 to obtain a 32-byte sidecar token from hkThreadMemory
    // free-list row 3. Keep this before the worker stack allocation below;
    // row-cache contents and subsequent allocation order are observable.
    // The actual pointer-bearing state is held natively below; the token is
    // intentionally opaque because four 64-bit pointers do not fit in the
    // original 32-bit guest record.
    sidecar_cache_token_ = memory_.AllocateChunk(kSourceSidecarBytes);
    if (!sidecar_cache_token_) {
        (void)Finish();
        return false;
    }
    scratch_buffer_ = nullptr;
    scratch_bytes_ = 0u;
    scratch_cursor_ = 0u;
    scratch_end_ = 0u;
    scratch_reserve_limit_ = 0u;

    // USA 0x829771C0 uses worker+0x14C and memory class 1. Its distinct
    // +16-byte allocation header is implemented by AllocateStackArea().
    worker_stack_ = memory_.AllocateStackArea(
        worker_stack_bytes, kWorkerStackMemoryClass);
    if (!worker_stack_) {
        (void)Finish();
        return false;
    }
    worker_stack_bytes_ = worker_stack_bytes;

    // USA 0x829771D4 installs the exact user pointer/size as the external
    // hkThreadMemory stack area.
    if (!memory_.SetStackArea(worker_stack_, worker_stack_bytes_)) {
        (void)Finish();
        return false;
    }
    started_ = true;

    if (scratch_bytes != 0u && !EnsureScratchCapacity(scratch_bytes)) {
        (void)Finish();
        return false;
    }
    return true;
}

bool NativeHavokWorkerJobMemoryScope::EnsureScratchCapacity(
    std::size_t bytes) noexcept {
    if (!installed_ || !started_) {
        return false;
    }

    // USA 0x828F03A0 preserves only an exact-capacity match. A zero request
    // enters 0x828F0300, which frees the owned class-26 buffer and returns the
    // 32-byte sidecar token to the current owner's row-3 cache (or provider).
    if (bytes == 0u) {
        if (scratch_buffer_ && !memory_.DeallocateStackArea(scratch_buffer_)) {
            return false;
        }
        scratch_buffer_ = nullptr;
        scratch_bytes_ = 0u;
        scratch_cursor_ = 0u;
        scratch_end_ = 0u;
        scratch_reserve_limit_ = 0u;
        if (sidecar_cache_token_ &&
            !memory_.DeallocateChunk(sidecar_cache_token_, kSourceSidecarBytes)) {
            return false;
        }
        sidecar_cache_token_ = nullptr;
        return true;
    }

    if (bytes < kScratchGuardBytes ||
        bytes > (std::numeric_limits<std::uint32_t>::max)()) {
        return false;
    }
    if (scratch_buffer_ && bytes == scratch_bytes_) {
        return true;
    }

    // 0x828F03A0 replaces the allocation for every different nonzero size,
    // including shrink requests. When a prior token was released by a zero
    // request, reacquire the ordinary row-3 sidecar before the scratch buffer.
    if (!sidecar_cache_token_) {
        sidecar_cache_token_ = memory_.AllocateChunk(kSourceSidecarBytes);
        if (!sidecar_cache_token_) {
            return false;
        }
    }

    if (scratch_buffer_) {
        if (!memory_.DeallocateStackArea(scratch_buffer_)) {
            return false;
        }
        scratch_buffer_ = nullptr;
        scratch_bytes_ = 0u;
        scratch_cursor_ = 0u;
        scratch_end_ = 0u;
        scratch_reserve_limit_ = 0u;
    }

    // USA 0x828F03FC..0x828F0418 allocates exactly 'bytes' with class 26.
    void* buffer = memory_.AllocateStackArea(bytes, kScratchMemoryClass);
    if (!buffer) {
        return false;
    }
    const auto begin = reinterpret_cast<std::uintptr_t>(buffer);
    const auto max_address =
        (std::numeric_limits<std::uintptr_t>::max)();
    if (bytes > max_address - begin) {
        (void)memory_.DeallocateStackArea(buffer);
        return false;
    }
    const auto end = begin + bytes;
    if (end < kScratchGuardBytes) {
        (void)memory_.DeallocateStackArea(buffer);
        return false;
    }

    // USA stores base/cursor at +0/+4, end at +8 and end-32 at +12.
    // This host representation uses uintptr_t fields and is intentionally
    // not serialized as the 32-byte guest sidecar.
    scratch_buffer_ = buffer;
    scratch_bytes_ = bytes;
    scratch_cursor_ = begin;
    scratch_end_ = end;
    scratch_reserve_limit_ = end - kScratchGuardBytes;
    return true;
}

bool NativeHavokWorkerJobMemoryScope::Finish() noexcept {
    if (!installed_) {
        started_ = false;
        return worker_stack_ == nullptr && sidecar_cache_token_ == nullptr &&
               scratch_buffer_ == nullptr;
    }

    // Original worker 0x82977484 clears the stack area before freeing the
    // class-1 user pointer at 0x82977490.
    if (worker_stack_) {
        if (!memory_.SetStackArea(nullptr, 0u)) {
            return false;
        }
        if (!memory_.DeallocateStackArea(worker_stack_)) {
            return false;
        }
        worker_stack_ = nullptr;
        worker_stack_bytes_ = 0u;
    }

    // 0x828F0300 releases the owned class-26 scratch buffer, then returns
    // the 32-byte sidecar token to the standard 32-byte row cache.
    if (scratch_buffer_) {
        if (!memory_.DeallocateStackArea(scratch_buffer_)) {
            return false;
        }
        scratch_buffer_ = nullptr;
        scratch_bytes_ = 0u;
        scratch_cursor_ = 0u;
        scratch_end_ = 0u;
        scratch_reserve_limit_ = 0u;
    }
    if (sidecar_cache_token_) {
        if (!memory_.DeallocateChunk(sidecar_cache_token_, kSourceSidecarBytes)) {
            return false;
        }
        sidecar_cache_token_ = nullptr;
    }

    // 0x828F42E0 calls the owner cache-drain virtual (0x824DB1C8) before
    // clearing the refcounted TLS owner (0x824DAE48). UninstallCurrentThread
    // preserves that order and drains all active row caches.
    if (!memory_.UninstallCurrentThread()) {
        return false;
    }
    installed_ = false;
    started_ = false;
    return true;
}

} // namespace hulk::eor::havok
