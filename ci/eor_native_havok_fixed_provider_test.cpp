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
using hulk::eor::havok::NativeHavokThreadMemory;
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
    assert(!provider.AcquireWholeRegion(1u,repeated));
    assert(provider.AvailableBytes()==0u);
    assert(!provider.ReleaseWholeRegion(region.size+16u));
    assert(provider.ReleaseWholeRegion(region.size));
    assert(provider.Ready());
    assert(provider.AvailableBytes()==0u);
    assert(!provider.ReleaseWholeRegion(region.size));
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
void TestProviderUpperBoundCallbacks(){
    alignas(4096) std::array<std::byte,8192> storage{};
    FixedRegionProvider provider(storage);
    std::size_t claimed=0;
    assert(provider.ClaimPrefix(provider.Base(),1024u,claimed));
    assert(provider.SetUpperOffset(4096u));
    assert(provider.ReportedUpperOffset()==4096u&&provider.AvailableBytes()==3072u);
    assert(!provider.SetUpperOffset(512u));
    assert(!provider.SetUpperOffset(8193u));
    assert(provider.ReportedUpperOffset()==4096u);
    assert(provider.SetUpperOffset(0u));
    assert(provider.ReportedUpperOffset()==0u&&provider.AvailableBytes()==7168u);
    FixedRegionProvider::Region region{};
    assert(!provider.AcquireWholeRegion(1u,region));
    assert(provider.ClaimPrefix(provider.Base(),8192u,claimed));
    assert(provider.ReleaseWholeRegion(8192u));
    assert(provider.ClaimPrefix(provider.Base(),0u,claimed));
    assert(provider.AcquireWholeRegion(8192u,region));
    assert(region.base==storage.data()&&region.size==8192u);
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

    // The root context installs one source-shaped thread owner over this
    // exact root backend; it must not create a second heap/provider.
    assert(context.InstallRootThreadOwner());
    auto* root_owner=context.RootThreadMemory();
    assert(root_owner&&NativeHavokThreadMemory::Current()==root_owner);
    void* direct=NativeHavokThreadMemory::AllocateCurrentThread(8193u,26u);
    assert(direct&&heap->GetStatistics().live_allocations==1u);
    assert(!NativeHavokThreadMemory::DeallocateCurrentThread(direct,8193u,22u));
    assert(NativeHavokThreadMemory::DeallocateCurrentThread(direct,8193u,26u));

    // The root thread begins without a caller-supplied stack area. The USA
    // error path still allocates a class-22 overflow segment and can unwind it.
    void* root_stack=root_owner->AllocateStack(64u);
    assert(root_stack&&root_owner->ActiveStackSegments()==1u);
    assert(root_owner->DeallocateStack(root_stack));
    assert(root_owner->ActiveStackSegments()==0u);
    assert(context.UninstallRootThreadOwner());
    assert(context.RootThreadMemory()==nullptr);
    assert(NativeHavokThreadMemory::Current()==nullptr);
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
void TestOwnedRootSurvivesContextAndStore(){
    std::shared_ptr<NativeHeap> heap;
    {
        NativeHavokMemoryContext context;
        heap=context.Heap();
        assert(context.UpperOffsetBytes()==NativeHavokMemoryContext::kUsableUpperOffset);
        assert(context.Store().SharedHeap()==heap);
        void* small=context.Backend().Allocate(64u);
        assert(small&&context.Backend().Free(small,64u));
    }
    // The provider owns the root until the last shared heap is destroyed.
    for(unsigned i=0;i<4;++i){
        void* p=heap->Allocate(4096u+i*16u);
        assert(p&&heap->UsableSize(p)>=4096u+i*16u);
        static_cast<std::byte*>(p)[0]=std::byte{0x5a};
        assert(heap->Free(p));
    }
    (void)heap->Collect();
    void* reused=heap->Allocate(8192u);
    assert(reused&&heap->Free(reused));
    assert(heap->Reset());
    reused=heap->Allocate(512u);
    assert(reused&&heap->Free(reused));
    (void)heap->Collect();
    heap.reset();
    bool rejected=false;
    try { (void)FixedRegionProvider::CreateOwned(0); }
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
    assert(!provider.AcquireWholeRegion(initial.reserved_bytes,initial_region));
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
    TestProviderUpperBoundCallbacks();
    TestNativeHeapUsesFixedProviderAndGrowsTopInPlace();
    TestNativeHavokMemoryContextSharesOneRootHeap();
    TestSharedHeapRetainsProviderAfterContextDestruction();
    TestOwnedRootSurvivesContextAndStore();return 0;
}
