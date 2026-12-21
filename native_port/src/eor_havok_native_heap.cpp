#include "eor_havok_native_heap.h"
#include <algorithm>
#include <bit>
#include <limits>
#include <new>
#include <stdexcept>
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
std::shared_ptr<FixedRegionProvider> FixedRegionProvider::CreateOwned(std::size_t bytes) {
    if(!bytes||bytes>std::numeric_limits<std::uint32_t>::max())
        throw std::invalid_argument("Havok fixed provider requires a nonempty 32-bit-sized region");
    auto backing=std::shared_ptr<std::byte>(
        static_cast<std::byte*>(::operator new(bytes,std::align_val_t{16})),
        [](std::byte* p) noexcept { ::operator delete(p,std::align_val_t{16}); });
    auto provider=std::make_shared<FixedRegionProvider>(std::span<std::byte>(backing.get(),bytes));
    provider->backing_owner_=std::move(backing);
    return provider;
}
FixedRegionProvider::FixedRegionProvider(std::span<std::byte> region) {
    if(region.empty()||!region.data())
        throw std::invalid_argument("Havok fixed provider requires a non-empty caller-owned region");
    const auto raw=reinterpret_cast<std::uintptr_t>(region.data());
    if(region.size()>std::numeric_limits<std::uintptr_t>::max()-raw||
       raw>std::numeric_limits<std::uintptr_t>::max()-15u)
        throw std::invalid_argument("Havok fixed provider address range overflows");
    const auto finish=raw+region.size();
    base_=(raw+15u)&~std::uintptr_t{15u};
    end_=finish&~std::uintptr_t{15u};
    if(end_<=base_||end_-base_>std::numeric_limits<std::uint32_t>::max())
        throw std::invalid_argument("Havok fixed provider aligned range is empty or exceeds the USA 32-bit size domain");
    upper_=end_;lower_=base_;
}
bool FixedRegionProvider::Ready() const noexcept { return true; }
std::size_t FixedRegionProvider::MinimumAvailable(std::size_t requested) const noexcept {
    std::lock_guard lock(mutex_);
    if(lower_<base_)return requested;
    return (std::max)(static_cast<std::size_t>(upper_-lower_),requested);
}
bool FixedRegionProvider::AcquireWholeRegion(std::size_t requested,Region& out) noexcept {
    std::lock_guard lock(mutex_);out={};
    if(lower_!=base_)return false;
    const auto bytes=static_cast<std::size_t>(upper_-base_);
    if(bytes<requested)return false;
    lower_=upper_;
    out={reinterpret_cast<std::byte*>(base_),bytes};
    return true;
}
bool FixedRegionProvider::ReleaseWholeRegion(std::size_t claimed_size) noexcept {
    std::lock_guard lock(mutex_);
    if(lower_<=base_||lower_-base_!=claimed_size)return false;
    lower_=0;return true;
}
bool FixedRegionProvider::ClaimPrefix(const std::byte* requested_base,
    std::size_t requested_size,std::size_t& claimed_size) noexcept {
    std::lock_guard lock(mutex_);claimed_size=0;
    if(reinterpret_cast<std::uintptr_t>(requested_base)!=base_||
       requested_size>std::numeric_limits<std::uintptr_t>::max()-base_)return false;
    const auto target=base_+requested_size;
    if(target>upper_)return false;
    lower_=target;claimed_size=static_cast<std::size_t>(target-base_);return true;
}
std::size_t FixedRegionProvider::AvailableBytes() const noexcept {
    std::lock_guard lock(mutex_);
    return lower_<base_?0u:static_cast<std::size_t>(upper_-lower_);
}
std::size_t FixedRegionProvider::ReportedUpperOffset() const noexcept {
    std::lock_guard lock(mutex_);
    return upper_==end_?0u:static_cast<std::size_t>(upper_-base_);
}
bool FixedRegionProvider::SetUpperOffset(std::size_t offset) noexcept {
    std::lock_guard lock(mutex_);
    if(!offset){upper_=end_;return true;}
    if(offset>std::numeric_limits<std::uintptr_t>::max()-base_)return false;
    const auto target=base_+offset;
    if(target<base_||target>end_||lower_>target)return false;
    upper_=target;return true;
}
std::size_t FixedRegionProvider::Capacity() const noexcept {
    return static_cast<std::size_t>(end_-base_);
}
const std::byte* FixedRegionProvider::Base() const noexcept {
    return reinterpret_cast<const std::byte*>(base_);
}
namespace {
constexpr std::size_t kSegmentSlack=NativeHeap::kMinimumChunk;
constexpr std::size_t kMinimumRequest=NativeHeap::kMinimumChunk;
bool IsAligned(std::uintptr_t value,std::size_t alignment) noexcept {
    return (value&(alignment-1u))==0u;
}
}
NativeHeap::NativeHeap(std::shared_ptr<FixedRegionProvider> provider)
    : provider_owner_(std::move(provider)), provider_(provider_owner_.get()) {
    if(!provider_)throw std::invalid_argument("NativeHeap requires a non-null fixed provider");
}
NativeHeap::~NativeHeap() {
    std::lock_guard lock(mutex_);
    for(const auto& segment:segments_){
        if(!segment||!segment->base)continue;
        if(segment->owns_pages)ReleasePages(segment->base);
        else if(provider_)(void)provider_->ReleaseWholeRegion(segment->bytes);
    }
    segments_.clear();free_roots_.fill(nullptr);nonempty_bins_=0;top_=nullptr;free_block_count_=0;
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
std::uint32_t NativeHeap::SourceSizeClass(std::size_t bytes) noexcept {
    if(bytes>std::numeric_limits<std::uint32_t>::max())return 31u;
    const auto size=static_cast<std::uint32_t>(bytes);
    const std::uint32_t upper=size>>8u;
    if(!upper)return 0u;
    if(upper>0xffffu)return 31u;
    const std::uint32_t leading=std::bit_width(upper)-1u;
    return 2u*leading+((size>>(leading+7u))&1u);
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
void NativeHeap::InitializeBlock(BlockHeader* block,std::size_t size,
    std::size_t previous_size,Segment* segment,std::uint32_t state) noexcept {
    block->size=size;block->previous_size=previous_size;block->segment=segment;
    block->left=nullptr;block->right=nullptr;block->parent=nullptr;
    block->same_next=nullptr;block->same_prev=nullptr;
    block->bin=0;block->state=state;block->magic=kHeaderMagic;block->flags=0;
}
NativeHeap::BlockHeader* NativeHeap::NextBlock(BlockHeader* block) noexcept {
    return reinterpret_cast<BlockHeader*>(reinterpret_cast<std::byte*>(block)+block->size);
}
const NativeHeap::BlockHeader* NativeHeap::NextBlock(const BlockHeader* block) noexcept {
    return reinterpret_cast<const BlockHeader*>(reinterpret_cast<const std::byte*>(block)+block->size);
}
namespace {
constexpr std::uint32_t FreeIndexShift(std::uint32_t bin) noexcept {
    return bin==31u?0u:25u-(bin>>1u);
}
}
void NativeHeap::InsertFree(BlockHeader* block) noexcept {
    if(!block)return;
    const std::uint32_t bin=SourceSizeClass(block->size);
    block->bin=bin;block->state=kFree;
    block->left=nullptr;block->right=nullptr;block->parent=nullptr;
    block->same_next=block;block->same_prev=block;
    block->flags=0;
    BlockHeader* current=free_roots_[bin];
    if(!current){
        free_roots_[bin]=block;
        nonempty_bins_|=(std::uint32_t{1}<<bin);
        block->flags=kIndexedFreeNode;
    }else{
        std::uint32_t key=static_cast<std::uint32_t>(block->size)<<FreeIndexShift(bin);
        while(current->size!=block->size){
            BlockHeader** link=(key&0x80000000u)?&current->right:&current->left;
            if(!*link){
                *link=block;block->parent=current;
                block->flags=kIndexedFreeNode;
                current=nullptr;
                break;
            }
            current=*link;
            key<<=1u;
        }
        if(current){
            BlockHeader* back=current->same_prev;
            back->same_next=block;
            current->same_prev=block;
            block->same_prev=back;
            block->same_next=current;
        }
    }
    ++free_block_count_;
}
void NativeHeap::RemoveFree(BlockHeader* block) noexcept {
    if(!block||block->state!=kFree)return;
    BlockHeader* replacement=nullptr;
    if(block->same_next&&block->same_next!=block){
        replacement=block->same_next;
        BlockHeader* previous=block->same_prev;
        if(!previous)return;
        previous->same_next=replacement;
        replacement->same_prev=previous;
    }else{
        BlockHeader** slot=block->right?&block->right:&block->left;
        replacement=*slot;
        if(replacement){
            while(true){
                BlockHeader** next_slot=replacement->right?
                    &replacement->right:&replacement->left;
                if(!*next_slot)break;
                slot=next_slot;
                replacement=*next_slot;
            }
            *slot=nullptr;
        }
    }
    if(!(block->flags&kIndexedFreeNode)){
        if(free_block_count_)--free_block_count_;
        block->left=block->right=block->parent=nullptr;
        block->same_next=block->same_prev=nullptr;
        return;
    }
    const std::uint32_t bin=block->bin;
    BlockHeader* parent=block->parent;
    if(!parent){
        free_roots_[bin]=replacement;
        if(!replacement)nonempty_bins_&=~(std::uint32_t{1}<<bin);
    }else{
        if(parent->left==block)parent->left=replacement;
        else parent->right=replacement;
        if(!replacement){
            if(free_block_count_)--free_block_count_;
            block->left=block->right=block->parent=nullptr;
            block->same_next=block->same_prev=nullptr;
            block->flags=0;
            return;
        }
    }
    if(replacement){
        replacement->parent=parent;
        replacement->flags|=kIndexedFreeNode;
        if(block->left){
            replacement->left=block->left;
            block->left->parent=replacement;
        }
        if(block->right){
            replacement->right=block->right;
            block->right->parent=replacement;
        }
    }
    if(free_block_count_)--free_block_count_;
    block->left=block->right=block->parent=nullptr;
    block->same_next=block->same_prev=nullptr;
    block->flags=0;
}
NativeHeap::BlockHeader* NativeHeap::FindBestFit(std::size_t required) const noexcept {
    if(required>std::numeric_limits<std::uint32_t>::max())return nullptr;
    const std::uint32_t bin=SourceSizeClass(required);
    const std::uint32_t need=static_cast<std::uint32_t>(required);
    std::uint32_t remaining=0u-need;
    std::uint32_t key=need<<FreeIndexShift(bin);
    BlockHeader* best=nullptr;
    BlockHeader* current=free_roots_[bin];
    BlockHeader* alternate=nullptr;
    if(current){
        while(true){
            const std::uint32_t difference=static_cast<std::uint32_t>(current->size)-need;
            if(difference<remaining){
                remaining=difference;best=current;
                if(!difference)break;
            }
            BlockHeader* right=current->right;
            BlockHeader* next=(key&0x80000000u)?current->right:current->left;
            if(right&&right!=next)alternate=right;
            current=next;
            if(!current){current=alternate;break;}
            key<<=1u;
        }
    }
    if(!current&&!best&&bin<31u){
        const std::uint32_t later=nonempty_bins_&(~std::uint32_t{0}<<(bin+1u));
        if(later)current=free_roots_[std::countr_zero(later)];
    }
    while(current){
        const std::uint32_t difference=static_cast<std::uint32_t>(current->size)-need;
        if(difference<remaining){remaining=difference;best=current;}
        current=current->left?current->left:current->right;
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
    std::byte* raw=nullptr;
    std::size_t bytes=0;
    bool owns_pages=true;
    if(provider_){
        // USA +0x0c requires lower==base and consumes the complete [base, upper) region.
        if(!segments_.empty())return false;
        if(provider_released_){
            // +0x10 clears the cursor. Restore an empty prefix through +0x14
            // before the next acquisition, after all old blocks are retired.
            std::size_t claimed=0;
            if(!provider_->ClaimPrefix(provider_->Base(),0u,claimed))return false;
            provider_released_=false;
        }
        FixedRegionProvider::Region region{};
        if(!provider_->AcquireWholeRegion(minimum,region))return false;
        raw=region.base;bytes=region.size;owns_pages=false;
        if(!raw||bytes<minimum||(reinterpret_cast<std::uintptr_t>(raw)&(kAlignment-1u))){
            provider_released_=provider_->ReleaseWholeRegion(bytes);return false;
        }
    }else{
        bytes=AlignUp(minimum,page);
        if(!bytes||bytes<minimum)return false;
        raw=AllocatePages(bytes);
        if(!raw)return false;
    }
    std::unique_ptr<Segment> segment;
    try{
        segment=std::make_unique<Segment>();
        segment->base=raw;segment->bytes=bytes;segment->owns_pages=owns_pages;
        segment->fence=reinterpret_cast<BlockHeader*>(raw+bytes-sizeof(BlockHeader));
        segments_.push_back(std::move(segment));
    }catch(...){
        if(owns_pages)ReleasePages(raw);
        else provider_released_=provider_->ReleaseWholeRegion(bytes);
        return false;
    }
    Segment* owner=segments_.back().get();
    BlockHeader* first=reinterpret_cast<BlockHeader*>(raw);
    InitializeBlock(first,static_cast<std::size_t>(
        reinterpret_cast<std::byte*>(owner->fence)-raw),0,owner,kTop);
    InitializeBlock(owner->fence,0,first->size,owner,kFence);
    if(top_)InsertFree(top_);
    top_=first;
    return true;
}
bool NativeHeap::GrowProviderTop(std::size_t required) noexcept {
    if(!provider_||!top_||top_->state!=kTop||!top_->segment||
       top_->segment->owns_pages||
       required>std::numeric_limits<std::size_t>::max()-kMinimumChunk)return false;
    BlockHeader* top=top_;Segment* owner=top->segment;
    const std::size_t minimum_top=required+kMinimumChunk;
    if(top->size>=minimum_top)return true;
    if(NextBlock(top)!=owner->fence)return false;
    const std::size_t growth=AlignUp(minimum_top-top->size,kAlignment);
    if(!growth||owner->bytes>std::numeric_limits<std::size_t>::max()-growth)return false;
    const std::size_t desired=owner->bytes+growth;
    std::size_t committed=0;
    // USA +0x14 sets lower=base+new_total_size; it does not take a delta.
    if(!provider_->ClaimPrefix(owner->base,desired,committed)||committed!=desired)return false;
    const std::size_t actual_growth=committed-owner->bytes;
    if(actual_growth!=growth)return false;
    auto* new_fence=reinterpret_cast<BlockHeader*>(
        owner->base+committed-sizeof(BlockHeader));
    if(new_fence<=owner->fence)return false;
    top->size+=actual_growth;owner->bytes=committed;owner->fence=new_fence;
    InitializeBlock(new_fence,0,top->size,owner,kFence);
    return top->size>=minimum_top;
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
    constexpr std::size_t max_native_chunk=0xFFFFFF00u;
    if(bytes>max_native_chunk-header_bytes-(kAlignment-1u))return nullptr;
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
    if(provider_){
        if(!top_&&!AddSegment(required))return nullptr;
        if(!GrowProviderTop(required))return nullptr;
        return AllocateFromTop(required);
    }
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
    if(!segment||!segment->base||!segment->fence)return;
    auto* block=reinterpret_cast<BlockHeader*>(segment->base);
    while(block<segment->fence){
        if(block->magic!=kHeaderMagic||block->segment!=segment||
           block->size<sizeof(BlockHeader)||
           block->size>static_cast<std::size_t>(
               reinterpret_cast<std::byte*>(segment->fence)-reinterpret_cast<std::byte*>(block)))
            break;
        BlockHeader* next=NextBlock(block);
        if(block->state==kFree)RemoveFree(block);
        block=next;
    }
}
std::size_t NativeHeap::CollectLocked() noexcept {
    std::size_t released=0;
    for(std::size_t i=0;i<segments_.size();){
        Segment* segment=segments_[i].get();
        if(segment->live_allocations||segment->active_chunk_bytes){++i;continue;}
        if(!segment->owns_pages&&(!provider_||!provider_->ReleaseWholeRegion(segment->bytes))){
            ++i;continue;
        }
        if(!segment->owns_pages)provider_released_=true;
        if(top_&&top_->segment==segment)top_=nullptr;
        RemoveSegmentFreeBlocks(segment);
        released+=segment->bytes;
        if(segment->owns_pages)ReleasePages(segment->base);
        segments_.erase(segments_.begin()+static_cast<std::ptrdiff_t>(i));
    }
    if(!top_){
        BlockHeader* best=nullptr;
        for(const auto& entry:segments_){
            Segment* segment=entry.get();
            if(!segment||!segment->base||!segment->fence)continue;
            auto* block=reinterpret_cast<BlockHeader*>(segment->base);
            while(block<segment->fence){
                if(block->magic!=kHeaderMagic||block->segment!=segment||
                   block->size<sizeof(BlockHeader))break;
                if(block->state==kFree&&NextBlock(block)==segment->fence&&
                   (!best||block->size>best->size))best=block;
                block=NextBlock(block);
            }
        }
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
    for(const auto& segment:segments_){
        if(!segment->owns_pages&&(!provider_||!provider_->ReleaseWholeRegion(segment->bytes)))
            return false;
        if(!segment->owns_pages)provider_released_=true;
    }
    for(const auto& segment:segments_)
        if(segment->owns_pages)ReleasePages(segment->base);
    segments_.clear();free_roots_.fill(nullptr);nonempty_bins_=0;top_=nullptr;free_block_count_=0;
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
