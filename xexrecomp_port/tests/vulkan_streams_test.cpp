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
constexpr unsigned kChunkUsage=1,kHostWrite=2,kCbFetch=1;
struct Allocation{uint8_t* map=nullptr;};
struct Buffer{VkBuffer buffer=0;Allocation mem{};VkDeviceSize size=0;};
struct Alloc{VkBuffer buffer=0;VkDeviceSize offset=0;uint8_t* cpu=nullptr;};
struct ChunkRing{VkDeviceSize size=0;std::vector<Buffer> chunks;size_t at=0;VkDeviceSize used=0;};
struct Frame{ChunkRing data,consts,stage;struct{std::vector<Buffer> buffers;}garbage;};
struct KeptVertices{const uint8_t* data=nullptr;uint64_t first=0,end=0,epoch=0;uint32_t source_first=0;VkBuffer buffer=VK_NULL_HANDLE;uint32_t offset=0;};
struct VertexFetchConstant{uint32_t address=0,stride=0,format=0,swizzle=0;};
struct StreamFetch{const uint8_t* data=nullptr;uint32_t first=0,size=0,endian=0;VertexFetchConstant fetch;};
struct DrawArgs{int32_t base_vertex=0;const StreamFetch* streams=nullptr;bool fenced=false;};
struct ShaderInfo{std::vector<unsigned> fetches;bool fetch_anywhere=false;};
struct{uint64_t upload_bytes=0;}g_perf;
// Intentionally force cache-slot collisions, to test preflight snapshots.
static size_t KeptSlot(const void*,uint64_t,uint64_t){return 0;}
struct VulkanBackend{
    struct StreamCopy{const uint8_t* data=nullptr;uint32_t stride=0,source_first=0;uint64_t first=0,end=0;uint32_t offset=0;bool reused=false;};
    Frame frame;
    std::vector<std::unique_ptr<uint8_t[]>> storage;
    std::array<KeptVertices,1> kept_vertices_{};
    std::vector<VertexFetchConstant> stream_consts_,bound;
    std::vector<StreamCopy> stream_copies_;
    std::vector<size_t> stream_copy_indices_;
    uint64_t upload_epoch_=1,const_epoch_now_=1,draw_set_=77;
    VkBuffer vertex_buffer_=0,next=1;
    VkDeviceSize ssbo_align_=16;
    struct {struct{uint32_t maxStorageBufferRange=1024;}limits;}props_;
    unsigned creates=0,destroys=0,binds=0;
    bool fail=false,unmapped=false;
    Frame& CurrentFrame(){return frame;}
    bool CreateBuffer(VkDeviceSize size,unsigned usage,unsigned want,Buffer& b){
        assert(usage==kChunkUsage&&want==kHostWrite);++creates;if(fail)return false;
        assert(size<=1024);auto p=std::make_unique<uint8_t[]>(size_t(std::max<VkDeviceSize>(size,4)));
        std::memset(p.get(),0xBD,size_t(std::max<VkDeviceSize>(size,4)));
        b={next++,{unmapped?nullptr:p.get()},size};storage.push_back(std::move(p));return true;
    }
    void DestroyBuffer(Buffer& b){++destroys;b={};}
    Alloc Take(ChunkRing&,VkDeviceSize,VkDeviceSize,VkDeviceSize=0);
    bool UploadStreams(const DrawArgs&,const ShaderInfo&,uint32_t,uint32_t);
    void BindBuffer(uint32_t slot,const void* p,uint32_t size){assert(slot==kCbFetch&&size%sizeof(VertexFetchConstant)==0);auto* f=static_cast<const VertexFetchConstant*>(p);bound.assign(f,f+size/sizeof(*f));++binds;}
    const Buffer& VertexBuffer(){for(auto& b:frame.data.chunks)if(b.buffer==vertex_buffer_)return b;for(auto& b:frame.garbage.buffers)if(b.buffer==vertex_buffer_)return b;std::abort();}
    void CheckBytes(size_t fetch,uint32_t first,const uint8_t* expected,size_t n){const auto& b=VertexBuffer();const uint32_t offset=uint32_t(bound.at(fetch).address+first);assert(offset<=b.size&&n<=b.size-offset);assert(std::memcmp(b.mem.map+offset,expected,n)==0);}
};
#include "take.inc"
#include "streams.inc"
static std::array<uint8_t,128> Data(unsigned seed){std::array<uint8_t,128> a{};for(unsigned i=0;i<a.size();++i)a[i]=uint8_t(seed+3*i);return a;}
int main(){
    const auto a=Data(1),b=Data(17),c=Data(41);
    unsigned cases=0;
    // Source range, signed rebasing, duplicate and distinct-stream copies.
    for(unsigned mode=0;mode<4;++mode)for(bool fenced:{false,true})for(bool anywhere:{false,true}){
        VulkanBackend v;v.frame.data.size=256;std::array<StreamFetch,3> s{{{a.data(),0,48,1,{0,4,2,0}},{a.data(),0,48,2,{4,4,3,0}},{b.data(),0,48,0,{0,4,0,0}}}};
        if(mode==1)s[2]={a.data(),4,52,0,{0,4,0,0}}; // same pointer, different source base
        if(mode==2)s[2].fetch.stride=8;
        if(mode==3)s[2].size=32;
        ShaderInfo vs{{0,1,2},anywhere};DrawArgs d{-2,s.data(),fenced};
        assert(v.UploadStreams(d,vs,4,7));assert(v.stream_copies_.size()==2&&v.binds==1);
        for(size_t k=0;k<s.size();++k){const auto stride=s[k].fetch.stride;const uint32_t first=anywhere?s[k].first:std::max(2u*stride,s[k].first);const uint32_t end=anywhere?s[k].size:std::min(6u*stride,s[k].size);v.CheckBytes(k,first-s[k].fetch.address,s[k].data+first-s[k].first,end-first);assert(v.bound[k].format==(s[k].fetch.format|(s[k].endian<<8)));}
        ++cases;
    }
    // Fully cached ordinary draw remains in the old chunk even at its end.
    {VulkanBackend v;v.frame.data.size=64;StreamFetch s{a.data(),0,32,0,{0,4,0,0}};ShaderInfo vs{{0},true};DrawArgs d{0,&s,true};assert(v.UploadStreams(d,vs,0,7));auto buf=v.vertex_buffer_;auto used=v.frame.data.used;auto epoch=v.upload_epoch_;v.frame.data.used=64;auto uploads=g_perf.upload_bytes;assert(v.UploadStreams(d,vs,0,7)&&v.vertex_buffer_==buf&&v.frame.data.used==64&&v.upload_epoch_==epoch&&g_perf.upload_bytes==uploads);v.CheckBytes(0,0,a.data(),32);assert(used==32);++cases;}
    // An earlier miss may replace a hash slot, but the later hit is still
    // valid and must not require space beyond the reserved budget.
    {VulkanBackend v;v.frame.data.size=64;StreamFetch s{b.data(),0,16,0,{0,4,0,0}};ShaderInfo one{{0},true};DrawArgs d{0,&s,true};assert(v.UploadStreams(d,one,0,3));auto buf=v.vertex_buffer_;std::array<StreamFetch,2> all{{{a.data(),0,16,0,{0,4,0,0}},s}};d.streams=all.data();ShaderInfo two{{0,1},true};v.frame.data.used=48;assert(v.UploadStreams(d,two,0,3)&&v.vertex_buffer_==buf&&v.frame.data.used==64);v.CheckBytes(0,0,a.data(),16);v.CheckBytes(1,0,b.data(),16);++cases;}
    // All three streams must share the new chunk, or a dedicated buffer.
    for(bool dedicated:{false,true})for(bool fenced:{false,true})for(unsigned failure=0;failure<3;++failure){
        VulkanBackend v;v.frame.data.size=dedicated?64:128;auto old=v.Take(v.frame.data,v.frame.data.size-16,16);assert(old.cpu);auto used=v.frame.data.used,epoch=v.upload_epoch_;std::array<StreamFetch,3> s{{{a.data(),0,32,0,{0,4,0,0}},{b.data(),0,32,0,{0,4,0,0}},{c.data(),0,32,0,{0,4,0,0}}}};ShaderInfo vs{{0,1,2},true};DrawArgs d{0,s.data(),fenced};v.fail=failure==1;v.unmapped=failure==2;
        assert(v.UploadStreams(d,vs,0,7)==(failure==0));
        if(failure){assert(v.binds==0&&v.frame.data.at==0&&v.frame.data.used==used&&v.upload_epoch_==epoch&&v.frame.garbage.buffers.empty());}
        else{assert(v.vertex_buffer_!=old.buffer&&v.binds==1);assert(v.frame.garbage.buffers.size()==unsigned(dedicated));for(unsigned k=0;k<3;++k)v.CheckBytes(k,0,s[k].data,32);if(dedicated)assert(v.frame.data.used==used&&v.upload_epoch_==epoch);else assert(v.frame.data.at==1&&v.frame.data.used==96);}
        ++cases;
    }
    // Two streams need a gap when alignment exceeds their byte size.
    {VulkanBackend v;v.frame.data.size=64;v.ssbo_align_=32;std::array<StreamFetch,2>s{{{a.data(),0,20,0,{0,4,0,0}},{b.data(),0,8,0,{0,4,0,0}}}};ShaderInfo vs{{0,1},true};DrawArgs d{0,s.data(),false};assert(v.UploadStreams(d,vs,0,4));v.CheckBytes(0,0,a.data(),20);v.CheckBytes(1,0,b.data(),8);assert(v.bound[1].address==32&&v.frame.data.used==48);for(unsigned k=40;k<48;++k)assert(v.VertexBuffer().mem.map[k]==0);++cases;}
    // Empty and absent fetches are deterministic. Invalid inputs cannot bind.
    for(unsigned mode=0;mode<7;++mode){VulkanBackend v;v.frame.data.size=64;StreamFetch s{nullptr,0,0,0,{0,4,0,0}};ShaderInfo vs{{0},true};DrawArgs d{0,&s,false};if(mode==0)vs.fetches.clear();if(mode==2)s.size=16;if(mode==3)d.streams=nullptr;if(mode==4)v.ssbo_align_=3;if(mode==5)v.props_.limits.maxStorageBufferRange=8;if(mode==6)v.fail=true;const bool ok=mode<2;assert(v.UploadStreams(d,vs,0,4)==ok&&v.binds==unsigned(ok));if(ok){for(unsigned k=0;k<16;++k)assert(v.VertexBuffer().mem.map[k]==0);}++cases;}
    // Multiplying extreme indices by the stride must not wrap into a small valid range.
    {VulkanBackend v;v.frame.data.size=64;StreamFetch s{a.data(),0,64,0,{0,UINT32_MAX,0,0}};ShaderInfo vs{{0},false};DrawArgs d{INT32_MAX,&s,false};assert(!v.UploadStreams(d,vs,UINT32_MAX,UINT32_MAX)&&v.binds==0&&v.creates==0);++cases;}
    {VulkanBackend v;v.frame.data.size=64;v.props_.limits.maxStorageBufferRange=8;ShaderInfo vs{};DrawArgs d{};assert(!v.UploadStreams(d,vs,0,0)&&v.binds==0&&v.creates==0);++cases;}
    std::cout<<cases<<" Vulkan vertex stream ownership cases passed\n";
}
