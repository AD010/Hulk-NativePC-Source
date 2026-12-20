#include "eor_havok_native_heap.h"
#include <array>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <stdexcept>
using hulk::eor::havok::FixedRegionProvider;
using hulk::eor::havok::NativeHeap;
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
void TestClaimedRegionViewAndExactRelease(){
    alignas(4096) std::array<std::byte,8192> storage{};
    FixedRegionProvider provider(storage);
    assert(provider.SetUpperOffset(4096u)&&provider.ReportedUpperOffset()==4096u);
    assert(provider.MinimumAvailable(8192u)==8192u);
    FixedRegionProvider::Region region{};
    assert(!provider.GetClaimedRegion(1u,region));
    std::size_t claimed=0;
    assert(provider.ClaimPrefix(provider.Base(),4096u,claimed)&&claimed==4096u);
    assert(provider.GetClaimedRegion(4096u,region));
    assert(region.base==provider.Base()&&region.size==4096u&&provider.AvailableBytes()==0u);
    FixedRegionProvider::Region repeated{};
    assert(provider.GetClaimedRegion(1u,repeated));
    assert(repeated.base==region.base&&repeated.size==region.size);
    assert(provider.AvailableBytes()==0u);
    assert(!provider.ReleaseWholeRegion(region.size+16u));
    assert(provider.ReleaseWholeRegion(region.size));
    assert(provider.Ready());
    assert(!provider.GetClaimedRegion(1u,repeated));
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
void TestNativeHeapUsesFixedProviderAndGrowsTopInPlace(){
    alignas(4096) std::array<std::byte,16384> storage{};
    FixedRegionProvider provider(storage);
    assert(provider.SetUpperOffset(4096u));
    FixedRegionProvider::Region unclaimed{};
    assert(!provider.GetClaimedRegion(1u,unclaimed));
    NativeHeap heap(provider);
    void* first=heap.Allocate(3000u);assert(first);
    const auto initial=heap.GetStatistics();
    assert(initial.segment_count==1u&&initial.live_allocations==1u&&initial.reserved_bytes>3000u);
    FixedRegionProvider::Region initial_region{};
    assert(provider.GetClaimedRegion(initial.reserved_bytes,initial_region));
    assert(initial_region.base==provider.Base()&&initial_region.size==initial.reserved_bytes);
    assert(provider.AvailableBytes()+initial.reserved_bytes==4096u);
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
    assert(!provider.GetClaimedRegion(1u,again));
}
}
int main(){
    TestConstructorAndMinimumQuery();TestClaimedRegionViewAndExactRelease();
    TestPrefixClaimAndUpperCursor();TestInvalidRanges();
    TestNativeHeapUsesFixedProviderAndGrowsTopInPlace();return 0;
}
