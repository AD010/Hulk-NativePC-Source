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

    // Host-pointer state corresponding to the USA hkThreadMemory fields:
    // current +0x20, previous raw segment +0x24, base +0x28,
    // end +0x2C and external stack byte count +0x30. Base starts at -1.
    struct StackAreaState {
        std::uintptr_t current = 0;
        std::uintptr_t previous_allocation = 0;
        std::uintptr_t base = static_cast<std::uintptr_t>(-1);
        std::uintptr_t end = 0;
        std::uint32_t size_bytes = 0;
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
    // USA hkThreadMemory constructor initializes +0x14 to one. Publishing
    // the owner in the current thread context adds a separate TLS reference.
    static constexpr std::uint32_t kInitialSourceReferenceCount = 1u;
    [[nodiscard]] std::uint32_t SourceReferenceCount() const noexcept {
        return source_reference_count_;
    }
    [[nodiscard]] static NativeHavokThreadMemory* Current() noexcept;

    // Optional host adapter for the original hkError::message call made by
    // root-thread stack overflow. The callback receives the recovered message
    // type, identifier, description, source file and line without PPC objects.
    using ErrorReporter = bool (*)(void* context, std::uint32_t message_type,
        std::uint32_t message_id, const char* description,
        const char* file, std::int32_t line) noexcept;
    static constexpr std::uint32_t kSourceMessageError = 3u;
    static constexpr std::uint32_t kMissingRootStackAreaErrorId = 0x02BEBA62u;
    [[nodiscard]] bool SetErrorReporter(
        ErrorReporter reporter, void* context) noexcept;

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

    // The game's worker stack uses a distinct fixed +16-byte header format.
    // This is intentionally separate from the generic aligned allocator above.
    [[nodiscard]] void* AllocateStackArea(
        std::size_t bytes, std::uint32_t memory_class = 1u) noexcept;
    [[nodiscard]] bool DeallocateStackArea(void* stack_memory) noexcept;
    [[nodiscard]] bool SetStackArea(void* stack_memory, std::size_t bytes) noexcept;
    [[nodiscard]] void* AllocateStack(
        std::size_t requested_bytes, std::uint32_t memory_class = 22u) noexcept;
    [[nodiscard]] bool ShrinkAllocatedStack(
        void* allocation, std::size_t new_bytes) noexcept;
    [[nodiscard]] bool DeallocateStack(void* allocation) noexcept;
    [[nodiscard]] bool OverflowStack(
        std::size_t requested_bytes, std::uint32_t memory_class = 22u) noexcept;
    [[nodiscard]] bool UnderflowStack() noexcept;
    [[nodiscard]] StackAreaState GetStackAreaState() const noexcept {
        return stack_area_;
    }
    [[nodiscard]] std::size_t ActiveStackSegments() const noexcept {
        return stack_segments_.size();
    }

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

    struct StackAreaAllocation {
        void* raw_memory = nullptr;
        std::size_t requested_bytes = 0;
        std::uint32_t memory_class = 0;
    };

    struct StackOverflowSegment {
        void* raw_memory = nullptr;
        std::uintptr_t payload = 0;
        std::size_t allocation_bytes = 0;
        std::size_t capacity_bytes = 0;
        std::size_t requested_bytes = 0;
        std::uint32_t memory_class = 22u;
        std::uintptr_t previous_current = 0;
        std::uintptr_t previous_base = static_cast<std::uintptr_t>(-1);
    };

    static constexpr std::uint32_t kAlignedHeaderMagic = 0x02345656u;
    static constexpr std::uint32_t kAlignedHeaderDead = 0xDEADBEEFu;

    NativeHavokBackend& backend_;
    std::thread::id owner_thread_;
    std::uint32_t max_cached_blocks_per_row_ = 0;
    std::array<std::vector<void*>, kCacheRowCount> free_lists_{};
    std::unordered_map<void*, AlignedAllocation> aligned_allocations_;
    std::unordered_map<void*, StackAreaAllocation> stack_area_allocations_;
    std::vector<StackOverflowSegment> stack_segments_;
    StackAreaState stack_area_{};
    void* attached_stack_area_ = nullptr;
    bool stack_extent_valid_ = false;
    Statistics statistics_{};
    bool installed_ = false;
    std::uint32_t source_reference_count_ = kInitialSourceReferenceCount;
    bool source_finalized_ = false;
    ErrorReporter error_reporter_ = nullptr;
    void* error_reporter_context_ = nullptr;

    static thread_local NativeHavokThreadMemory* current_thread_memory_;

    [[nodiscard]] bool OnOwnerThread() const noexcept;
    void ReportMissingRootStackArea() noexcept;
    [[nodiscard]] bool FlushRow(std::size_t row, std::size_t count) noexcept;
};

 
// Reconstructed per-job worker-memory owner for USA callback 0x829770B8.
// This is a native x64 ownership scope, not a PPC object-layout replica and
// not an OS worker scheduler. It covers the verified stack/TLS/sidecar
// allocation lifetime only; the sidecar's unknown consumer callbacks remain
// outside this type.
class NativeHavokWorkerJobMemoryScope final {
public:
    static constexpr std::size_t kSourceSidecarBytes = 32u;
    static constexpr std::uint32_t kWorkerStackMemoryClass = 1u;
    static constexpr std::uint32_t kScratchMemoryClass = 26u;
    static constexpr std::size_t kScratchGuardBytes = 32u;

    explicit NativeHavokWorkerJobMemoryScope(NativeHavokBackend& backend);
    ~NativeHavokWorkerJobMemoryScope() noexcept;

    NativeHavokWorkerJobMemoryScope(
        const NativeHavokWorkerJobMemoryScope&) = delete;
    NativeHavokWorkerJobMemoryScope& operator=(
        const NativeHavokWorkerJobMemoryScope&) = delete;
    NativeHavokWorkerJobMemoryScope(
        NativeHavokWorkerJobMemoryScope&&) = delete;
    NativeHavokWorkerJobMemoryScope& operator=(
        NativeHavokWorkerJobMemoryScope&&) = delete;

    // worker_stack_bytes is the source worker object's +0x14C value.
    // scratch_bytes is zero when worker object +0x150 is clear; the observed
    // USA worker callback requests 0x001E8480 when that byte is set.
    [[nodiscard]] bool Start(
        std::size_t worker_stack_bytes,
        std::size_t scratch_bytes = 0u) noexcept;

    // Reconstructs the verified allocation/resize/release path of 0x828F03A0.
    // Equal-size requests reuse the buffer; any different nonzero size frees
    // and replaces it; zero releases both the class-26 buffer and row-3 token.
    [[nodiscard]] bool EnsureScratchCapacity(std::size_t bytes) noexcept;

    // Source teardown order: clear external stack, free class-1 stack,
    // release class-26 sidecar buffer and 32-byte row-3 token, flush cached
    // rows, then clear the current-thread owner.
    [[nodiscard]] bool Finish() noexcept;

    [[nodiscard]] bool Active() const noexcept { return started_; }
    [[nodiscard]] void* WorkerStack() const noexcept { return worker_stack_; }
    [[nodiscard]] void* ScratchBuffer() const noexcept { return scratch_buffer_; }
    [[nodiscard]] std::size_t ScratchBytes() const noexcept { return scratch_bytes_; }
    [[nodiscard]] std::uintptr_t ScratchCursor() const noexcept {
        return scratch_cursor_;
    }
    [[nodiscard]] std::uintptr_t ScratchEnd() const noexcept {
        return scratch_end_;
    }
    [[nodiscard]] std::uintptr_t ScratchReserveLimit() const noexcept {
        return scratch_reserve_limit_;
    }
    [[nodiscard]] void* SidecarCacheToken() const noexcept {
        return sidecar_cache_token_;
    }
    [[nodiscard]] NativeHavokThreadMemory& Memory() noexcept {
        return memory_;
    }

private:
    NativeHavokThreadMemory memory_;
    void* worker_stack_ = nullptr;
    void* sidecar_cache_token_ = nullptr;
    void* scratch_buffer_ = nullptr;
    std::size_t worker_stack_bytes_ = 0u;
    std::size_t scratch_bytes_ = 0u;
    std::uintptr_t scratch_cursor_ = 0u;
    std::uintptr_t scratch_end_ = 0u;
    std::uintptr_t scratch_reserve_limit_ = 0u;
    bool installed_ = false;
    bool started_ = false;
};

} // namespace hulk::eor::havok
