#include "eor_havok_native_heap.h"
#include <algorithm>
#include <limits>
#include <new>
#include <utility>
#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <cstdlib>
#include <unistd.h>
#endif
namespace hulk::eor::havok {
namespace {
constexpr std::size_t kSegmentSlack=NativeHeap::kMinimumChunk;
constexpr std::size_t kMinimumRequest=NativeHeap::kMinimumChunk;
bool IsAligned(std::uintptr_t value,std::size_t alignment) noexcept {
    return (value&(alignment-1u))==0u;
}
}
NativeHeap::~NativeHeap() {
    std::lock_guard lock(mutex_);
    for(const auto& segment:segments_)
        if(segment&&segment->base)ReleasePages(segment->base);
    segments_.clear();free_root_=nullptr;top_=nullptr;free_block_count_=0;
}
std::size_t NativeHeap::PageSize() noexcept {
#if defined(_WIN32)
    SYSTEM_INFO info{};GetSystemInfo(&info);
    return info.dwPageSize?static_cast<std::size_t>(info.dwPageSize):4096u;
#else
    const long value=sysconf(_SC_PAGESIZE);
    return value>0?static_cast<std::size_t>(value):4096u;
#endif
}
std::size_t NativeHeap::AlignUp(std::size_t value,std::size_t alignment) noexcept {
    if(!alignment||(alignment&(alignment-1u)))return 0;
    if(value>std::numeric_limits<std::size_t>::max()-(alignment-1u))return 0;
    return (value+alignment-1u)&~(alignment-1u);
}
std::byte* NativeHeap::AllocatePages(std::size_t bytes) noexcept {
#if defined(_WIN32)
    return static_cast<std::byte*>(VirtualAlloc(nullptr,bytes,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE));
#else
    void* memory=nullptr;
    if(posix_memalign(&memory,PageSize(),bytes)!=0)return nullptr;
    return static_cast<std::byte*>(memory);
#endif
}
void NativeHeap::ReleasePages(std::byte* base) noexcept {
    if(!base)return;
#if defined(_WIN32)
    (void)VirtualFree(base,0,MEM_RELEASE);
#else
    std::free(base);
#endif
}
std::uint32_t NativeHeap::PriorityFor(const BlockHeader* block) noexcept {
    std::uint64_t value=static_cast<std::uint64_t>(reinterpret_cast<std::uintptr_t>(block));
    value+=0x9E3779B97F4A7C15ull;
    value=(value^(value>>30u))*0xBF58476D1CE4E5B9ull;
    value=(value^(value>>27u))*0x94D049BB133111EBull;
    value^=value>>31u;
    return static_cast<std::uint32_t>(value^(value>>32u));
}
bool NativeHeap::Less(const BlockHeader* lhs,const BlockHeader* rhs) noexcept {
    if(lhs->size!=rhs->size)return lhs->size<rhs->size;
    return reinterpret_cast<std::uintptr_t>(lhs)<reinterpret_cast<std::uintptr_t>(rhs);
}
void NativeHeap::InitializeBlock(BlockHeader* block,std::size_t size,
    std::size_t previous_size,Segment* segment,std::uint32_t state) noexcept {
    block->size=size;block->previous_size=previous_size;block->segment=segment;
    block->left=nullptr;block->right=nullptr;block->parent=nullptr;
    block->priority=PriorityFor(block);block->state=state;
    block->magic=kHeaderMagic;block->reserved=0;
}
NativeHeap::BlockHeader* NativeHeap::NextBlock(BlockHeader* block) noexcept {
    return reinterpret_cast<BlockHeader*>(reinterpret_cast<std::byte*>(block)+block->size);
}
const NativeHeap::BlockHeader* NativeHeap::NextBlock(const BlockHeader* block) noexcept {
    return reinterpret_cast<const BlockHeader*>(reinterpret_cast<const std::byte*>(block)+block->size);
}
void NativeHeap::RotateLeft(BlockHeader* pivot) noexcept {
    BlockHeader* child=pivot->right;pivot->right=child->left;
    if(child->left)child->left->parent=pivot;
    child->parent=pivot->parent;
    if(!pivot->parent)free_root_=child;
    else if(pivot==pivot->parent->left)pivot->parent->left=child;
    else pivot->parent->right=child;
    child->left=pivot;pivot->parent=child;
}
void NativeHeap::RotateRight(BlockHeader* pivot) noexcept {
    BlockHeader* child=pivot->left;pivot->left=child->right;
    if(child->right)child->right->parent=pivot;
    child->parent=pivot->parent;
    if(!pivot->parent)free_root_=child;
    else if(pivot==pivot->parent->left)pivot->parent->left=child;
    else pivot->parent->right=child;
    child->right=pivot;pivot->parent=child;
}
void NativeHeap::InsertFree(BlockHeader* block) noexcept {
    block->left=nullptr;block->right=nullptr;block->parent=nullptr;
    block->priority=PriorityFor(block);block->state=kFree;
    BlockHeader* parent=nullptr;BlockHeader* current=free_root_;
    while(current){parent=current;current=Less(block,current)?current->left:current->right;}
    block->parent=parent;
    if(!parent)free_root_=block;
    else if(Less(block,parent))parent->left=block;
    else parent->right=block;
    while(block->parent&&block->priority<block->parent->priority){
        if(block==block->parent->left)RotateRight(block->parent);
        else RotateLeft(block->parent);
    }
    ++free_block_count_;
}
void NativeHeap::RemoveFree(BlockHeader* block) noexcept {
    while(block->left||block->right){
        if(!block->right||(block->left&&block->left->priority<=block->right->priority))
            RotateRight(block);
        else RotateLeft(block);
    }
    BlockHeader* parent=block->parent;
    if(!parent)free_root_=nullptr;
    else if(parent->left==block)parent->left=nullptr;
    else parent->right=nullptr;
    block->left=nullptr;block->right=nullptr;block->parent=nullptr;
    if(free_block_count_)--free_block_count_;
}
NativeHeap::BlockHeader* NativeHeap::Minimum(BlockHeader* block) noexcept {
    if(!block)return nullptr;
    while(block->left)block=block->left;
    return block;
}
NativeHeap::BlockHeader* NativeHeap::Successor(BlockHeader* block) noexcept {
    if(!block)return nullptr;
    if(block->right)return Minimum(block->right);
    BlockHeader* parent=block->parent;
    while(parent&&block==parent->right){block=parent;parent=parent->parent;}
    return parent;
}
NativeHeap::BlockHeader* NativeHeap::FindBestFit(std::size_t required) const noexcept {
    BlockHeader* best=nullptr;BlockHeader* current=free_root_;
    while(current){
        if(current->size>=required){best=current;current=current->left;}
        else current=current->right;
    }
    return best;
}
NativeHeap::Segment* NativeHeap::FindSegment(const void* memory) const noexcept {
    const auto address=reinterpret_cast<std::uintptr_t>(memory);
    for(const auto& entry:segments_){
        const Segment* segment=entry.get();
        if(!segment||!segment->base)continue;
        const auto begin=reinterpret_cast<std::uintptr_t>(segment->base);
        if(address>=begin&&address-begin<segment->bytes)return entry.get();
    }
    return nullptr;
}
bool NativeHeap::AddSegment(std::size_t required) noexcept {
    const std::size_t page=PageSize();
    if(!page||required>std::numeric_limits<std::size_t>::max()-kSegmentSlack-sizeof(BlockHeader))
        return false;
    const std::size_t minimum=required+kSegmentSlack+sizeof(BlockHeader);
    const std::size_t bytes=AlignUp(minimum,page);
    if(!bytes||bytes<minimum)return false;
    std::byte* raw=AllocatePages(bytes);if(!raw)return false;
    std::unique_ptr<Segment> segment;
    try{
        segment=std::make_unique<Segment>();segment->base=raw;segment->bytes=bytes;
        segment->fence=reinterpret_cast<BlockHeader*>(raw+bytes-sizeof(BlockHeader));
        segments_.push_back(std::move(segment));
    }catch(...){ReleasePages(raw);return false;}
    Segment* owner=segments_.back().get();
    BlockHeader* first=reinterpret_cast<BlockHeader*>(raw);
    InitializeBlock(first,static_cast<std::size_t>(reinterpret_cast<std::byte*>(owner->fence)-raw),
        0,owner,kTop);
    InitializeBlock(owner->fence,0,first->size,owner,kFence);
    if(top_)InsertFree(top_);
    top_=first;
    return true;
}
void* NativeHeap::AllocateFromTop(std::size_t required) noexcept {
    if(!top_||top_->state!=kTop||
       required>std::numeric_limits<std::size_t>::max()-kMinimumChunk||
       top_->size<required+kMinimumChunk)return nullptr;
    BlockHeader* allocated=top_;Segment* owner=allocated->segment;
    const std::size_t previous_size=allocated->previous_size;
    const std::size_t remainder_size=allocated->size-required;
    BlockHeader* remainder=reinterpret_cast<BlockHeader*>(
        reinterpret_cast<std::byte*>(allocated)+required);
    InitializeBlock(allocated,required,previous_size,owner,kAllocated);
    InitializeBlock(remainder,remainder_size,required,owner,kTop);
    NextBlock(remainder)->previous_size=remainder_size;
    top_=remainder;owner->active_chunk_bytes+=required;++owner->live_allocations;
    return reinterpret_cast<std::byte*>(allocated)+sizeof(BlockHeader);
}
void* NativeHeap::AllocateFromFree(BlockHeader* block,std::size_t required) noexcept {
    if(!block||block->state!=kFree||block->size<required)return nullptr;
    Segment* owner=block->segment;
    const std::size_t original_size=block->size,previous_size=block->previous_size;
    const std::size_t remainder_size=original_size-required;
    RemoveFree(block);
    std::size_t allocated_size=original_size;
    if(remainder_size>=kMinimumChunk){
        allocated_size=required;
        InitializeBlock(block,allocated_size,previous_size,owner,kAllocated);
        auto* remainder=reinterpret_cast<BlockHeader*>(reinterpret_cast<std::byte*>(block)+allocated_size);
        InitializeBlock(remainder,remainder_size,allocated_size,owner,kFree);
        if(!top_&&NextBlock(remainder)==owner->fence){remainder->state=kTop;top_=remainder;}
        else InsertFree(remainder);
        NextBlock(remainder)->previous_size=remainder_size;
    }else{
        InitializeBlock(block,original_size,previous_size,owner,kAllocated);
        NextBlock(block)->previous_size=original_size;
    }
    owner->active_chunk_bytes+=allocated_size;++owner->live_allocations;
    return reinterpret_cast<std::byte*>(block)+sizeof(BlockHeader);
}
void* NativeHeap::Allocate(std::size_t bytes) noexcept {
    constexpr std::size_t header_bytes=sizeof(BlockHeader);
    if(bytes>std::numeric_limits<std::size_t>::max()-header_bytes-(kAlignment-1u))return nullptr;
    const std::size_t required=(std::max)(kMinimumRequest,
        AlignUp(bytes+header_bytes,kAlignment));
    if(!required)return nullptr;
    std::lock_guard lock(mutex_);
    if(BlockHeader* fit=FindBestFit(required)){
        if(void* memory=AllocateFromFree(fit,required))return memory;
        return nullptr;
    }
    if(top_&&required<=std::numeric_limits<std::size_t>::max()-kMinimumChunk&&
       top_->size>=required+kMinimumChunk)return AllocateFromTop(required);
    if(!AddSegment(required))return nullptr;
    return AllocateFromTop(required);
}
bool NativeHeap::Free(void* memory) noexcept {
    if(!memory)return true;
    const auto address=reinterpret_cast<std::uintptr_t>(memory);
    if(!IsAligned(address,kAlignment)||address<sizeof(BlockHeader))return false;
    std::lock_guard lock(mutex_);
    Segment* owner=FindSegment(memory);if(!owner)return false;
    auto* block=reinterpret_cast<BlockHeader*>(reinterpret_cast<std::byte*>(memory)-sizeof(BlockHeader));
    const auto block_address=reinterpret_cast<std::uintptr_t>(block);
    const auto segment_begin=reinterpret_cast<std::uintptr_t>(owner->base);
    const auto fence_address=reinterpret_cast<std::uintptr_t>(owner->fence);
    if(!IsAligned(block_address,kAlignment)||block_address<segment_begin||
       block_address>=fence_address||block->magic!=kHeaderMagic||block->segment!=owner||
       block->state!=kAllocated||block->size<kMinimumChunk||
       (block->size&(kAlignment-1u))||block->size>fence_address-block_address||
       !owner->live_allocations||owner->active_chunk_bytes<block->size)return false;
    BlockHeader* previous=nullptr;
    if(block->previous_size){
        if(block->previous_size>block_address-segment_begin)return false;
        previous=reinterpret_cast<BlockHeader*>(reinterpret_cast<std::byte*>(block)-block->previous_size);
        if(previous->magic!=kHeaderMagic||previous->segment!=owner||
           previous->state==kFence||previous->size!=block->previous_size||
           previous->state==kTop)return false;
        if(previous->state!=kFree&&previous->state!=kAllocated)return false;
    }
    BlockHeader* next_before_free=NextBlock(block);
    if(next_before_free->magic!=kHeaderMagic||next_before_free->segment!=owner||
       next_before_free->previous_size!=block->size||
       (next_before_free->state!=kFree&&next_before_free->state!=kAllocated&&
        next_before_free->state!=kTop&&next_before_free->state!=kFence))return false;
    owner->active_chunk_bytes-=block->size;--owner->live_allocations;
    block->state=kFree;block->left=block->right=block->parent=nullptr;
    if(previous&&previous->state==kFree){
        RemoveFree(previous);previous->size+=block->size;block=previous;
        block->state=kFree;NextBlock(block)->previous_size=block->size;
    }
    for(;;){
        BlockHeader* next=NextBlock(block);
        if(next->magic!=kHeaderMagic||next->segment!=owner||
           next->previous_size!=block->size)return false;
        if(next==top_||next->state==kTop){
            block->size+=next->size;block->state=kTop;
            block->left=block->right=block->parent=nullptr;top_=block;
            NextBlock(block)->previous_size=block->size;
            return true;
        }
        if(next->state==kFree){
            RemoveFree(next);block->size+=next->size;block->state=kFree;
            NextBlock(block)->previous_size=block->size;continue;
        }
        break;
    }
    BlockHeader* after=NextBlock(block);after->previous_size=block->size;
    if(!top_&&after==owner->fence){block->state=kTop;top_=block;}
    else InsertFree(block);
    return true;
}
std::size_t NativeHeap::UsableSize(const void* memory) const noexcept {
    if(!memory)return 0;
    const auto address=reinterpret_cast<std::uintptr_t>(memory);
    if(!IsAligned(address,kAlignment)||address<sizeof(BlockHeader))return 0;
    std::lock_guard lock(mutex_);
    Segment* owner=FindSegment(memory);if(!owner)return 0;
    const auto* block=reinterpret_cast<const BlockHeader*>(
        reinterpret_cast<const std::byte*>(memory)-sizeof(BlockHeader));
    const auto block_address=reinterpret_cast<std::uintptr_t>(block);
    const auto fence_address=reinterpret_cast<std::uintptr_t>(owner->fence);
    if(block_address>=fence_address||block->magic!=kHeaderMagic||
       block->segment!=owner||block->state!=kAllocated||
       block->size<sizeof(BlockHeader)||block->size>fence_address-block_address)return 0;
    return block->size-sizeof(BlockHeader);
}
void NativeHeap::RemoveSegmentFreeBlocks(Segment* segment) noexcept {
    BlockHeader* block=Minimum(free_root_);
    while(block){BlockHeader* next=Successor(block);if(block->segment==segment)RemoveFree(block);block=next;}
}
std::size_t NativeHeap::CollectLocked() noexcept {
    std::size_t released=0;
    for(std::size_t i=0;i<segments_.size();){
        Segment* segment=segments_[i].get();
        if(segment->live_allocations||segment->active_chunk_bytes){++i;continue;}
        if(top_&&top_->segment==segment)top_=nullptr;
        RemoveSegmentFreeBlocks(segment);released+=segment->bytes;
        ReleasePages(segment->base);
        segments_.erase(segments_.begin()+static_cast<std::ptrdiff_t>(i));
    }
    if(!top_){
        BlockHeader* best=nullptr;
        for(BlockHeader* block=Minimum(free_root_);block;block=Successor(block))
            if(block->segment&&NextBlock(block)==block->segment->fence&&
               (!best||block->size>best->size))best=block;
        if(best){RemoveFree(best);best->state=kTop;top_=best;}
    }
    return released;
}
std::size_t NativeHeap::Collect() noexcept {
    std::lock_guard lock(mutex_);return CollectLocked();
}
bool NativeHeap::ResetLocked() noexcept {
    for(const auto& segment:segments_)
        if(segment->live_allocations||segment->active_chunk_bytes)return false;
    for(const auto& segment:segments_)ReleasePages(segment->base);
    segments_.clear();free_root_=nullptr;top_=nullptr;free_block_count_=0;
    return true;
}
bool NativeHeap::Reset() noexcept {
    std::lock_guard lock(mutex_);return ResetLocked();
}
NativeHeap::Statistics NativeHeap::GetStatistics() const noexcept {
    std::lock_guard lock(mutex_);Statistics result{};
    result.segment_count=segments_.size();result.indexed_free_blocks=free_block_count_;
    result.has_top_chunk=top_!=nullptr;
    for(const auto& segment:segments_){
        result.reserved_bytes+=segment->bytes;
        result.active_chunk_bytes+=segment->active_chunk_bytes;
        result.live_allocations+=segment->live_allocations;
    }
    return result;
}
} // namespace hulk::eor::havok
