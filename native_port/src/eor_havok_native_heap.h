#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <mutex>
#include <span>
#include <vector>
namespace hulk::eor::havok {
// Native x64 implementation of USA hkFixedMemoryBlockServer vtable slots
// +0x04 through +0x20. A provider can own its backing or borrow it.
// A heap using a provider requires exclusive ownership of its cursor.
class FixedRegionProvider final {
public:
    static constexpr std::uint32_t kSourceFlags=0x8000u;
    struct Region { std::byte* base=nullptr; std::size_t size=0; };
    explicit FixedRegionProvider(std::span<std::byte> region);
    // The backing remains alive until the last provider (and shared heap) dies.
    [[nodiscard]] static std::shared_ptr<FixedRegionProvider> CreateOwned(std::size_t bytes);
    FixedRegionProvider(const FixedRegionProvider&)=delete;
    FixedRegionProvider& operator=(const FixedRegionProvider&)=delete;
    [[nodiscard]] bool Ready() const noexcept;
    [[nodiscard]] std::uint32_t SourceFlags() const noexcept { return kSourceFlags; }
    [[nodiscard]] std::size_t MinimumAvailable(std::size_t requested) const noexcept;
    // USA vtable +0x0c requires lower==base, then acquires [base,upper).
    [[nodiscard]] bool AcquireWholeRegion(std::size_t requested,Region& out) noexcept;
    [[nodiscard]] bool ReleaseWholeRegion(std::size_t claimed_size) noexcept;
    [[nodiscard]] bool ClaimPrefix(const std::byte* requested_base,
        std::size_t requested_size,std::size_t& claimed_size) noexcept;
    [[nodiscard]] std::size_t AvailableBytes() const noexcept;
    [[nodiscard]] std::size_t ReportedUpperOffset() const noexcept;
    [[nodiscard]] bool SetUpperOffset(std::size_t offset) noexcept;
    [[nodiscard]] std::size_t Capacity() const noexcept;
    [[nodiscard]] const std::byte* Base() const noexcept;
private:
    std::shared_ptr<std::byte> backing_owner_;
    mutable std::mutex mutex_;
    std::uintptr_t base_=0,end_=0,upper_=0,lower_=0;
};
// Independent host-side memory system for a future native Havok runtime.
// Uses real x64 pointers and OS-backed segments; it never exposes the
// original 32-bit guest heap layout. Its free index follows the recovered
// 32-bin Xenos-era size trie and equal-size ring using native x64 pointers.
class NativeHeap final {
public:
    static constexpr std::size_t kAlignment=16;
    static constexpr std::size_t kMinimumChunk=256;
    static constexpr std::uint32_t kFreeBinCount=32;
    // Exact USA hkFreeListMemory class map, ported to native size_t.
    [[nodiscard]] static std::uint32_t SourceSizeClass(std::size_t bytes) noexcept;
    struct Statistics {
        std::size_t reserved_bytes=0, active_chunk_bytes=0;
        std::size_t live_allocations=0, segment_count=0;
        std::size_t indexed_free_blocks=0;
        bool has_top_chunk=false;
    };
    NativeHeap() noexcept=default;
    explicit NativeHeap(FixedRegionProvider& provider) noexcept : provider_(&provider) {}
    // Retains the provider for heaps shared with packfile images.
    explicit NativeHeap(std::shared_ptr<FixedRegionProvider> provider);
    ~NativeHeap();
    NativeHeap(const NativeHeap&)=delete;
    NativeHeap& operator=(const NativeHeap&)=delete;
    NativeHeap(NativeHeap&&)=delete;
    NativeHeap& operator=(NativeHeap&&)=delete;
    [[nodiscard]] void* Allocate(std::size_t bytes) noexcept;
    [[nodiscard]] bool Free(void* memory) noexcept;
    [[nodiscard]] std::size_t UsableSize(const void* memory) const noexcept;
    [[nodiscard]] std::size_t Collect() noexcept;
    [[nodiscard]] bool Reset() noexcept;
    [[nodiscard]] Statistics GetStatistics() const noexcept;
private:
    struct Segment;
    struct alignas(16) BlockHeader {
        std::size_t size=0, previous_size=0;
        Segment* segment=nullptr;
        BlockHeader* left=nullptr;
        BlockHeader* right=nullptr;
        BlockHeader* parent=nullptr;
        BlockHeader* same_next=nullptr;
        BlockHeader* same_prev=nullptr;
        std::uint32_t bin=0, state=0, magic=0, flags=0;
    };
    static_assert(sizeof(void*)==8,"NativeHeap is x64-only");
    static_assert(sizeof(BlockHeader)==80);
    static_assert(alignof(BlockHeader)==kAlignment);
    struct Segment {
        std::byte* base=nullptr;
        std::size_t bytes=0;
        BlockHeader* fence=nullptr;
        std::size_t active_chunk_bytes=0, live_allocations=0;
        bool owns_pages=true;
    };
    enum : std::uint32_t { kFree=1, kAllocated=2, kTop=3, kFence=4 };
    static constexpr std::uint32_t kHeaderMagic=0x484B4841u;
    static constexpr std::uint32_t kIndexedFreeNode=1u;
    std::shared_ptr<FixedRegionProvider> provider_owner_;
    FixedRegionProvider* provider_=nullptr; // owned above or caller-owned
    // Only reopen a region that this heap itself released.
    bool provider_released_=false;
    mutable std::mutex mutex_;
    std::vector<std::unique_ptr<Segment>> segments_;
    std::array<BlockHeader*,kFreeBinCount> free_roots_{};
    std::uint32_t nonempty_bins_=0;
    BlockHeader* top_=nullptr;
    std::size_t free_block_count_=0;
    [[nodiscard]] static std::size_t PageSize() noexcept;
    [[nodiscard]] static std::size_t AlignUp(std::size_t,std::size_t) noexcept;
    [[nodiscard]] static std::byte* AllocatePages(std::size_t) noexcept;
    static void ReleasePages(std::byte*) noexcept;
    static void InitializeBlock(BlockHeader*,std::size_t,std::size_t,Segment*,std::uint32_t) noexcept;
    [[nodiscard]] static BlockHeader* NextBlock(BlockHeader*) noexcept;
    [[nodiscard]] static const BlockHeader* NextBlock(const BlockHeader*) noexcept;
    void InsertFree(BlockHeader*) noexcept;
    void RemoveFree(BlockHeader*) noexcept;
    [[nodiscard]] BlockHeader* FindBestFit(std::size_t) const noexcept;
    [[nodiscard]] Segment* FindSegment(const void*) const noexcept;
    [[nodiscard]] bool AddSegment(std::size_t) noexcept;
    [[nodiscard]] bool GrowProviderTop(std::size_t) noexcept;
    [[nodiscard]] void* AllocateFromTop(std::size_t) noexcept;
    [[nodiscard]] void* AllocateFromFree(BlockHeader*,std::size_t) noexcept;
    void RemoveSegmentFreeBlocks(Segment*) noexcept;
    [[nodiscard]] std::size_t CollectLocked() noexcept;
    [[nodiscard]] bool ResetLocked() noexcept;
};
} // namespace hulk::eor::havok
