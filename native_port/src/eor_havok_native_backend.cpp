#include "eor_havok_native_backend.h"

#include <algorithm>
#include <limits>
#include <new>
#include <stdexcept>
#include <utility>

namespace hulk::eor::havok {
namespace {
constexpr std::size_t kPoolAlignmentSlack = 16u;
constexpr std::size_t kMinimumPoolBlocks = 8u;
constexpr std::size_t kDefaultPageBytes = 4096u;

bool IsPowerOfTwo(std::size_t value) noexcept {
    return value != 0u && (value & (value - 1u)) == 0u;
}
}

NativeHavokBackend::NativeHavokBackend()
    : NativeHavokBackend(std::make_shared<NativeHeap>()) {}

NativeHavokBackend::NativeHavokBackend(std::shared_ptr<NativeHeap> heap)
    : heap_(std::move(heap)) {
    if (!heap_) {
        throw std::invalid_argument("Native Havok backend requires a native heap");
    }
    InitializePoolTable();
}

NativeHavokBackend::~NativeHavokBackend() {
    std::lock_guard lock(mutex_);
    ReleaseAllPagesLocked();
    for (const auto& [memory, allocation] : large_allocations_) {
        (void)allocation;
        (void)heap_->Free(memory);
    }
    large_allocations_.clear();
}

std::size_t NativeHavokBackend::AlignUp(
    std::size_t value, std::size_t alignment) noexcept {
    if (!IsPowerOfTwo(alignment) ||
        value > std::numeric_limits<std::size_t>::max() - (alignment - 1u)) {
        return 0u;
    }
    return (value + alignment - 1u) & ~(alignment - 1u);
}

std::size_t NativeHavokBackend::StrideFor(
    std::size_t size, std::size_t alignment) noexcept {
    if (!IsPowerOfTwo(alignment)) {
        return 0u;
    }
    if (size == 0u) {
        return alignment;
    }
    const std::size_t aligned = AlignUp(size, alignment);
    return aligned == 0u ? 0u : (std::max)(alignment, aligned);
}

std::size_t NativeHavokBackend::PoolSlotFor(std::size_t bytes) noexcept {
    if (bytes >= kLargeAllocationThreshold ||
        bytes > std::numeric_limits<std::size_t>::max() - 15u) {
        return kPoolSlots;
    }
    return (bytes + 15u) / 16u;
}

void NativeHavokBackend::InitializePoolTable() {
    pools_.clear();
    slot_to_pool_.fill(kPoolSlots);
    pools_.reserve(kPoolSlots);

    const auto add_pool = [this](std::size_t slot, std::size_t size,
                                 std::size_t alignment,
                                 std::size_t initial_page_bytes) {
        const std::size_t stride = StrideFor(size, alignment);
        if (stride == 0u) {
            throw std::invalid_argument("Invalid native Havok pool stride");
        }

        for (std::size_t i = 0; i < pools_.size(); ++i) {
            if (pools_[i].stride == stride) {
                slot_to_pool_[slot] = i;
                return;
            }
        }

        Pool pool{};
        pool.stride = stride;
        pool.alignment = alignment;
        pool.initial_page_bytes = initial_page_bytes;
        pool.next_page_bytes = initial_page_bytes;
        pool.minimum_page_bytes = alignment <= 16u
            ? kDefaultPageBytes
            : alignment + 4080u;
        slot_to_pool_[slot] = pools_.size();
        pools_.push_back(std::move(pool));
    };

    // Original descriptor construction order matters for stride aliases:
    // the first descriptor with a given stride owns its alignment/page policy.
    add_pool(32u, 512u, 128u, 65536u);
    add_pool(16u, 256u, 32u, 32768u);
    add_pool(0u, 0u, 4u, 256u);

    for (std::size_t size = 512u; size >= 16u; size -= 16u) {
        const std::size_t slot = size / 16u;
        if (slot_to_pool_[slot] != kPoolSlots) {
            continue;
        }
        const std::size_t alignment = size < 64u ? 16u : 32u;
        const std::size_t page_bytes = size < 256u
            ? kDefaultPageBytes
            : size * 16u;
        add_pool(slot, size, alignment, page_bytes);
    }

    if (std::find(slot_to_pool_.begin(), slot_to_pool_.end(), kPoolSlots) !=
        slot_to_pool_.end()) {
        throw std::logic_error("Native Havok pool table has an unmapped class");
    }
}

NativeHavokBackend::PoolDescriptorView
NativeHavokBackend::DescribePoolSlot(std::size_t slot) const noexcept {
    if (slot >= slot_to_pool_.size()) {
        return {};
    }
    const std::size_t index = slot_to_pool_[slot];
    if (index >= pools_.size()) {
        return {};
    }
    const Pool& pool = pools_[index];
    return PoolDescriptorView{
        index,
        pool.stride,
        pool.alignment,
        pool.initial_page_bytes,
        pool.minimum_page_bytes
    };
}

std::size_t NativeHavokBackend::ResolvePool(std::size_t bytes) const noexcept {
    const std::size_t slot = PoolSlotFor(bytes);
    if (slot >= slot_to_pool_.size()) {
        return kPoolSlots;
    }
    return slot_to_pool_[slot];
}

std::size_t NativeHavokBackend::NextPageBytes(Pool& pool) noexcept {
    std::size_t bytes = pool.next_page_bytes;
    if (bytes == 0u) {
        const std::size_t blocks = (std::max)(
            std::size_t{1u}, 256u / pool.stride);
        const std::size_t slack =
            (std::max)(kPoolAlignmentSlack, pool.alignment);
        if (blocks > (std::numeric_limits<std::size_t>::max() - slack) /
                         pool.stride) {
            return 0u;
        }
        bytes = blocks * pool.stride + slack;
    } else if (bytes < pool.minimum_page_bytes) {
        std::size_t blocks = bytes / pool.stride;
        if (blocks < kMinimumPoolBlocks) {
            blocks = kMinimumPoolBlocks;
        } else {
            blocks += blocks / 2u;
        }
        const std::size_t slack =
            (std::max)(kPoolAlignmentSlack, pool.alignment);
        if (blocks > (std::numeric_limits<std::size_t>::max() - slack) /
                         pool.stride) {
            return 0u;
        }
        bytes = blocks * pool.stride + slack;
    }
    pool.next_page_bytes = bytes;
    return bytes;
}

std::unique_ptr<NativeHavokBackend::PoolPage>
NativeHavokBackend::CreatePage(Pool& pool) noexcept {
    const std::size_t request = NextPageBytes(pool);
    if (request == 0u) {
        return {};
    }

    void* storage = heap_->Allocate(request);
    if (!storage) {
        return {};
    }

    const std::size_t usable = heap_->UsableSize(storage);
    const auto begin = reinterpret_cast<std::uintptr_t>(storage);
    const auto address_limit =
        std::numeric_limits<std::uintptr_t>::max();
    if (usable > address_limit - begin ||
        pool.alignment > address_limit - begin ||
        15u > address_limit - begin - pool.alignment) {
        (void)heap_->Free(storage);
        return {};
    }

    // Source rule: align(start) from allocation + alignment + 15, then divide
    // the remaining owned heap span by the descriptor's immutable stride.
    const auto first_address =
        (begin + pool.alignment + 15u) & ~(pool.alignment - 1u);
    const auto end_address = begin + usable;
    if (first_address >= end_address || pool.stride == 0u) {
        (void)heap_->Free(storage);
        return {};
    }
    const std::size_t capacity =
        static_cast<std::size_t>(end_address - first_address) / pool.stride;
    if (capacity == 0u) {
        (void)heap_->Free(storage);
        return {};
    }

    try {
        auto page = std::make_unique<PoolPage>();
        page->heap_storage = storage;
        page->first_slot = reinterpret_cast<std::byte*>(first_address);
        page->stride = pool.stride;
        page->capacity = capacity;
        page->allocated.assign(capacity, std::uint8_t{0});
        return page;
    } catch (...) {
        (void)heap_->Free(storage);
        return {};
    }
}

NativeHavokBackend::PoolPage*
NativeHavokBackend::AcquirePage(Pool& pool) noexcept {
    if (pool.current_page &&
        pool.current_page->bump_index < pool.current_page->capacity) {
        return pool.current_page;
    }

    if (!pool.spare_pages.empty()) {
        try {
            pool.active_pages.reserve(pool.active_pages.size() + 1u);
        } catch (...) {
            return nullptr;
        }
        std::unique_ptr<PoolPage> page = std::move(pool.spare_pages.back());
        pool.spare_pages.pop_back();
        page->bump_index = 0u;
        page->live_count = 0u;
        std::fill(page->allocated.begin(), page->allocated.end(),
                  std::uint8_t{0});
        PoolPage* result = page.get();
        pool.active_pages.push_back(std::move(page));
        pool.current_page = result;
        return result;
    }

    try {
        pool.active_pages.reserve(pool.active_pages.size() + 1u);
    } catch (...) {
        return nullptr;
    }
    auto page = CreatePage(pool);
    if (!page) {
        return nullptr;
    }
    PoolPage* result = page.get();
    pool.active_pages.push_back(std::move(page));
    pool.current_page = result;
    return result;
}

void* NativeHavokBackend::AllocateFromPage(
    Pool& pool, PoolPage& page) noexcept {
    if (page.bump_index >= page.capacity) {
        return nullptr;
    }
    const std::size_t index = page.bump_index++;
    if (index >= page.capacity || page.allocated[index] != 0u) {
        return nullptr;
    }
    page.allocated[index] = 1u;
    ++page.live_count;
    ++pool.live_allocations;
    ++live_small_allocations_;
    return page.first_slot + index * page.stride;
}

void* NativeHavokBackend::Allocate(
    std::size_t bytes, std::uint32_t memory_class) noexcept {
    std::lock_guard lock(mutex_);
    if (bytes >= kLargeAllocationThreshold) {
        void* memory = heap_->Allocate(bytes);
        if (!memory) {
            return nullptr;
        }
        const std::size_t usable = heap_->UsableSize(memory);
        try {
            large_allocations_.emplace(memory,
                LargeAllocation{bytes, usable, memory_class});
        } catch (...) {
            (void)heap_->Free(memory);
            return nullptr;
        }
        return memory;
    }

    const std::size_t pool_index = ResolvePool(bytes);
    if (pool_index >= pools_.size()) {
        return nullptr;
    }
    Pool& pool = pools_[pool_index];

    // The original descriptor has one pool-wide intrusive free list. It is
    // checked before the current page's bump pointer, preserving global LIFO
    // reuse across every active page belonging to this size class.
    if (!pool.free_slots.empty()) {
        const FreeSlot slot = pool.free_slots.back();
        if (!slot.page || slot.index >= slot.page->capacity ||
            slot.page->allocated[slot.index] != 0u) {
            return nullptr;
        }
        pool.free_slots.pop_back();
        slot.page->allocated[slot.index] = 1u;
        ++slot.page->live_count;
        ++pool.live_allocations;
        ++live_small_allocations_;
        return slot.page->first_slot + slot.index * slot.page->stride;
    }

    PoolPage* page = AcquirePage(pool);
    if (!page) {
        return nullptr;
    }
    return AllocateFromPage(pool, *page);
}

bool NativeHavokBackend::AllocateBatch(
    std::size_t bytes, std::span<void*> output) noexcept {
    for (void*& entry : output) {
        entry = nullptr;
    }
    std::size_t allocated = 0u;
    for (; allocated < output.size(); ++allocated) {
        output[allocated] = Allocate(bytes);
        if (!output[allocated]) {
            break;
        }
    }
    if (allocated == output.size()) {
        return true;
    }
    while (allocated > 0u) {
        --allocated;
        (void)Free(output[allocated], bytes);
        output[allocated] = nullptr;
    }
    return false;
}

bool NativeHavokBackend::ContainsSlot(
    const PoolPage& page, const void* memory,
    std::size_t& index) noexcept {
    if (!memory || !page.first_slot || page.stride == 0u) {
        return false;
    }
    const auto address = reinterpret_cast<std::uintptr_t>(memory);
    const auto first = reinterpret_cast<std::uintptr_t>(page.first_slot);
    if (address < first) {
        return false;
    }
    const std::uintptr_t delta = address - first;
    if (delta % page.stride != 0u) {
        return false;
    }
    const std::size_t slot = static_cast<std::size_t>(delta / page.stride);
    if (slot >= page.capacity) {
        return false;
    }
    index = slot;
    return true;
}

bool NativeHavokBackend::FreeSmall(
    Pool& pool, void* memory) noexcept {
    for (auto& page : pool.active_pages) {
        std::size_t index = 0u;
        if (!ContainsSlot(*page, memory, index)) {
            continue;
        }
        if (page->allocated[index] == 0u || page->live_count == 0u ||
            pool.live_allocations == 0u || live_small_allocations_ == 0u) {
            return false;
        }
        try {
            pool.free_slots.push_back(FreeSlot{page.get(), index});
        } catch (...) {
            return false;
        }
        page->allocated[index] = 0u;
        --page->live_count;
        --pool.live_allocations;
        --live_small_allocations_;
        return true;
    }
    // A spare page is entirely free, so any pointer into it is a stale/double
    // free. It must not be accepted as a newly returned allocation.
    for (auto& page : pool.spare_pages) {
        std::size_t index = 0u;
        if (ContainsSlot(*page, memory, index)) {
            return false;
        }
    }
    return false;
}

bool NativeHavokBackend::Free(
    void* memory, std::size_t original_bytes,
    std::uint32_t memory_class) noexcept {
    if (!memory) {
        return true;
    }
    std::lock_guard lock(mutex_);
    if (original_bytes >= kLargeAllocationThreshold) {
        const auto it = large_allocations_.find(memory);
        if (it == large_allocations_.end() ||
            it->second.requested_bytes != original_bytes ||
            it->second.memory_class != memory_class) {
            return false;
        }
        if (!heap_->Free(memory)) {
            return false;
        }
        large_allocations_.erase(it);
        return true;
    }

    const std::size_t pool_index = ResolvePool(original_bytes);
    if (pool_index >= pools_.size()) {
        return false;
    }
    return FreeSmall(pools_[pool_index], memory);
}

std::size_t NativeHavokBackend::FreeBatch(
    std::span<void*> memories, std::size_t original_bytes) noexcept {
    std::size_t released = 0u;
    for (void* memory : memories) {
        if (!Free(memory, original_bytes)) {
            break;
        }
        ++released;
    }
    return released;
}

std::size_t NativeHavokBackend::RecycleEmptyPages() noexcept {
    std::lock_guard lock(mutex_);
    std::size_t moved = 0u;
    for (Pool& pool : pools_) {
        const std::size_t empty_pages = static_cast<std::size_t>(
            std::count_if(pool.active_pages.begin(), pool.active_pages.end(),
                [](const std::unique_ptr<PoolPage>& page) {
                    return page->live_count == 0u;
                }));
        const std::size_t unbumped_slots =
            pool.current_page && pool.current_page->live_count != 0u
                ? pool.current_page->capacity - pool.current_page->bump_index
                : 0u;
        try {
            pool.spare_pages.reserve(pool.spare_pages.size() + empty_pages);
            pool.free_slots.reserve(pool.free_slots.size() + unbumped_slots);
        } catch (...) {
            continue;
        }

        // 828EE970 invalidates the current bump range, sorts all available
        // blocks by address, and rebuilds one pool-wide free list. The tail
        // of the current page becomes ordinary free slots before its bump
        // pointer is discarded.
        // 828EE970 sorts the active page addresses before relinking them.
        // Moving unique_ptr owners does not move the page objects, so all
        // existing FreeSlot and current_page raw pointers remain stable.
        std::sort(pool.active_pages.begin(), pool.active_pages.end(),
            [](const std::unique_ptr<PoolPage>& lhs,
               const std::unique_ptr<PoolPage>& rhs) {
                // USA 0x828EE970 sorts the active heap-page addresses held
                // in the source page list. PoolPage itself is only a native
                // bookkeeping object: its host allocation address is unrelated
                // to the original ordering key. Compare the actual allocation
                // returned by NativeHeap, which owns the page storage.
                return reinterpret_cast<std::uintptr_t>(lhs->heap_storage) <
                       reinterpret_cast<std::uintptr_t>(rhs->heap_storage);
            });
        PoolPage* old_current = pool.current_page;
        if (old_current) {
            if (old_current->live_count != 0u) {
                for (std::size_t index = old_current->bump_index;
                     index < old_current->capacity; ++index) {
                    pool.free_slots.push_back(FreeSlot{old_current, index});
                }
            }
            old_current->bump_index = old_current->capacity;
            pool.current_page = nullptr;
        }

        for (std::size_t i = 0u; i < pool.active_pages.size();) {
            PoolPage* candidate = pool.active_pages[i].get();
            if (candidate->live_count != 0u) {
                ++i;
                continue;
            }
            pool.free_slots.erase(
                std::remove_if(pool.free_slots.begin(), pool.free_slots.end(),
                    [candidate](const FreeSlot& slot) {
                        return slot.page == candidate;
                    }),
                pool.free_slots.end());
            pool.spare_pages.push_back(std::move(pool.active_pages[i]));
            pool.active_pages.erase(pool.active_pages.begin() +
                static_cast<std::ptrdiff_t>(i));
            ++moved;
        }

        // The source sorts the available addresses before rebuilding the
        // intrusive list. Allocate() removes its head, therefore the lowest
        // slot address is returned first after a collection pass.
        std::sort(pool.free_slots.begin(), pool.free_slots.end(),
            [](const FreeSlot& lhs, const FreeSlot& rhs) {
                const auto left = reinterpret_cast<std::uintptr_t>(
                    lhs.page->first_slot + lhs.index * lhs.page->stride);
                const auto right = reinterpret_cast<std::uintptr_t>(
                    rhs.page->first_slot + rhs.index * rhs.page->stride);
                return left > right;
            });
    }
    return moved;
}

void NativeHavokBackend::ReleaseAllPagesLocked() noexcept {
    for (Pool& pool : pools_) {
        for (auto& page : pool.active_pages) {
            if (page && page->heap_storage) {
                (void)heap_->Free(page->heap_storage);
            }
        }
        for (auto& page : pool.spare_pages) {
            if (page && page->heap_storage) {
                (void)heap_->Free(page->heap_storage);
            }
        }
        pool.active_pages.clear();
        pool.spare_pages.clear();
        pool.free_slots.clear();
        pool.current_page = nullptr;
        pool.live_allocations = 0u;
        pool.next_page_bytes = pool.initial_page_bytes;
    }
    live_small_allocations_ = 0u;
}

bool NativeHavokBackend::Reset() noexcept {
    std::lock_guard lock(mutex_);
    if (live_small_allocations_ != 0u || !large_allocations_.empty()) {
        return false;
    }
    ReleaseAllPagesLocked();
    return true;
}

NativeHavokBackend::Statistics
NativeHavokBackend::GetStatistics() const noexcept {
    std::lock_guard lock(mutex_);
    Statistics result{};
    result.pool_count = pools_.size();
    result.live_small_allocations = live_small_allocations_;
    result.live_large_allocations = large_allocations_.size();
    for (const auto& [memory, allocation] : large_allocations_) {
        (void)memory;
        result.large_live_bytes += allocation.usable_bytes;
    }
    for (const Pool& pool : pools_) {
        for (const auto& page : pool.active_pages) {
            ++result.active_pages;
            result.small_capacity_slots += page->capacity;
            result.free_small_slots += page->capacity - page->live_count;
        }
        for (const auto& page : pool.spare_pages) {
            ++result.spare_pages;
            result.small_capacity_slots += page->capacity;
            result.free_small_slots += page->capacity;
        }
    }
    return result;
}

} // namespace hulk::eor::havok
