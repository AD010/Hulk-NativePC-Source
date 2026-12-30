#pragma once
#include "eor_havok_native_heap.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <mutex>
#include <unordered_map>
#include <vector>

namespace hulk::eor::havok {

namespace native_havok_backend_detail {
// Source 0x828EE970 orders pool pages by the heap allocation stored in each
// page descriptor, not by the address of the host-side PoolPage wrapper.
template <typename Page>
[[nodiscard]] inline bool PageStorageAddressLess(
    const Page& lhs,const Page& rhs) noexcept {
    return reinterpret_cast<std::uintptr_t>(lhs.heap_storage) <
           reinterpret_cast<std::uintptr_t>(rhs.heap_storage);
}
} // namespace native_havok_backend_detail


// Native x64 Havok 5.1 small-object backend.
// The source pool-class/stride rules are retained, but every runtime link is
// a host pointer and every page is owned by NativeHeap. No guest address map,
// serialized pointer token, PPC callback, or source-ABI structure is exposed.
class NativeHavokBackend final {
    static_assert(sizeof(void*) == 8,
                  "NativeHavokBackend is an x64-only host memory system");
public:
    static constexpr std::size_t kPoolSlots = 33;
    static constexpr std::size_t kLargeAllocationThreshold = 512;

    struct PoolDescriptorView {
        std::size_t unique_pool_index = kPoolSlots;
        std::size_t stride = 0;
        std::size_t alignment = 0;
        std::size_t initial_page_bytes = 0;
        std::size_t minimum_page_bytes = 0;
    };

    struct Statistics {
        std::size_t pool_count = 0;
        std::size_t active_pages = 0;
        std::size_t spare_pages = 0;
        std::size_t live_small_allocations = 0;
        std::size_t live_large_allocations = 0;
        std::size_t small_capacity_slots = 0;
        std::size_t free_small_slots = 0;
        std::size_t large_live_bytes = 0;
    };

    NativeHavokBackend();
    explicit NativeHavokBackend(std::shared_ptr<NativeHeap> heap);
    ~NativeHavokBackend();

    NativeHavokBackend(const NativeHavokBackend&) = delete;
    NativeHavokBackend& operator=(const NativeHavokBackend&) = delete;
    NativeHavokBackend(NativeHavokBackend&&) = delete;
    NativeHavokBackend& operator=(NativeHavokBackend&&) = delete;

    // Requests below 512 bytes use the original 33-slot pool mapping.
    // Requests >= 512 bytes go directly to the independent native heap.
    [[nodiscard]] void* Allocate(
        std::size_t bytes, std::uint32_t memory_class = 0u) noexcept;

    // Host batch boundary for the recovered hkMemory allocateChunkBatch call.
    // Partial allocation is rolled back and all output entries are nulled.
    [[nodiscard]] bool AllocateBatch(
        std::size_t bytes, std::span<void*> output) noexcept;

    // The caller supplies the original allocation size, as the recovered
    // Havok backend does. Aliased slots share one pool when their strides match.
    [[nodiscard]] bool Free(
        void* memory, std::size_t original_bytes,
        std::uint32_t memory_class = 0u) noexcept;

    // Returns the number of leading entries successfully released.
    [[nodiscard]] std::size_t FreeBatch(
        std::span<void*> memories, std::size_t original_bytes) noexcept;

    // Rebuild the pool-wide free list and move wholly empty pages to the spare
    // list, matching the recovered 828EE970 collector's ownership semantics.
    [[nodiscard]] std::size_t RecycleEmptyPages() noexcept;

    // Returns false while any client allocation is still live.
    [[nodiscard]] bool Reset() noexcept;

    [[nodiscard]] Statistics GetStatistics() const noexcept;
    [[nodiscard]] std::shared_ptr<NativeHeap> Heap() const noexcept { return heap_; }

    [[nodiscard]] static std::size_t PoolSlotFor(std::size_t bytes) noexcept;
    // Immutable descriptor view used by source-matching regression tests.
    [[nodiscard]] PoolDescriptorView DescribePoolSlot(std::size_t slot) const noexcept;

private:
    struct PoolPage {
        void* heap_storage = nullptr;
        std::byte* first_slot = nullptr;
        std::size_t stride = 0;
        std::size_t capacity = 0;
        std::size_t bump_index = 0;
        std::size_t live_count = 0;
        std::vector<std::uint8_t> allocated;
    };

    struct FreeSlot {
        PoolPage* page = nullptr;
        std::size_t index = 0;
    };

    struct Pool {
        std::size_t stride = 0;
        std::size_t alignment = 0;
        std::size_t initial_page_bytes = 0;
        std::size_t next_page_bytes = 0;
        std::size_t minimum_page_bytes = 0;
        std::vector<std::unique_ptr<PoolPage>> active_pages;
        std::vector<std::unique_ptr<PoolPage>> spare_pages;
        std::vector<FreeSlot> free_slots;
        PoolPage* current_page = nullptr;
        std::size_t live_allocations = 0;
    };

    struct LargeAllocation {
        std::size_t requested_bytes = 0;
        std::size_t usable_bytes = 0;
        std::uint32_t memory_class = 0;
    };

    std::shared_ptr<NativeHeap> heap_;
    mutable std::mutex mutex_;
    std::array<std::size_t, kPoolSlots> slot_to_pool_{};
    std::vector<Pool> pools_;
    std::unordered_map<void*, LargeAllocation> large_allocations_;
    std::size_t live_small_allocations_ = 0;

    static std::size_t AlignUp(std::size_t value, std::size_t alignment) noexcept;
    static std::size_t StrideFor(std::size_t size, std::size_t alignment) noexcept;
    void InitializePoolTable();
    [[nodiscard]] std::size_t ResolvePool(std::size_t bytes) const noexcept;
    [[nodiscard]] std::size_t NextPageBytes(Pool& pool) noexcept;
    [[nodiscard]] std::unique_ptr<PoolPage> CreatePage(Pool& pool) noexcept;
    [[nodiscard]] PoolPage* AcquirePage(Pool& pool) noexcept;
    [[nodiscard]] void* AllocateFromPage(Pool& pool, PoolPage& page) noexcept;
    [[nodiscard]] bool FreeSmall(Pool& pool, void* memory) noexcept;
    static bool ContainsSlot(const PoolPage& page, const void* memory,
                             std::size_t& index) noexcept;
    void ReleaseAllPagesLocked() noexcept;
};

} // namespace hulk::eor::havok
