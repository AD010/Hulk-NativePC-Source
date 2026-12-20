#include "eor_havok_native_heap.h"
#include <array>
#include <atomic>
#include <algorithm>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <iterator>
#include <random>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <vector>
using hulk::eor::havok::NativeHeap;
namespace {
void TestSourceSizeClassBoundaries(){
    constexpr std::array<std::uint32_t,30> sizes{
        0x00000000u,0x000000ffu,0x00000100u,0x0000017fu,0x00000180u,
        0x000001ffu,0x00000200u,0x000002ffu,0x00000300u,0x000003ffu,
        0x00000400u,0x000005ffu,0x00000600u,0x000007ffu,0x00000800u,
        0x00000bffu,0x00000c00u,0x00000fffu,0x00001000u,0x000017ffu,
        0x00001800u,0x0000ffffu,0x00010000u,0x00017fffu,0x00018000u,
        0x007fffffu,0x00800000u,0x00c00000u,0x00ffffffu,0x01000000u
    };
    constexpr std::array<std::uint32_t,30> bins{
        0u,0u,0u,0u,1u,1u,2u,2u,3u,3u,
        4u,4u,5u,5u,6u,6u,7u,7u,8u,8u,
        9u,15u,16u,16u,17u,29u,30u,31u,31u,31u
    };
    for(std::size_t i=0;i<sizes.size();++i)
        assert(NativeHeap::SourceSizeClass(sizes[i])==bins[i]);
    assert(NativeHeap::SourceSizeClass((std::numeric_limits<std::size_t>::max)())==31u);
}
void TestOriginalEqualSizeDuplicateRing(){
    NativeHeap heap;
    constexpr std::size_t count=64u,request=4096u;
    std::vector<void*> original;original.reserve(count);
    for(std::size_t i=0;i<count;++i){
        void* memory=heap.Allocate(request);assert(memory);
        assert(heap.UsableSize(memory)>=request);
        original.push_back(memory);
    }
    std::unordered_set<void*> expected(original.begin(),original.end());
    assert(expected.size()==count);
    for(void* memory:original)assert(heap.Free(memory));
    std::vector<void*> reused;reused.reserve(count);
    for(std::size_t i=0;i<count;++i){
        void* memory=heap.Allocate(request);assert(memory);
        assert(memory==original[i]);
        assert(expected.erase(memory)==1u);
        reused.push_back(memory);
    }
    assert(expected.empty());
    for(void* memory:reused)assert(heap.Free(memory));
    const auto stats=heap.GetStatistics();
    assert(stats.live_allocations==0u&&stats.active_chunk_bytes==0u);
    (void)heap.Collect();
    assert(heap.GetStatistics().segment_count==0u);
}
void TestBasicAllocationAndReuse(){
    NativeHeap heap;
    void* a=heap.Allocate(1);void* b=heap.Allocate(240);void* c=heap.Allocate(511);
    assert(a&&b&&c&&a!=b&&b!=c&&a!=c);
    assert(reinterpret_cast<std::uintptr_t>(a)%16u==0u);
    assert(reinterpret_cast<std::uintptr_t>(b)%16u==0u);
    assert(reinterpret_cast<std::uintptr_t>(c)%16u==0u);
    assert(heap.UsableSize(a)>=1u&&heap.UsableSize(b)>=240u&&heap.UsableSize(c)>=511u);
    std::memset(a,0xA1,heap.UsableSize(a));
    std::memset(b,0xB2,heap.UsableSize(b));
    std::memset(c,0xC3,heap.UsableSize(c));
    assert(heap.Free(b));assert(!heap.Free(b));
    void* reused=heap.Allocate(224);assert(reused==b&&heap.UsableSize(reused)>=224u);
    assert(heap.Free(reused));assert(heap.Free(a));assert(heap.Free(c));
    const auto before=heap.GetStatistics();
    assert(before.live_allocations==0u&&before.active_chunk_bytes==0u&&before.segment_count!=0u);
    assert(heap.Collect()>=before.reserved_bytes);
    const auto after=heap.GetStatistics();
    assert(after.segment_count==0u&&after.reserved_bytes==0u&&after.indexed_free_blocks==0u);
    assert(!after.has_top_chunk);
}
void TestBoundaryTagCoalescing(){
    NativeHeap heap;
    void* first=heap.Allocate(1000);void* middle=heap.Allocate(1000);void* last=heap.Allocate(1000);
    assert(first&&middle&&last);assert(heap.Free(middle));assert(heap.Free(first));
    void* combined=heap.Allocate(1500);assert(combined==first);
    assert(heap.Free(combined));assert(heap.Free(last));assert(heap.Reset());
    assert(heap.GetStatistics().segment_count==0u);
}
void TestInvalidAndOverflowPointers(){
    NativeHeap heap;int foreign=7;
    assert(!heap.Free(&foreign));assert(heap.Free(nullptr));
    assert(heap.Allocate((std::numeric_limits<std::size_t>::max)())==nullptr);
    void* value=heap.Allocate(64);assert(value);
    auto* interior=static_cast<std::byte*>(value)+16;
    assert(heap.UsableSize(interior)==0u&&!heap.Free(interior));
    assert(heap.UsableSize(value)>=64u&&!heap.Reset());
    assert(heap.Free(value)&&heap.Reset());
}
void TestCollectKeepsLiveSegments(){
    NativeHeap heap;void* first=heap.Allocate(4000);void* second=heap.Allocate(4000);
    assert(first&&second&&first!=second);
    const auto before=heap.GetStatistics();
    assert(before.segment_count>=2u&&before.live_allocations==2u);
    assert(heap.Free(first));assert(heap.Collect()!=0u);
    const auto middle=heap.GetStatistics();
    assert(middle.live_allocations==1u&&middle.segment_count+1u==before.segment_count);
    assert(middle.active_chunk_bytes!=0u&&heap.UsableSize(second)>=4000u);
    assert(heap.Free(second));assert(heap.Collect()>=middle.reserved_bytes);
    assert(heap.GetStatistics().segment_count==0u);
}
void TestDeterministicFragmentation(){
    NativeHeap heap;
    struct Live{void* pointer;std::size_t requested;std::uint8_t marker;};
    std::unordered_map<std::uint32_t,Live> live;
    std::mt19937 rng(0x241510u);std::uint32_t next_id=1;
    for(unsigned step=0;step<12000;++step){
        const bool allocate=live.empty()||(live.size()<96u&&(rng()%100u)<61u);
        if(allocate){
            const std::size_t request=static_cast<std::size_t>(rng()%32768u);
            void* memory=heap.Allocate(request);assert(memory);
            assert(reinterpret_cast<std::uintptr_t>(memory)%NativeHeap::kAlignment==0u);
            const std::size_t usable=heap.UsableSize(memory);assert(usable>=request);
            const auto marker=static_cast<std::uint8_t>((next_id*73u)&0xFFu);
            std::memset(memory,marker,usable);
            assert(live.emplace(next_id++,Live{memory,request,marker}).second);
        }else{
            auto it=live.begin();std::advance(it,static_cast<std::ptrdiff_t>(rng()%live.size()));
            auto* bytes=static_cast<const std::uint8_t*>(it->second.pointer);
            const auto usable=heap.UsableSize(it->second.pointer);
            assert(usable>=it->second.requested);
            if(usable){assert(bytes[0]==it->second.marker);assert(bytes[usable-1u]==it->second.marker);}
            assert(heap.Free(it->second.pointer));live.erase(it);
        }
        if((step%251u)==0u){
            const auto stats=heap.GetStatistics();
            assert(stats.live_allocations==live.size());
            assert(stats.segment_count!=0u||live.empty());
        }
    }
    for(const auto& [id,item]:live){
        (void)id;const auto* bytes=static_cast<const std::uint8_t*>(item.pointer);
        const auto usable=heap.UsableSize(item.pointer);assert(usable>=item.requested);
        if(usable){assert(bytes[0]==item.marker);assert(bytes[usable-1u]==item.marker);}
        assert(heap.Free(item.pointer));
    }
    const auto before=heap.GetStatistics();
    assert(before.live_allocations==0u&&before.active_chunk_bytes==0u);
    (void)heap.Collect();const auto after=heap.GetStatistics();
    assert(after.segment_count==0u&&after.reserved_bytes==0u&&after.live_allocations==0u);
}
void TestConcurrentAllocation(){
    NativeHeap heap;std::atomic<unsigned> errors{0};
    constexpr unsigned kThreads=6,kIterations=2500;
    std::array<std::thread,kThreads> workers;
    for(unsigned thread=0;thread<kThreads;++thread){
        workers[thread]=std::thread([thread,&heap,&errors]{
            std::mt19937 rng(0x510000u+thread);
            for(unsigned i=0;i<kIterations;++i){
                const std::size_t request=static_cast<std::size_t>(rng()%8192u);
                void* memory=heap.Allocate(request);
                if(!memory){errors.fetch_add(1u,std::memory_order_relaxed);continue;}
                const std::size_t usable=heap.UsableSize(memory);
                if(usable<request||reinterpret_cast<std::uintptr_t>(memory)%16u!=0u)
                    errors.fetch_add(1u,std::memory_order_relaxed);
                else if(usable){
                    const auto marker=static_cast<unsigned char>(thread+i);
                    std::memset(memory,marker,usable);
                    const auto* data=static_cast<const unsigned char*>(memory);
                    if(data[0]!=marker||data[usable-1u]!=marker)
                        errors.fetch_add(1u,std::memory_order_relaxed);
                }
                if(!heap.Free(memory))errors.fetch_add(1u,std::memory_order_relaxed);
            }
        });
    }
    for(auto& worker:workers)worker.join();
    assert(errors.load(std::memory_order_relaxed)==0u);
    const auto stats=heap.GetStatistics();
    assert(stats.live_allocations==0u&&stats.active_chunk_bytes==0u);
    (void)heap.Collect();assert(heap.GetStatistics().segment_count==0u);
}
}
int main(){
    TestSourceSizeClassBoundaries();TestOriginalEqualSizeDuplicateRing();
    TestBasicAllocationAndReuse();TestBoundaryTagCoalescing();TestInvalidAndOverflowPointers();
    TestCollectKeepsLiveSegments();TestDeterministicFragmentation();TestConcurrentAllocation();
    return 0;
}
