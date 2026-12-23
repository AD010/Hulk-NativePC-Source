#pragma once

#include "eor_havok_native_backend.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <thread>
#include <unordered_map>
#include <vector>

namespace hulk::eor::havok {

// Native x64 equivalent of the USA hkThreadMemory allocation/cache layer.
// This class intentionally does not pretend to be the recovered PPC object
// layout. It preserves the source allocation policy using host pointers.
class NativeHavokThreadMemory final {
public:
    static constexpr std::size_t kCacheRowCount = 17;
    static constexpr std::size_t kActiveCacheRows = 16;
    static constexpr std::size_t kRefillBatchSize = 4;
    static constexpr std::uint32_t kDefaultCacheLimit = 16;
    static constexpr std::size_t kDirectAllocationThreshold = 8192;

    struct Statistics {
        std::array<std::size_t, kCacheRowCount> cached_by_row{};
        std::size_t cached_blocks = 0;
        std::size_t refill_batches = 0;
        std::size_t flush_batches = 0;
        std::size_t cache_hits = 0;
        std::size_t direct_allocations = 0;
        std::size_t released_blocks = 0;
    };

    explicit NativeHavokThreadMemory(
        NativeHavokBackend& backend,
        std::uint32_t max_cached_blocks_per_row = kDefaultCacheLimit);
    ~NativeHavokThreadMemory();

    NativeHavokThreadMemory(const NativeHavokThreadMemory&) = delete;
    NativeHavokThreadMemory& operator=(const NativeHavokThreadMemory&) = delete;
    NativeHavokThreadMemory(NativeHavokThreadMemory&&) = delete;
    NativeHavokThreadMemory& operator=(NativeHavokThreadMemory&&) = delete;

    // Explicitly models the per-thread [r13+0x104] owner publication.
    // One NativeHavokThreadMemory instance belongs to its construction thread.
    [[nodiscard]] bool InstallCurrentThread() noexcept;
    [[nodiscard]] bool UninstallCurrentThread() noexcept;
    [[nodiscard]] static NativeHavokThreadMemory* Current() noexcept;

    [[nodiscard]] static void* AllocateCurrentThread(
        std::size_t bytes, std::uint32_t memory_class = 0) noexcept;
    [[nodiscard]] static bool DeallocateCurrentThread(
        void* memory, std::size_t bytes,
        std::uint32_t memory_class = 0) noexcept;

    // The incoming byte count is the original request. Source size rows are
    // selected first; the row's fixed block size is passed to the main backend.
    [[nodiscard]] void* AllocateChunk(
        std::size_t bytes, std::uint32_t memory_class = 0) noexcept;
    [[nodiscard]] bool DeallocateChunk(
        void* memory, std::size_t bytes,
        std::uint32_t memory_class = 0) noexcept;

    // Returns all retained row blocks to the shared NativeHavokBackend.
    [[nodiscard]] bool ReleaseCachedMemory() noexcept;

    // Source hkMemory vtable slots +0x00/+0x04: aligned allocation/free.
    // The header is host-owned metadata, not a PPC pointer or guest object.
    [[nodiscard]] void* AllocateAligned(
        std::size_t bytes, std::size_t alignment = 16,
        std::uint32_t memory_class = 0) noexcept;
    [[nodiscard]] bool DeallocateAligned(void* aligned_memory) noexcept;

    [[nodiscard]] Statistics GetStatistics() const noexcept;
    [[nodiscard]] std::uint32_t MaxCachedBlocksPerRow() const noexcept {
        return max_cached_blocks_per_row_;
    }
    [[nodiscard]] static std::size_t RowForBytes(std::size_t bytes) noexcept;

private:
    struct AlignedHeader {
        std::uint32_t magic = 0;
        std::uint32_t payload_plus_alignment = 0;
        std::uint32_t memory_class = 0;
        std::uint32_t raw_to_header_offset = 0;
    };
    static_assert(sizeof(AlignedHeader) == 16);

    struct AlignedAllocation {
        void* raw_memory = nullptr;
        std::size_t raw_bytes = 0;
        std::uint32_t memory_class = 0;
        std::uint32_t payload_plus_alignment = 0;
        std::uint32_t raw_to_header_offset = 0;
    };

    static constexpr std::uint32_t kAlignedHeaderMagic = 0x02345656u;
    static constexpr std::uint32_t kAlignedHeaderDead = 0xDEADBEEFu;

    NativeHavokBackend& backend_;
    std::thread::id owner_thread_;
    std::uint32_t max_cached_blocks_per_row_ = 0;
    std::array<std::vector<void*>, kCacheRowCount> free_lists_{};
    std::unordered_map<void*, AlignedAllocation> aligned_allocations_;
    Statistics statistics_{};
    bool installed_ = false;

    static thread_local NativeHavokThreadMemory* current_thread_memory_;

    [[nodiscard]] bool OnOwnerThread() const noexcept;
    [[nodiscard]] bool FlushRow(std::size_t row, std::size_t count) noexcept;
};

} // namespace hulk::eor::havok
