#include "eor_havok_native_thread_memory.h"
#include "eor_havok_native_memory_context.h"

#include <array>
#include <atomic>
#include <cassert>
#include <cstring>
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
    // USA 0x824DB2E8 drains eight cached entries in 4+4 provider batches,
    // then inserts this entry: sixteen become nine, with eight released.
    void* extra = backend.Allocate(32u);
    assert(extra);
    for (void* block : blocks) {
        assert(memory.DeallocateChunk(block, 32u));
    }
    assert(memory.GetStatistics().cached_by_row[3] == 16u);
    assert(memory.DeallocateChunk(extra, 32u));

    const auto stats = memory.GetStatistics();
    assert(stats.flush_batches == 2u);
    assert(stats.released_blocks == 8u);
    assert(stats.cached_by_row[3] == 9u);
    assert(backend.GetStatistics().live_small_allocations == 9u);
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

void TestSourceWorkerStackAreaAndOverflowUnderflow() {
    NativeHavokBackend backend;
    {
        NativeHavokThreadMemory memory(backend);
        assert(memory.InstallCurrentThread());
        void* stack = memory.AllocateStackArea(32u * 1024u, 1u);
        assert(stack);
        assert(reinterpret_cast<std::uintptr_t>(stack) % 16u == 0u);
        auto* header = reinterpret_cast<const std::uint32_t*>(
            reinterpret_cast<const std::byte*>(stack) - 16u);
        assert(header[0] == 0x02345656u);
        assert(header[1] == 32u * 1024u);
        assert(header[2] == 1u);

        assert(memory.SetStackArea(stack, 32u * 1024u));
        assert(!memory.UninstallCurrentThread());
        const auto initial = memory.GetStackAreaState();
        assert(initial.current == reinterpret_cast<std::uintptr_t>(stack));
        assert(initial.previous_allocation == 0u);
        assert(initial.base == static_cast<std::uintptr_t>(-1));
        assert(initial.end == initial.current + 32u * 1024u);
        assert(initial.size_bytes == 32u * 1024u);

        assert(memory.OverflowStack(128u, 22u));
        const auto overflow = memory.GetStackAreaState();
        assert(overflow.base != initial.base);
        assert(overflow.current == overflow.base + 128u);
        assert(overflow.end == overflow.base + 4096u);
        assert(overflow.previous_allocation == overflow.base - 16u);
        std::array<std::uintptr_t, 2> saved{};
        std::memcpy(saved.data(),
            reinterpret_cast<const void*>(overflow.previous_allocation),
            sizeof(saved));
        assert(saved[0] == initial.current && saved[1] == initial.base);

        assert(memory.DeallocateStack(reinterpret_cast<void*>(overflow.base)));
        const auto restored = memory.GetStackAreaState();
        assert(restored.current == initial.current);
        assert(restored.base == initial.base);
        assert(restored.size_bytes == initial.size_bytes);
        // Literal source behavior: underflow does not restore +0x24/+0x2C.
        assert(restored.previous_allocation == overflow.previous_allocation);
        assert(restored.end == overflow.end);
        assert(memory.ActiveStackSegments() == 0u);
        assert(!memory.UnderflowStack());

        assert(memory.SetStackArea(nullptr, 0u));
        assert(memory.GetStackAreaState().current == 0u);
        assert(memory.GetStackAreaState().base ==
               static_cast<std::uintptr_t>(-1));
        assert(memory.DeallocateStackArea(stack));
        assert(!memory.DeallocateStackArea(stack));
        assert(memory.UninstallCurrentThread());
    }
    assert(backend.GetStatistics().live_small_allocations == 0u);
    assert(backend.GetStatistics().live_large_allocations == 0u);
}

void TestNestedStackUnderflowFailsClosedOnStaleEnd() {
    NativeHavokBackend backend;
    {
        NativeHavokThreadMemory memory(backend);
        assert(memory.InstallCurrentThread());
        void* stack = memory.AllocateStackArea(32u * 1024u, 1u);
        assert(stack && memory.SetStackArea(stack, 32u * 1024u));
        assert(memory.OverflowStack(128u, 22u));
        const auto outer = memory.GetStackAreaState();
        assert(memory.OverflowStack(5000u, 22u));
        const auto inner = memory.GetStackAreaState();
        assert(memory.DeallocateStack(reinterpret_cast<void*>(inner.base)));
        const auto after_inner = memory.GetStackAreaState();
        assert(after_inner.current == outer.current);
        assert(after_inner.base == outer.base);
        assert(after_inner.end == inner.end);
        // The source PPC body leaves the child end in +0x2C. Reusing that
        // end for the outer free would supply the wrong provider size.
        assert(!memory.DeallocateStack(reinterpret_cast<void*>(outer.base)));
        assert(memory.ActiveStackSegments() == 1u);
    }
    // The owner destructor releases the still-live outer segment and stack
    // allocation; no invalid guessed-size free is issued.
    assert(backend.GetStatistics().live_small_allocations == 0u);
    assert(backend.GetStatistics().live_large_allocations == 0u);
}

void TestDirectProviderMemoryClassRoundTrip() {
    NativeHavokBackend backend;
    NativeHavokThreadMemory memory(backend);
    assert(memory.InstallCurrentThread());

    // The original ThreadMemory row map is strict: exactly 8192 bytes uses
    // row 16/batch operations, while 8193 bytes reaches hkMemory's direct
    // allocateChunk/deallocateChunk pair with the caller's memory class.
    assert(NativeHavokThreadMemory::RowForBytes(8192u) == 16u);
    assert(NativeHavokThreadMemory::RowForBytes(8193u) == 17u);

    void* direct = memory.AllocateChunk(8193u, 26u);
    assert(direct);
    assert(backend.GetStatistics().live_large_allocations == 1u);
    assert(!memory.DeallocateChunk(direct, 8193u, 22u));
    assert(backend.GetStatistics().live_large_allocations == 1u);
    assert(memory.DeallocateChunk(direct, 8193u, 26u));
    assert(backend.GetStatistics().live_large_allocations == 0u);

    // Class zero remains the exact default for unclassified/native batch
    // clients and ordinary page backing.
    void* default_class = backend.Allocate(8193u);
    assert(default_class);
    assert(!backend.Free(default_class, 8193u, 1u));
    assert(backend.Free(default_class, 8193u, 0u));
    assert(memory.UninstallCurrentThread());
}

void TestStackBumpAllocationAndShrink() {
    NativeHavokBackend backend;
    NativeHavokThreadMemory memory(backend);
    assert(memory.InstallCurrentThread());
    void* stack = memory.AllocateStackArea(64u, 1u);
    assert(stack && memory.SetStackArea(stack, 64u));

    void* first = memory.AllocateStack(1u);
    void* second = memory.AllocateStack(16u);
    assert(first == stack);
    assert(second == static_cast<std::byte*>(stack) + 16u);
    auto state = memory.GetStackAreaState();
    assert(state.current == reinterpret_cast<std::uintptr_t>(stack) + 48u);

    assert(memory.ShrinkAllocatedStack(first, 0u));
    state = memory.GetStackAreaState();
    assert(state.current == reinterpret_cast<std::uintptr_t>(stack) + 16u);
    assert(memory.DeallocateStack(first));
    assert(memory.GetStackAreaState().current ==
           reinterpret_cast<std::uintptr_t>(stack));

    // 64 payload bytes cannot satisfy the 80-byte rounded stack request.
    void* overflow = memory.AllocateStack(64u);
    assert(overflow);
    state = memory.GetStackAreaState();
    assert(reinterpret_cast<std::uintptr_t>(overflow) == state.base);
    assert(state.current == state.base + 80u);
    assert(state.end == state.base + 4096u);
    assert(memory.DeallocateStack(overflow));
    state = memory.GetStackAreaState();
    assert(state.current == reinterpret_cast<std::uintptr_t>(stack));
    assert(state.base == static_cast<std::uintptr_t>(-1));
    assert(!memory.AllocateStack(1u));

    assert(memory.SetStackArea(nullptr, 0u));
    assert(memory.DeallocateStackArea(stack));
    assert(memory.UninstallCurrentThread());
    assert(backend.GetStatistics().live_small_allocations == 0u);
    assert(backend.GetStatistics().live_large_allocations == 0u);
}

struct RootStackErrorProbe {
    std::size_t calls = 0;
    std::uint32_t type = 0;
    std::uint32_t id = 0;
    std::int32_t line = 0;
    bool description_matches = false;
    bool file_matches = false;
};

bool CaptureRootStackError(void* context, std::uint32_t type,
    std::uint32_t id, const char* description, const char* file,
    std::int32_t line) noexcept {
    auto* probe = static_cast<RootStackErrorProbe*>(context);
    if (!probe || !description || !file) {
        return false;
    }
    ++probe->calls;
    probe->type = type;
    probe->id = id;
    probe->line = line;
    probe->description_matches =
        std::strcmp(description,
            "The system needs to use a local stack for simulation.\n"
            "You need to call hkThreadMemory::setStackArea() to set up a buffer "
            "for this stack. Failure to do this results in lots of heap "
            "allocations which can lead to large slowdowns.") == 0;
    probe->file_matches =
        std::strcmp(file, ".\\Memory\\hkThreadMemory.cpp") == 0;
    return true;
}

void TestRootThreadAllocatesOverflowWithoutExternalStackArea() {
    NativeHavokBackend backend;
    NativeHavokThreadMemory memory(backend);
    assert(memory.InstallCurrentThread());
    RootStackErrorProbe error_probe{};
    assert(memory.SetErrorReporter(&CaptureRootStackError, &error_probe));

    const auto initial = memory.GetStackAreaState();
    assert(initial.current == 0u);
    assert(initial.base == static_cast<std::uintptr_t>(-1));
    assert(initial.end == 0u);

    // USA onStackOverflow emits hkError::MESSAGE_ERROR (3), ID 0x02BEBA62,
    // for the missing external stack area, then still creates a class-22
    // overflow segment and returns its payload.
    void* root = memory.AllocateStack(64u);
    assert(root);
    assert(error_probe.calls == 1u);
    assert(error_probe.type == NativeHavokThreadMemory::kSourceMessageError);
    assert(error_probe.id ==
           NativeHavokThreadMemory::kMissingRootStackAreaErrorId);
    assert(error_probe.line == 301);
    assert(error_probe.description_matches && error_probe.file_matches);
    auto state = memory.GetStackAreaState();
    assert(reinterpret_cast<std::uintptr_t>(root) == state.base);
    assert(state.previous_allocation == state.base - 16u);
    assert(state.current == state.base + 80u);
    assert(state.end == state.base + 4096u);
    assert(memory.ActiveStackSegments() == 1u);

    void* next = memory.AllocateStack(16u);
    assert(next == static_cast<std::byte*>(root) + 80u);
    state = memory.GetStackAreaState();
    assert(state.current == reinterpret_cast<std::uintptr_t>(next) + 32u);

    // A root overflow segment is a real active stack area, not just a
    // one-shot allocation. Further bump allocations remain inside it.
    void* third = memory.AllocateStack(32u);
    assert(third == static_cast<std::byte*>(next) + 32u);
    state = memory.GetStackAreaState();
    assert(state.current == reinterpret_cast<std::uintptr_t>(third) + 48u);
    assert(memory.ShrinkAllocatedStack(next, 8u));
    assert(memory.GetStackAreaState().current ==
           reinterpret_cast<std::uintptr_t>(next) + 16u);

    // Stack deallocation is LIFO. Only the deallocation of the segment base
    // invokes the original virtual underflow callback and returns class-22
    // storage to the thread allocator.
    assert(memory.DeallocateStack(third));
    assert(memory.GetStackAreaState().current ==
           reinterpret_cast<std::uintptr_t>(third));
    assert(memory.DeallocateStack(next));
    assert(memory.GetStackAreaState().current ==
           reinterpret_cast<std::uintptr_t>(next));
    assert(memory.DeallocateStack(root));
    state = memory.GetStackAreaState();
    assert(state.current == 0u);
    assert(state.base == static_cast<std::uintptr_t>(-1));
    assert(memory.ActiveStackSegments() == 0u);
    assert(memory.UninstallCurrentThread());

    const auto stats = backend.GetStatistics();
    assert(stats.live_small_allocations == 0u);
    assert(stats.live_large_allocations == 0u);
}

void TestUnalignedStackAreaSetMatchesSourceArithmetic() {
    NativeHavokBackend backend;
    NativeHavokThreadMemory memory(backend);
    assert(memory.InstallCurrentThread());
    alignas(16) std::array<std::byte, 256> storage{};
    void* unaligned = storage.data() + 3u;
    assert(memory.SetStackArea(unaligned, 64u));
    const auto state = memory.GetStackAreaState();
    const auto start = reinterpret_cast<std::uintptr_t>(unaligned);
    const auto remainder = start & 15u;
    const auto expected_current = (start - remainder) + 16u;
    const auto expected_end = expected_current - remainder + 64u;
    assert(state.current == expected_current);
    assert(state.end == expected_end);
    assert(state.base == static_cast<std::uintptr_t>(-1));
    assert(memory.SetStackArea(nullptr, 0u));
    assert(memory.UninstallCurrentThread());
}

void TestSourceThreadOwnerSwapAndReferenceCounts() {
    NativeHavokBackend backend;
    {
        NativeHavokThreadMemory root_owner(backend);
        NativeHavokThreadMemory worker_owner(backend);
        assert(root_owner.SourceReferenceCount() == 1u);
        assert(worker_owner.SourceReferenceCount() == 1u);

        assert(root_owner.InstallCurrentThread());
        assert(root_owner.SourceReferenceCount() == 2u);
        assert(NativeHavokThreadMemory::Current() == &root_owner);

        // An allocation remains owned by the detached root owner while the
        // job-local owner temporarily occupies the source TLS slot.
        void* const root_allocation = root_owner.AllocateChunk(32u);
        assert(root_allocation);

        assert(worker_owner.InstallCurrentThread());
        assert(NativeHavokThreadMemory::Current() == &worker_owner);
        assert(root_owner.SourceReferenceCount() == 1u);
        assert(worker_owner.SourceReferenceCount() == 2u);

        // A stale owner cannot clear the newer current owner.
        assert(!root_owner.UninstallCurrentThread());
        assert(NativeHavokThreadMemory::Current() == &worker_owner);

        assert(worker_owner.UninstallCurrentThread());
        assert(worker_owner.SourceReferenceCount() == 1u);
        assert(NativeHavokThreadMemory::Current() == nullptr);

        // The previous owner is not implicitly restored by the source setter.
        // Its caller may explicitly publish it again when its scope resumes.
        assert(root_owner.SourceReferenceCount() == 1u);
        assert(root_owner.InstallCurrentThread());
        assert(root_owner.SourceReferenceCount() == 2u);
        assert(NativeHavokThreadMemory::Current() == &root_owner);
        assert(root_owner.DeallocateChunk(root_allocation, 32u));

        // Setting the same pointer is an increment/decrement no-op in USA.
        assert(root_owner.InstallCurrentThread());
        assert(root_owner.SourceReferenceCount() == 2u);
        assert(root_owner.UninstallCurrentThread());
        assert(root_owner.SourceReferenceCount() == 1u);
        assert(NativeHavokThreadMemory::Current() == nullptr);
    }
    const auto stats = backend.GetStatistics();
    assert(stats.live_small_allocations == 0u);
    assert(stats.live_large_allocations == 0u);
}

void TestDestructorPreservesThreadAllocatorRowSizes() {
    NativeHavokBackend backend;
    {
        NativeHavokThreadMemory owner(backend);
        assert(owner.InstallCurrentThread());

        // raw request is 257 + 64 + 16 = 337 bytes. Thread-memory row
        // selection maps it to the 512-byte row (kSmallRowMaximum[11]).
        // A cache miss refills four 512-byte blocks. Since the backend's
        // >=512 boundary sends each directly to the heap, there are four live
        // large allocations: one returned to us and three cached for reuse.
        void* const aligned = owner.AllocateAligned(257u, 64u, 7u);
        assert(aligned);
        assert(reinterpret_cast<std::uintptr_t>(aligned) % 64u == 0u);
        const auto stats = backend.GetStatistics();
        assert(stats.live_small_allocations == 0u);
        assert(stats.live_large_allocations == 4u);
        // Deliberately leave the aligned allocation outstanding: teardown
        // flushes the three cached blocks and returns this last block through
        // the same 512-byte row before the backend reports zero allocations.
    }
    const auto stats = backend.GetStatistics();
    assert(stats.live_small_allocations == 0u);
    assert(stats.live_large_allocations == 0u);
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


void TestNativeRootOwnerRebindAfterWorkerScope() {
    hulk::eor::havok::NativeHavokMemoryContext context;
    assert(context.InstallRootThreadOwner());
    auto* const root_owner = context.RootThreadMemory();
    assert(root_owner);
    assert(root_owner->SourceReferenceCount() == 2u);
    assert(NativeHavokThreadMemory::Current() == root_owner);

    {
        hulk::eor::havok::NativeHavokWorkerJobMemoryScope worker(
            context.Backend());
        constexpr std::size_t kWorkerStackBytes = 32u * 1024u;
        assert(worker.Start(kWorkerStackBytes));
        assert(NativeHavokThreadMemory::Current() == &worker.Memory());
        assert(root_owner->SourceReferenceCount() == 1u);
        assert(worker.Memory().SourceReferenceCount() == 2u);

        assert(worker.Finish());
        assert(NativeHavokThreadMemory::Current() == nullptr);
        assert(root_owner->SourceReferenceCount() == 1u);
        assert(worker.Memory().SourceReferenceCount() == 1u);
    }

    // The source TLS setter does not auto-restore the old owner. The root
    // context explicitly republishes its retained owner after the job returns.
    assert(context.InstallRootThreadOwner());
    assert(context.RootThreadMemory() == root_owner);
    assert(root_owner->SourceReferenceCount() == 2u);
    assert(NativeHavokThreadMemory::Current() == root_owner);

    assert(context.UninstallRootThreadOwner());
    assert(NativeHavokThreadMemory::Current() == nullptr);
    assert(context.RootThreadMemory() == nullptr);
    const auto stats = context.Backend().GetStatistics();
    assert(stats.live_small_allocations == 0u);
    assert(stats.live_large_allocations == 0u);
}

void TestRecoveredWorkerJobMemoryScope() {
    NativeHavokBackend backend;
    {
        NativeHavokThreadMemory root_owner(backend);
        assert(root_owner.InstallCurrentThread());
        assert(root_owner.SourceReferenceCount() == 2u);
        hulk::eor::havok::NativeHavokWorkerJobMemoryScope scope(backend);
        constexpr std::size_t kWorkerStackBytes = 32u * 1024u;
        constexpr std::size_t kScratchBytes = 0x001E8480u; // USA caller literal

        assert(scope.Start(kWorkerStackBytes));
        assert(scope.Active());
        assert(NativeHavokThreadMemory::Current() == &scope.Memory());
        assert(scope.WorkerStack());
        assert(reinterpret_cast<std::uintptr_t>(scope.WorkerStack()) % 16u == 0u);
        assert(scope.SidecarCacheToken());

        std::array<std::uint32_t, 3> stack_header{};
        std::memcpy(stack_header.data(),
            static_cast<const std::byte*>(scope.WorkerStack()) - 16u,
            sizeof(stack_header));
        assert(stack_header[0] == 0x02345656u);
        assert(stack_header[1] == kWorkerStackBytes);
        assert(stack_header[2] ==
               hulk::eor::havok::NativeHavokWorkerJobMemoryScope::kWorkerStackMemoryClass);

        const auto stack_state = scope.Memory().GetStackAreaState();
        assert(stack_state.current ==
               reinterpret_cast<std::uintptr_t>(scope.WorkerStack()));
        assert(stack_state.end == stack_state.current + kWorkerStackBytes);
        assert(stack_state.base == static_cast<std::uintptr_t>(-1));

        assert(scope.EnsureScratchCapacity(kScratchBytes));
        assert(scope.ScratchBuffer());
        assert(reinterpret_cast<std::uintptr_t>(scope.ScratchBuffer()) % 16u == 0u);
        assert(scope.ScratchBytes() == kScratchBytes);
        const auto scratch_base =
            reinterpret_cast<std::uintptr_t>(scope.ScratchBuffer());
        assert(scope.ScratchCursor() == scratch_base);
        assert(scope.ScratchEnd() == scratch_base + kScratchBytes);
        assert(scope.ScratchReserveLimit() ==
               scratch_base + kScratchBytes - 32u);

        std::array<std::uint32_t, 3> scratch_header{};
        std::memcpy(scratch_header.data(),
            static_cast<const std::byte*>(scope.ScratchBuffer()) - 16u,
            sizeof(scratch_header));
        assert(scratch_header[0] == 0x02345656u);
        assert(scratch_header[1] == kScratchBytes);
        assert(scratch_header[2] ==
               hulk::eor::havok::NativeHavokWorkerJobMemoryScope::kScratchMemoryClass);

        // The same exact request is a no-op and retains pointer identity.
        void* const stable_scratch = scope.ScratchBuffer();
        assert(scope.EnsureScratchCapacity(kScratchBytes));
        assert(scope.ScratchBuffer() == stable_scratch);

        // The USA helper replaces a buffer for any different nonzero size,
        // including a shrink request.
        constexpr std::size_t kSmallerScratchBytes = kScratchBytes - 64u;
        assert(scope.EnsureScratchCapacity(kSmallerScratchBytes));
        assert(scope.ScratchBytes() == kSmallerScratchBytes);
        assert(scope.ScratchEnd() ==
               reinterpret_cast<std::uintptr_t>(scope.ScratchBuffer()) +
                   kSmallerScratchBytes);
        std::array<std::uint32_t, 3> smaller_header{};
        std::memcpy(smaller_header.data(),
            static_cast<const std::byte*>(scope.ScratchBuffer()) - 16u,
            sizeof(smaller_header));
        assert(smaller_header[1] == kSmallerScratchBytes);
        assert(smaller_header[2] ==
               hulk::eor::havok::NativeHavokWorkerJobMemoryScope::kScratchMemoryClass);

        // A larger request also replaces the prior buffer.
        assert(scope.EnsureScratchCapacity(kScratchBytes + 64u));
        assert(scope.ScratchBytes() == kScratchBytes + 64u);
        assert(scope.ScratchEnd() ==
               reinterpret_cast<std::uintptr_t>(scope.ScratchBuffer()) +
                   kScratchBytes + 64u);

        // A zero request releases both the scratch allocation and row-3 token
        // without releasing the worker stack or clearing the TLS owner.
        assert(scope.EnsureScratchCapacity(0u));
        assert(scope.ScratchBuffer() == nullptr);
        assert(scope.ScratchBytes() == 0u);
        assert(scope.SidecarCacheToken() == nullptr);
        assert(scope.WorkerStack() != nullptr);
        assert(NativeHavokThreadMemory::Current() == &scope.Memory());

        // Nonzero use after a zero release reacquires row 3 before class 26.
        assert(scope.EnsureScratchCapacity(kScratchBytes));
        assert(scope.SidecarCacheToken());
        assert(scope.ScratchBuffer());
        assert(scope.ScratchBytes() == kScratchBytes);

        assert(scope.Finish());
        assert(!scope.Active());
        assert(scope.Memory().SourceReferenceCount() == 1u);
        assert(root_owner.SourceReferenceCount() == 1u);
        assert(NativeHavokThreadMemory::Current() == nullptr);

        // The source pointer swap clears to null; it does not restore the root.
        assert(root_owner.InstallCurrentThread());
        assert(root_owner.SourceReferenceCount() == 2u);
        assert(root_owner.UninstallCurrentThread());
        assert(root_owner.SourceReferenceCount() == 1u);
        assert(NativeHavokThreadMemory::Current() == nullptr);
        assert(scope.WorkerStack() == nullptr);
        assert(scope.ScratchBuffer() == nullptr);
        assert(scope.SidecarCacheToken() == nullptr);
        assert(scope.Finish()); // idempotent teardown
    }
    const auto stats = backend.GetStatistics();
    assert(stats.live_small_allocations == 0u);
    assert(stats.live_large_allocations == 0u);
}


} // namespace

int main() {
    TestExactSourceRowsAndThresholds();
    TestFourBlockRefillAndLifoReuse();
    TestRetailSixteenEntryFlushPolicy();
    TestZeroCacheAndStrict8192Boundary();
    TestAlignedOwnedHeaderAndValidation();
    TestSourceWorkerStackAreaAndOverflowUnderflow();
    TestNestedStackUnderflowFailsClosedOnStaleEnd();
    TestStackBumpAllocationAndShrink();
    TestRootThreadAllocatesOverflowWithoutExternalStackArea();
    TestDirectProviderMemoryClassRoundTrip();
    TestUnalignedStackAreaSetMatchesSourceArithmetic();
    TestBindingIsPerThreadAndCrossThreadFree();
    TestDestructorPreservesThreadAllocatorRowSizes();
    TestSourceThreadOwnerSwapAndReferenceCounts();
    TestNativeRootOwnerRebindAfterWorkerScope();
    TestRecoveredWorkerJobMemoryScope();
    return 0;
}
