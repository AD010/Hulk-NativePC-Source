#include "eor_havok_native_backend.h"
#include "eor_havok_native_packfile_image.h"

#include <algorithm>

#include <array>
#include <algorithm>
#include <atomic>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <random>
#include <thread>
#include <vector>

using hulk::eor::havok::NativeHavokBackend;

namespace {
void TestRecycleSortUsesHeapPageAddresses() {
    struct FakePage { void* heap_storage = nullptr; };
    std::array<FakePage,3> pages{};
    std::array<std::byte,3> storage{};
    pages[0].heap_storage=&storage[2];
    pages[1].heap_storage=&storage[0];
    pages[2].heap_storage=&storage[1];
    std::array<FakePage*,3> order{&pages[0],&pages[1],&pages[2]};
    std::sort(order.begin(),order.end(),
        [](const FakePage* lhs,const FakePage* rhs) {
            return hulk::eor::havok::native_havok_backend_detail::
                PageStorageAddressLess(*lhs,*rhs);
        });
    // Wrapper addresses are in order 0,1,2; source heap-page addresses
    // deliberately map them to 2,0,1. The source comparator must yield 1,2,0.
    assert(order[0]==&pages[1]);
    assert(order[1]==&pages[2]);
    assert(order[2]==&pages[0]);
}

void TestPoolSlotAndStrideAliases() {
    assert(NativeHavokBackend::PoolSlotFor(0u) == 0u);
    assert(NativeHavokBackend::PoolSlotFor(1u) == 1u);
    assert(NativeHavokBackend::PoolSlotFor(240u) == 15u);
    assert(NativeHavokBackend::PoolSlotFor(256u) == 16u);
    assert(NativeHavokBackend::PoolSlotFor(511u) == 32u);
    assert(NativeHavokBackend::PoolSlotFor(512u) == 33u);
    assert(NativeHavokBackend::PoolSlotFor(
        (std::numeric_limits<std::size_t>::max)()) == 33u);

    NativeHavokBackend backend;
    assert(backend.GetStatistics().pool_count == 19u);

    // Source constructor 0x828EC520 initializes 33 slots in this order:
    // explicit 512/256/tiny descriptors first, then descending 16-byte sizes.
    // Equal strides alias the FIRST descriptor and retain its page policy.
    struct ExpectedPool {
        std::size_t unique_index;
        std::size_t stride;
        std::size_t alignment;
        std::size_t initial_page_bytes;
        std::size_t minimum_page_bytes;
    };
    constexpr std::array<ExpectedPool, NativeHavokBackend::kPoolSlots> expected{{
        {2u,4u,4u,256u,4096u},
        {18u,16u,16u,4096u,4096u},
        {17u,32u,16u,4096u,4096u},
        {16u,48u,16u,4096u,4096u},
        {15u,64u,32u,4096u,4112u},
        {14u,96u,32u,4096u,4112u},
        {14u,96u,32u,4096u,4112u},
        {13u,128u,32u,4096u,4112u},
        {13u,128u,32u,4096u,4112u},
        {12u,160u,32u,4096u,4112u},
        {12u,160u,32u,4096u,4112u},
        {11u,192u,32u,4096u,4112u},
        {11u,192u,32u,4096u,4112u},
        {10u,224u,32u,4096u,4112u},
        {10u,224u,32u,4096u,4112u},
        {1u,256u,32u,32768u,4112u},
        {1u,256u,32u,32768u,4112u},
        {9u,288u,32u,4608u,4112u},
        {9u,288u,32u,4608u,4112u},
        {8u,320u,32u,5120u,4112u},
        {8u,320u,32u,5120u,4112u},
        {7u,352u,32u,5632u,4112u},
        {7u,352u,32u,5632u,4112u},
        {6u,384u,32u,6144u,4112u},
        {6u,384u,32u,6144u,4112u},
        {5u,416u,32u,6656u,4112u},
        {5u,416u,32u,6656u,4112u},
        {4u,448u,32u,7168u,4112u},
        {4u,448u,32u,7168u,4112u},
        {3u,480u,32u,7680u,4112u},
        {3u,480u,32u,7680u,4112u},
        {0u,512u,128u,65536u,4208u},
        {0u,512u,128u,65536u,4208u}
    }};
    for (std::size_t slot = 0; slot < expected.size(); ++slot) {
        const auto actual = backend.DescribePoolSlot(slot);
        assert(actual.unique_pool_index == expected[slot].unique_index);
        assert(actual.stride == expected[slot].stride);
        assert(actual.alignment == expected[slot].alignment);
        assert(actual.initial_page_bytes == expected[slot].initial_page_bytes);
        assert(actual.minimum_page_bytes == expected[slot].minimum_page_bytes);
    }
    void* zero = backend.Allocate(0u);
    assert(zero && reinterpret_cast<std::uintptr_t>(zero) % 4u == 0u);
    assert(backend.Free(zero, 0u));
    void* a = backend.Allocate(240u);
    void* b = backend.Allocate(256u);
    assert(a && b && a != b);
    assert(reinterpret_cast<std::uintptr_t>(a) % 32u == 0u);
    assert(reinterpret_cast<std::uintptr_t>(b) % 32u == 0u);
    assert(backend.Free(a, 240u));
    assert(backend.Free(b, 256u));

    // 240- and 256-byte source descriptors have the same 256-byte stride and
    // the original constructor aliases them to one pool descriptor.
    assert(backend.Allocate(240u) == b);
    assert(backend.Free(b, 240u));

    void* c = backend.Allocate(80u);
    void* d = backend.Allocate(96u);
    assert(c && d && c != d);
    assert(backend.Free(c, 80u));
    assert(backend.Free(d, 96u));
    // 80 and 96 also share the same 96-byte aligned stride.
    assert(backend.Allocate(96u) == d);
    assert(backend.Free(d, 80u));
    assert(backend.Reset());
}

void TestFreeValidationAndReset() {
    NativeHavokBackend backend;
    void* value = backend.Allocate(16u);
    assert(value);
    assert(!backend.Reset());
    assert(!backend.Free(value, 32u));
    assert(backend.Free(value, 16u));
    assert(!backend.Free(value, 16u));

    void* large = backend.Allocate(512u);
    assert(large);
    assert(backend.GetStatistics().live_large_allocations == 1u);
    assert(!backend.Free(static_cast<std::byte*>(large) + 16u, 512u));
    assert(!backend.Reset());
    assert(backend.Free(large, 512u));
    assert(backend.Reset());

    const auto stats = backend.GetStatistics();
    assert(stats.active_pages == 0u && stats.spare_pages == 0u);
    assert(stats.live_small_allocations == 0u);
    assert(stats.live_large_allocations == 0u);
}

void TestSparePageRecycleAndReuse() {
    NativeHavokBackend backend;
    constexpr std::size_t count = 300u;
    std::vector<void*> blocks;
    blocks.reserve(count);
    for (std::size_t i = 0; i < count; ++i) {
        void* p = backend.Allocate(64u);
        assert(p);
        assert(reinterpret_cast<std::uintptr_t>(p) % 32u == 0u);
        blocks.push_back(p);
    }
    const auto full = backend.GetStatistics();
    assert(full.active_pages >= 3u);
    assert(full.live_small_allocations == count);

    for (void* p : blocks) {
        assert(backend.Free(p, 64u));
    }
    assert(backend.GetStatistics().live_small_allocations == 0u);
    const auto moved = backend.RecycleEmptyPages();
    assert(moved == full.active_pages);
    const auto recycled = backend.GetStatistics();
    assert(recycled.active_pages == 0u);
    assert(recycled.spare_pages == full.active_pages);

    std::vector<void*> again;
    again.reserve(count);
    for (std::size_t i = 0; i < count; ++i) {
        void* p = backend.Allocate(64u);
        assert(p);
        again.push_back(p);
    }
    const auto reused = backend.GetStatistics();
    assert(reused.active_pages == full.active_pages);
    assert(reused.spare_pages == 0u);
    assert(reused.live_small_allocations == count);
    for (void* p : again) assert(backend.Free(p, 64u));
    assert(backend.Reset());
}

void TestGlobalLifoAcrossActivePages() {
    NativeHavokBackend backend;
    constexpr std::size_t count = 180u;
    std::vector<void*> blocks;
    blocks.reserve(count);
    for (std::size_t i = 0u; i < count; ++i) {
        void* memory = backend.Allocate(64u);
        assert(memory);
        blocks.push_back(memory);
    }
    assert(backend.GetStatistics().active_pages >= 2u);

    void* first_page_block = blocks.front();
    void* current_page_block = blocks.back();
    assert(backend.Free(first_page_block, 64u));
    assert(backend.Free(current_page_block, 64u));

    // The original backend uses one pool-wide LIFO free list. It must return
    // the most recently freed block even when it belongs to another page.
    assert(backend.Allocate(64u) == current_page_block);
    assert(backend.Allocate(64u) == first_page_block);

    assert(backend.Free(current_page_block, 64u));
    assert(backend.Free(first_page_block, 64u));
    for (std::size_t i = 1u; i + 1u < blocks.size(); ++i) {
        assert(backend.Free(blocks[i], 64u));
    }
    assert(backend.GetStatistics().live_small_allocations == 0u);
    assert(backend.RecycleEmptyPages() >= 2u);
    assert(backend.Reset());
}

void TestCollectorConvertsCurrentBumpTailToGlobalFreeSlots() {
    NativeHavokBackend backend;
    void* first = backend.Allocate(64u);
    assert(first);
    const auto before = backend.GetStatistics();
    assert(before.active_pages == 1u);

    // Collection invalidates the current-page bump cursor. Its untouched tail
    // is inserted into the pool-wide free list and is reused before a new page
    // can be requested.
    assert(backend.RecycleEmptyPages() == 0u);
    void* second = backend.Allocate(64u);
    void* third = backend.Allocate(64u);
    assert(second && third && second != first && third != second);
    assert(reinterpret_cast<std::uintptr_t>(second) -
           reinterpret_cast<std::uintptr_t>(first) == 64u);
    assert(reinterpret_cast<std::uintptr_t>(third) -
           reinterpret_cast<std::uintptr_t>(second) == 64u);

    assert(backend.Free(first, 64u));
    assert(backend.Free(second, 64u));
    assert(backend.Free(third, 64u));
    assert(backend.Reset());
}

void TestSharedNativeHeapWithPackfileStore() {
    auto shared_heap = std::make_shared<hulk::eor::havok::NativeHeap>();
    NativeHavokBackend backend(shared_heap);
    hulk::eor::havok::NativeHavokStore store(shared_heap);
    assert(backend.Heap() == store.SharedHeap());

    void* small = backend.Allocate(64u);
    assert(small);
    assert(store.GetStatistics().live_allocations == 1u);
    assert(backend.Free(small, 64u));
    assert(backend.Reset());
    assert(store.GetStatistics().live_allocations == 0u);
}

void TestConcurrentPoolAndLargeAllocations() {
    NativeHavokBackend backend;
    std::atomic<unsigned> failures{0u};
    constexpr unsigned thread_count = 6u;
    constexpr unsigned iterations = 1200u;
    std::array<std::thread, thread_count> threads;

    for (unsigned t = 0; t < thread_count; ++t) {
        threads[t] = std::thread([t, &backend, &failures] {
            std::mt19937 rng(0x510241u + t);
            for (unsigned i = 0; i < iterations; ++i) {
                const std::size_t size = (rng() % 5u == 0u)
                    ? 512u + (rng() % 4096u)
                    : 1u + (rng() % 511u);
                void* memory = backend.Allocate(size);
                if (!memory) {
                    failures.fetch_add(1u, std::memory_order_relaxed);
                    continue;
                }
                if (size < 512u) {
                    if (reinterpret_cast<std::uintptr_t>(memory) % 4u != 0u) {
                        failures.fetch_add(1u, std::memory_order_relaxed);
                    }
                } else if (backend.Heap()->UsableSize(memory) < size) {
                    failures.fetch_add(1u, std::memory_order_relaxed);
                }
                if (!backend.Free(memory, size)) {
                    failures.fetch_add(1u, std::memory_order_relaxed);
                }
            }
        });
    }
    for (auto& thread : threads) thread.join();
    assert(failures.load(std::memory_order_relaxed) == 0u);
    const auto stats = backend.GetStatistics();
    assert(stats.live_small_allocations == 0u);
    assert(stats.live_large_allocations == 0u);
    assert(backend.Reset());
}
}

int main() {
    TestRecycleSortUsesHeapPageAddresses();
    TestPoolSlotAndStrideAliases();
    TestFreeValidationAndReset();
    TestSparePageRecycleAndReuse();
    TestGlobalLifoAcrossActivePages();
    TestCollectorConvertsCurrentBumpTailToGlobalFreeSlots();
    TestSharedNativeHeapWithPackfileStore();
    TestConcurrentPoolAndLargeAllocations();
    return 0;
}
