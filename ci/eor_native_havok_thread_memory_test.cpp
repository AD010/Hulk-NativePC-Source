#include "eor_havok_native_thread_memory.h"

#include <array>
#include <atomic>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <thread>
#include <vector>

using hulk::eor::havok::NativeHavokBackend;
using hulk::eor::havok::NativeHavokThreadMemory;

namespace {
void TestExactSourceRowsAndThresholds() {
    assert(NativeHavokThreadMemory::RowForBytes(0u) == 0u);
    assert(NativeHavokThreadMemory::RowForBytes(1u) == 1u);
    assert(NativeHavokThreadMemory::RowForBytes(8u) == 1u);
    assert(NativeHavokThreadMemory::RowForBytes(9u) == 2u);
    assert(NativeHavokThreadMemory::RowForBytes(16u) == 2u);
    assert(NativeHavokThreadMemory::RowForBytes(17u) == 3u);
    assert(NativeHavokThreadMemory::RowForBytes(48u) == 4u);
    assert(NativeHavokThreadMemory::RowForBytes(49u) == 5u);
    assert(NativeHavokThreadMemory::RowForBytes(96u) == 6u);
    assert(NativeHavokThreadMemory::RowForBytes(160u) == 8u);
    assert(NativeHavokThreadMemory::RowForBytes(192u) == 9u);
    assert(NativeHavokThreadMemory::RowForBytes(256u) == 10u);
    assert(NativeHavokThreadMemory::RowForBytes(320u) == 11u);
    assert(NativeHavokThreadMemory::RowForBytes(512u) == 12u);
    assert(NativeHavokThreadMemory::RowForBytes(513u) == 13u);
    assert(NativeHavokThreadMemory::RowForBytes(1024u) == 13u);
    assert(NativeHavokThreadMemory::RowForBytes(1025u) == 14u);
    assert(NativeHavokThreadMemory::RowForBytes(2048u) == 14u);
    assert(NativeHavokThreadMemory::RowForBytes(2049u) == 15u);
    assert(NativeHavokThreadMemory::RowForBytes(4096u) == 15u);
    assert(NativeHavokThreadMemory::RowForBytes(4097u) == 16u);
    assert(NativeHavokThreadMemory::RowForBytes(8192u) == 16u);
    assert(NativeHavokThreadMemory::RowForBytes(8193u) ==
           NativeHavokThreadMemory::kCacheRowCount);
}

void TestFourBlockRefillAndLifoReuse() {
    NativeHavokBackend backend;
    NativeHavokThreadMemory memory(backend);
    assert(memory.InstallCurrentThread());
    assert(NativeHavokThreadMemory::Current() == &memory);

    std::array<void*, 4> blocks{};
    for (auto& block : blocks) {
        block = NativeHavokThreadMemory::AllocateCurrentThread(32u);
        assert(block);
    }
    auto stats = memory.GetStatistics();
    assert(stats.refill_batches == 1u);
    assert(stats.cached_by_row[3] == 0u);
    assert(stats.cache_hits == 3u);

    for (void* block : blocks) {
        assert(NativeHavokThreadMemory::DeallocateCurrentThread(block, 32u));
    }
    stats = memory.GetStatistics();
    assert(stats.cached_by_row[3] == 4u);

    // Source free-list rows are intrusive LIFO lists.
    assert(memory.AllocateChunk(32u) == blocks[3]);
    assert(memory.AllocateChunk(32u) == blocks[2]);
    assert(memory.AllocateChunk(32u) == blocks[1]);
    assert(memory.AllocateChunk(32u) == blocks[0]);
    assert(memory.DeallocateChunk(blocks[0], 32u));
    assert(memory.DeallocateChunk(blocks[1], 32u));
    assert(memory.DeallocateChunk(blocks[2], 32u));
    assert(memory.DeallocateChunk(blocks[3], 32u));

    assert(memory.UninstallCurrentThread());
    assert(NativeHavokThreadMemory::Current() == nullptr);
    assert(backend.GetStatistics().live_small_allocations == 0u);
}

void TestRetailSixteenEntryFlushPolicy() {
    NativeHavokBackend backend;
    NativeHavokThreadMemory memory(backend);

    std::array<void*, 16> blocks{};
    for (auto& block : blocks) {
        block = memory.AllocateChunk(32u);
        assert(block);
    }
    // An independent main-provider block is the seventeenth returned chunk.
    void* extra = backend.Allocate(32u);
    assert(extra);
    for (void* block : blocks) {
        assert(memory.DeallocateChunk(block, 32u));
    }
    assert(memory.GetStatistics().cached_by_row[3] == 16u);
    assert(memory.DeallocateChunk(extra, 32u));

    const auto stats = memory.GetStatistics();
    assert(stats.flush_batches == 1u);
    assert(stats.cached_by_row[3] == 13u);
    assert(backend.GetStatistics().live_small_allocations == 13u);
    assert(memory.ReleaseCachedMemory());
    assert(backend.GetStatistics().live_small_allocations == 0u);
}

void TestZeroCacheAndStrict8192Boundary() {
    NativeHavokBackend backend;
    NativeHavokThreadMemory uncached(backend, 0u);

    void* small = uncached.AllocateChunk(64u);
    assert(small);
    assert(uncached.DeallocateChunk(small, 64u));
    assert(backend.GetStatistics().live_small_allocations == 0u);

    void* at_limit = uncached.AllocateChunk(8192u);
    assert(at_limit);
    assert(uncached.GetStatistics().cached_by_row[16] == 0u);
    assert(uncached.DeallocateChunk(at_limit, 8192u));
    assert(backend.GetStatistics().live_large_allocations == 0u);

    void* above_limit = uncached.AllocateChunk(8193u);
    assert(above_limit);
    assert(uncached.DeallocateChunk(above_limit, 8193u));
    assert(backend.GetStatistics().live_large_allocations == 0u);
}

void TestAlignedOwnedHeaderAndValidation() {
    NativeHavokBackend backend;
    NativeHavokThreadMemory memory(backend);
    assert(memory.InstallCurrentThread());

    void* aligned = memory.AllocateAligned(137u, 32u, 7u);
    assert(aligned);
    assert(reinterpret_cast<std::uintptr_t>(aligned) % 32u == 0u);
    assert(memory.DeallocateAligned(aligned));
    assert(!memory.DeallocateAligned(aligned));
    assert(memory.ReleaseCachedMemory());
    assert(memory.UninstallCurrentThread());
    assert(backend.GetStatistics().live_small_allocations == 0u);
}

void TestBindingIsPerThreadAndCrossThreadFree() {
    NativeHavokBackend backend;
    NativeHavokThreadMemory main_memory(backend);
    assert(main_memory.InstallCurrentThread());
    assert(NativeHavokThreadMemory::Current() == &main_memory);
    void* allocation = main_memory.AllocateChunk(32u);
    assert(allocation);

    std::atomic<bool> worker_passed{false};
    std::thread worker([&] {
        NativeHavokThreadMemory worker_memory(backend);
        const bool installed = worker_memory.InstallCurrentThread();
        const bool owns_tls =
            installed && NativeHavokThreadMemory::Current() == &worker_memory;
        const bool freed = owns_tls && worker_memory.DeallocateChunk(allocation, 32u);
        const bool detached = worker_memory.UninstallCurrentThread();
        worker_passed.store(owns_tls && freed && detached &&
                            NativeHavokThreadMemory::Current() == nullptr,
                            std::memory_order_release);
    });
    worker.join();

    assert(worker_passed.load(std::memory_order_acquire));
    // The main thread's TLS binding was not overwritten by the worker.
    assert(NativeHavokThreadMemory::Current() == &main_memory);
    assert(main_memory.UninstallCurrentThread());
    assert(backend.GetStatistics().live_small_allocations == 0u);

    NativeHavokThreadMemory clamped(backend, 0xFFFFFFFFu);
    assert(clamped.MaxCachedBlocksPerRow() == 0xFFFFu);
}

} // namespace

int main() {
    TestExactSourceRowsAndThresholds();
    TestFourBlockRefillAndLifoReuse();
    TestRetailSixteenEntryFlushPolicy();
    TestZeroCacheAndStrict8192Boundary();
    TestAlignedOwnedHeaderAndValidation();
    TestBindingIsPerThreadAndCrossThreadFree();
    return 0;
}
