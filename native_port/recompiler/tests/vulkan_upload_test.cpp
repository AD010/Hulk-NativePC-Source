#include <algorithm>
#include <array>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <memory>
#include <vector>
using VkDeviceSize=uint64_t;
using VkBuffer=uint64_t;
constexpr VkBuffer VK_NULL_HANDLE=0;
constexpr unsigned kChunkUsage=1,kHostWrite=2;
struct Allocation{uint8_t* map=nullptr;};
struct Buffer{VkBuffer buffer=0;Allocation mem{};VkDeviceSize size=0;};
struct Alloc{VkBuffer buffer=0;VkDeviceSize offset=0;uint8_t* cpu=nullptr;};
struct ChunkRing{VkDeviceSize size=0;std::vector<Buffer> chunks;size_t at=0;VkDeviceSize used=0;};
struct Frame{ChunkRing data,consts,stage;struct{std::vector<Buffer> buffers;}garbage;};
struct KeptIndices{
    const uint8_t* data=nullptr;uint32_t count=0,format=0;uint64_t epoch=0;
    VkBuffer buffer=VK_NULL_HANDLE;uint32_t offset=0,min=0,max=0;
};
struct DrawArgs{uint32_t count=0;const uint8_t* indices=nullptr;bool index32=false;uint32_t index_endian=0;bool fenced=false;};
struct IndexRange{uint32_t min,max;};
namespace xenos{enum class Endian{None,Swap8In16,Swap8In32,Swap16In32};}
struct{uint64_t upload_bytes=0;}g_perf;
static unsigned conversions=0;
static IndexRange CopyIndices16(const uint8_t* p,uint32_t n,bool swap,uint32_t* out){
    ++conversions;uint32_t lo=UINT32_MAX,hi=0;
    for(uint32_t i=0;i<n;++i){uint16_t v;std::memcpy(&v,p+i*2,2);if(swap)v=uint16_t((v>>8)|(v<<8));out[i]=v;lo=std::min(lo,uint32_t(v));hi=std::max(hi,uint32_t(v));}
    return {lo,hi};
}
static IndexRange CopyIndices32(const uint8_t* p,uint32_t n,xenos::Endian e,uint32_t* out){
    assert(e==xenos::Endian::None);++conversions;uint32_t lo=UINT32_MAX,hi=0;
    for(uint32_t i=0;i<n;++i){uint32_t v;std::memcpy(&v,p+i*4,4);out[i]=v;lo=std::min(lo,v);hi=std::max(hi,v);}
    return {lo,hi};
}
static size_t KeptSlot(const void*,uint64_t,uint64_t){return 0;}
struct VulkanBackend{
    Frame frame;std::vector<std::unique_ptr<uint8_t[]>> storage;std::array<KeptIndices,1> kept_indices_{};
    uint64_t upload_epoch_=1,const_epoch_now_=1,draw_set_=77;VkBuffer index_buffer_=0,next=1;
    VkDeviceSize index_offset_=0;unsigned creates=0,destroys=0;bool fail=false,unmapped=false;
    Frame& CurrentFrame(){return frame;}
    bool CreateBuffer(VkDeviceSize size,unsigned usage,unsigned want,Buffer& b){
        assert(usage==kChunkUsage&&want==kHostWrite);++creates;if(fail)return false;
        assert(size<=1024);auto p=std::make_unique<uint8_t[]>(size_t(std::max<VkDeviceSize>(size,4)));
        b={next++,{unmapped?nullptr:p.get()},size};storage.push_back(std::move(p));return true;
    }
    void DestroyBuffer(Buffer& b){++destroys;b={};}
    Alloc Take(ChunkRing&,VkDeviceSize,VkDeviceSize,VkDeviceSize=0);
    bool UploadDirectIndices(const DrawArgs&,uint32_t&,uint32_t&);
};
#include "methods.inc"
int main(){
    unsigned cases=0;
    for(unsigned kind=0;kind<3;++kind)for(bool have_next:{false,true})for(unsigned mode=0;mode<3;++mode){
        VulkanBackend b;auto& ring=kind==0?b.frame.data:kind==1?b.frame.consts:b.frame.stage;ring.size=32;
        auto first=b.Take(ring,32,4);assert(first.cpu&&ring.at==0&&ring.used==32);
        if(have_next){auto second=b.Take(ring,32,4);assert(second.cpu&&ring.at==1);ring.at=0;ring.used=32;}
        const auto epoch=b.upload_epoch_,ce=b.const_epoch_now_,ds=b.draw_set_,old_size=ring.chunks.size();
        b.fail=mode==1;b.unmapped=mode==2;
        auto next=b.Take(ring,4,4);
        const bool ok=have_next||mode==0;
        assert(bool(next.cpu)==ok);
        if(ok){assert(ring.at==1&&ring.used==4&&ring.chunks.size()==2&&next.buffer==ring.chunks[1].buffer);}
        else{assert(ring.at==0&&ring.used==32&&ring.chunks.size()==old_size&&b.upload_epoch_==epoch&&b.const_epoch_now_==ce&&b.draw_set_==ds);}
        assert(b.destroys==unsigned(!have_next&&mode==2));
        if(!ok){b.fail=b.unmapped=false;next=b.Take(ring,4,4);assert(next.cpu&&ring.at==1&&ring.used==4);}
        ++cases;
    }
    for(bool index32:{false,true})for(bool dedicated:{false,true})for(bool fenced:{false,true}){
        VulkanBackend b;b.frame.data.size=dedicated?16:64;
        auto existing=b.Take(b.frame.data,4,4);assert(existing.cpu);
        const std::array<uint16_t,6> i16{2,4,6,3,7,9};const std::array<uint32_t,6> i32{2,4,6,3,7,9};
        DrawArgs a{6,index32?reinterpret_cast<const uint8_t*>(i32.data()):reinterpret_cast<const uint8_t*>(i16.data()),index32,0,fenced};
        uint32_t min=0,max=0;conversions=0;assert(b.UploadDirectIndices(a,min,max)&&min==2&&max==9&&conversions==1);
        const auto saved=b.index_buffer_,offset=b.index_offset_;
        assert(dedicated?(saved!=existing.buffer&&offset==0):(saved==existing.buffer&&offset==4));
        // The caller begins a new draw with the regular chunk selected.
        b.index_buffer_=existing.buffer;b.index_offset_=999;
        assert(b.UploadDirectIndices(a,min,max)&&min==2&&max==9);
        if(fenced)assert(conversions==1&&b.index_buffer_==saved&&b.index_offset_==offset);
        else assert(conversions==2);
        // A new epoch must upload again instead of reusing a retired entry.
        ++b.upload_epoch_;assert(b.UploadDirectIndices(a,min,max)&&conversions==unsigned(fenced?2:3));
        ++cases;
    }
    for(unsigned mode=0;mode<5;++mode){
        VulkanBackend b;b.frame.data.size=32;std::array<uint32_t,3> i{1,2,3};
        DrawArgs a{3,reinterpret_cast<const uint8_t*>(i.data()),true,0,true};
        if(mode==0)a.indices=nullptr;
        if(mode==1)a.count=0;
        if(mode==2)a.count=UINT32_MAX/4u+1u;
        if(mode==3)b.fail=true;
        if(mode==4)b.unmapped=true;
        uint32_t min=99,max=99;conversions=0;assert(!b.UploadDirectIndices(a,min,max)&&conversions==0&&min==99&&max==99);
        assert(b.creates==unsigned(mode>=3)&&b.kept_indices_[0].epoch==0&&b.index_buffer_==0);
        ++cases;
    }
    std::cout<<cases<<" Vulkan chunk ownership and index upload cases passed\n";
}
