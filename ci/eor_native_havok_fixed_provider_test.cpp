#include "eor_havok_native_heap.h"
#include "eor_havok_native_memory_context.h"
#include "eor_havok_native_backend.h"
#include "eor_havok_native_packfile_image.h"
#include <array>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <stdexcept>
#include <vector>
using hulk::eor::havok::FixedRegionProvider;
using hulk::eor::havok::NativeHeap;
using hulk::eor::havok::NativeHavokMemoryContext;
namespace {
void TestConstructorAndMinimumQuery(){
    alignas(4096) std::array<std::byte,16384> storage{};
    FixedRegionProvider provider(storage);
    assert(provider.Ready()&&provider.SourceFlags()==0x8000u);
    assert(reinterpret_cast<std::uintptr_t>(provider.Base())%16u==0u);
    assert(provider.Capacity()==storage.size()&&provider.AvailableBytes()==storage.size());
    assert(provider.ReportedUpperOffset()==0u);
    assert(provider.MinimumAvailable(64u)==storage.size());
    assert(provider.MinimumAvailable(storage.size()+1u)==storage.size()+1u);
}
void TestWholeRegionAcquireAndExactRelease(){
    alignas(4096) std::array<std::byte,8192> storage{};
    FixedRegionProvider provider(storage);
    assert(provider.SetUpperOffset(4096u)&&provider.ReportedUpperOffset()==4096u);
    assert(provider.MinimumAvailable(8192u)==8192u);
    FixedRegionProvider::Region region{};
    assert(provider.AcquireWholeRegion(4096u,region));
    assert(region.base==provider.Base()&&region.size==4096u&&provider.AvailableBytes()==0u);
    FixedRegionProvider::Region repeated{};
    assert(provider.AcquireWholeRegion(1u,repeated));
    assert(repeated.base==region.base&&repeated.size==region.size);
    assert(provider.AvailableBytes()==0u);
    assert(!provider.ReleaseWholeRegion(region.size+16u));
    assert(provider.ReleaseWholeRegion(region.size));
    assert(provider.Ready());
    assert(!provider.AcquireWholeRegion(1u,repeated));
}
void TestPrefixClaimAndUpperCursor(){
    alignas(4096) std::array<std::byte,8192> storage{};
    FixedRegionProvider provider(storage);
    std::size_t claimed=0;
    assert(provider.ClaimPrefix(provider.Base(),1024u,claimed));
    assert(claimed==1024u&&provider.AvailableBytes()==7168u);
    assert(provider.ClaimPrefix(provider.Base(),512u,claimed));
    assert(claimed==512u&&provider.AvailableBytes()==7680u);
    assert(provider.ClaimPrefix(provider.Base(),1024u,claimed));
    assert(claimed==1024u&&provider.AvailableBytes()==7168u);
    assert(!provider.ClaimPrefix(provider.Base()+16u,2048u,claimed)&&claimed==0u);
    assert(provider.SetUpperOffset(2048u)&&provider.AvailableBytes()==1024u);
    assert(!provider.SetUpperOffset(512u)&&provider.ReportedUpperOffset()==2048u);
    assert(provider.SetUpperOffset(0u)&&provider.ReportedUpperOffset()==0u);
    assert(provider.AvailableBytes()==7168u);
    assert(provider.SetUpperOffset(8192u));
    assert(provider.ClaimPrefix(provider.Base(),4096u,claimed));
    assert(claimed==4096u&&provider.AvailableBytes()==4096u);
}
void TestInvalidRanges(){
    std::array<std::byte,15> too_small{};
    bool rejected=false;
    try { FixedRegionProvider invalid(too_small); }
    catch(const std::invalid_argument&) { rejected=true; }
    assert(rejected);
}
void TestNativeHavokMemoryContextSharesOneRootHeap(){
    std::vector<std::byte> root(NativeHavokMemoryContext::kRootMemoryBytes);
    NativeHavokMemoryContext context(root);
    const auto heap=context.Heap();
    assert(heap);
    assert(context.UpperOffsetBytes()==NativeHavokMemoryContext::kUsableUpperOffset);
    assert(context.AvailableBytes()==NativeHavokMemoryContext::kUsableUpperOffset);
    assert(context.Backend().Heap()==heap);
    assert(context.Store().SharedHeap()==heap);

    void* small=context.Backend().Allocate(64u);
    assert(small);
    const auto pools=context.Backend().GetStatistics();
    assert(pools.live_small_allocations==1u&&pools.active_pages==1u);
    assert(heap->GetStatistics().segment_count==1u);
    assert(context.Backend().Free(small,64u));
    assert(context.Backend().Reset());
    assert(heap->GetStatistics().live_allocations==0u);
    assert(heap->Collect()>=NativeHavokMemoryContext::kMinimumPoolPageBytes);
    assert(heap->GetStatistics().segment_count==0u);
}
void TestSharedHeapRetainsProviderAfterContextDestruction(){
    std::vector<std::byte> root(NativeHavokMemoryContext::kRootMemoryBytes);
    std::shared_ptr<NativeHeap> heap;
    {
        NativeHavokMemoryContext context(root);
        heap=context.Heap();
    }
    // Packfile images also retain this heap after their store is destroyed.
    void* allocation=heap->Allocate(2048u);
    assert(allocation);
    assert(heap->Free(allocation));
    assert(heap->Collect()>0u);
    heap.reset();

    alignas(4096) std::array<std::byte,8192> storage{};
    auto provider=std::make_shared<FixedRegionProvider>(storage);
    std::weak_ptr<FixedRegionProvider> lifetime=provider;
    {
        NativeHeap owned(provider);
        provider.reset();
        assert(!lifetime.expired());
        assert(owned.Allocate(512u));
    }
    assert(lifetime.expired());
    bool rejected=false;
    try { NativeHeap invalid(std::shared_ptr<FixedRegionProvider>{}); }
    catch(const std::invalid_argument&) { rejected=true; }
    assert(rejected);
}
void TestNativeHeapUsesFixedProviderAndGrowsTopInPlace(){
    alignas(4096) std::array<std::byte,16384> storage{};
    FixedRegionProvider provider(storage);
    assert(provider.SetUpperOffset(4096u));
    NativeHeap heap(provider);
    void* first=heap.Allocate(3000u);assert(first);
    const auto initial=heap.GetStatistics();
    assert(initial.segment_count==1u&&initial.live_allocations==1u&&initial.reserved_bytes==4096u);
    FixedRegionProvider::Region initial_region{};
    assert(provider.AcquireWholeRegion(initial.reserved_bytes,initial_region));
    assert(initial_region.base==provider.Base()&&initial_region.size==initial.reserved_bytes);
    assert(provider.AvailableBytes()==0u);
    assert(provider.SetUpperOffset(8192u));
    void* second=heap.Allocate(4000u);assert(second&&second!=first);
    const auto grown=heap.GetStatistics();
    assert(grown.segment_count==1u&&grown.live_allocations==2u);
    assert(grown.reserved_bytes>initial.reserved_bytes);
    assert(heap.UsableSize(first)>=3000u&&heap.UsableSize(second)>=4000u);
    assert(reinterpret_cast<std::uintptr_t>(first)>=reinterpret_cast<std::uintptr_t>(storage.data()));
    assert(reinterpret_cast<std::uintptr_t>(second)+heap.UsableSize(second)<=
           reinterpret_cast<std::uintptr_t>(storage.data()+storage.size()));
    assert(heap.Free(first)&&heap.Free(second));
    (void)heap.Collect();
    const auto empty=heap.GetStatistics();
    assert(empty.segment_count==0u&&empty.reserved_bytes==0u&&!empty.has_top_chunk);
    FixedRegionProvider::Region again{};
    assert(!provider.AcquireWholeRegion(1u,again));
}
}
int main(){
    TestConstructorAndMinimumQuery();TestWholeRegionAcquireAndExactRelease();
    TestPrefixClaimAndUpperCursor();TestInvalidRanges();
    TestNativeHeapUsesFixedProviderAndGrowsTopInPlace();
    TestNativeHavokMemoryContextSharesOneRootHeap();
    TestSharedHeapRetainsProviderAfterContextDestruction();return 0;
}
