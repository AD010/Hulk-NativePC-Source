#include <algorithm>
#include <array>
#include <bit>
#include <cassert>
#include <cstdint>
#include <cstddef>
#include <cstring>
#include <iostream>
#include <memory>
#include <vector>
using VkDeviceSize=uint64_t;
using VkBuffer=uint64_t;
constexpr VkBuffer VK_NULL_HANDLE=0;
constexpr unsigned kChunkUsage=1,kHostWrite=2,kConstBytes=4096,kDrawBuffers=7,kCbFloats=0,kCbFlow=1,kCbDraw=2,kCbFetch=3,kCbPsFloats=6;
constexpr VkDeviceSize kCbRange[kDrawBuffers]={4096,256,512,512,4096,256,4096};
struct Allocation{uint8_t* map=nullptr;};
struct Buffer{VkBuffer buffer=0;Allocation mem{};VkDeviceSize size=0;};
struct Alloc{VkBuffer buffer=0;VkDeviceSize offset=0;uint8_t* cpu=nullptr;};
struct ChunkRing{VkDeviceSize size=0;std::vector<Buffer> chunks;size_t at=0;VkDeviceSize used=0;};
struct Frame{ChunkRing data,consts;struct{std::vector<Buffer> buffers;}garbage;};
struct{uint64_t upload_bytes=0;}g_perf;
enum class ShaderStage{Vertex,Pixel};
struct ShaderInfo{uint64_t constants[2]={};};
struct Shader{ShaderInfo info;};
struct State{const uint8_t* consts=nullptr;const uint8_t* bools=nullptr;const uint8_t* loops=nullptr;Shader* vs=nullptr;Shader* ps=nullptr;};
struct VertexFetchConstant{uint32_t address=0,stride=0,format=0,swizzle=0;};
struct FlowConstants{uint32_t values[40];};
struct DrawConstants{uint32_t values[16];};
static uint32_t Be32(const uint8_t* p){return uint32_t(p[0])<<24|uint32_t(p[1])<<16|uint32_t(p[2])<<8|p[3];}
struct VulkanBackend{
    Frame frame;std::vector<std::unique_ptr<uint8_t[]>> storage;
    uint64_t upload_epoch_=1,const_epoch_now_=1,draw_set_=77;
    VkBuffer next=1;VkDeviceSize ubo_align_=256;
    uint8_t const_last_[2][kConstBytes]={};uint32_t const_offset_[2]={};bool const_valid_[2]={};
    uint64_t const_held_[2][2]={},const_epoch_[2]={};
    struct Held{std::vector<uint8_t> bytes;uint32_t offset=0;uint64_t epoch=0;};
    Held held_[kDrawBuffers];uint32_t offsets_[kDrawBuffers]={};
    std::vector<VertexFetchConstant> stream_consts_{{7,16,1,0}};
    bool fail=false,unmapped=false;unsigned creates=0,destroys=0;
    Frame& CurrentFrame(){return frame;}
    bool CreateBuffer(VkDeviceSize size,unsigned usage,unsigned want,Buffer& b){
        assert(usage==kChunkUsage&&want==kHostWrite);++creates;if(fail)return false;
        assert(size<=131072);auto p=std::make_unique<uint8_t[]>(size_t(size));
        std::memset(p.get(),0xBD,size_t(size));b={next++,{unmapped?nullptr:p.get()},size};storage.push_back(std::move(p));return true;
    }
    void DestroyBuffer(Buffer& b){++destroys;b={};}
    Alloc Take(ChunkRing&,VkDeviceSize,VkDeviceSize,VkDeviceSize=0);
    bool BindBuffer(uint32_t,const void*,uint32_t);
    bool BindFloats(ShaderStage,const uint8_t*,const uint64_t(&)[2]);
    bool BindConstants(const State&,const DrawConstants&);
    void Check(uint32_t slot,uint32_t at,uint32_t expected){auto& r=frame.consts;auto& b=r.chunks.at(r.at);assert(offsets_[slot]+kCbRange[slot]<=b.size);assert(offsets_[slot]%ubo_align_==0);uint32_t value;std::memcpy(&value,b.mem.map+offsets_[slot]+at,4);assert(value==expected);}
};
#include "take.inc"
#include "methods.inc"
int main(){
    std::array<uint8_t,8192> banks{};std::array<uint8_t,32> bools{};std::array<uint8_t,128> loops{};
    for(size_t i=0;i<banks.size();++i)banks[i]=uint8_t(i*13+i/256);
    for(size_t i=0;i<bools.size();++i)bools[i]=uint8_t(i*17);
    for(size_t i=0;i<loops.size();++i)loops[i]=uint8_t(i*19);
    Shader vs{{{1,1ull<<63}}},ps{{{1ull<<63,1}}};State state{banks.data(),bools.data(),loops.data(),&vs,&ps};DrawConstants c{};c.values[0]=0x12345678;
    unsigned cases=0;
    for(auto align:{16u,64u,256u,1024u,4096u})for(bool pixel:{false,true})for(unsigned mode=0;mode<5;++mode){
        VulkanBackend b;auto& r=b.frame.consts;r.size=65536;b.ubo_align_=align;auto s=state;if(!pixel)s.ps=nullptr;
        if(mode){assert(b.BindConstants(s,c));r.used=r.size-4;}
        const auto epoch=b.const_epoch_now_;const auto used=r.used;const auto old=b.held_[kCbFetch].epoch;
        b.fail=mode==2;b.unmapped=mode==3;if(mode==4)s.bools=nullptr;
        const bool ok=mode<2;assert(b.BindConstants(s,c)==ok);
        if(ok){
            b.Check(kCbFetch,0,7);b.Check(kCbFloats,0,Be32(banks.data()));b.Check(kCbFloats,4064,Be32(banks.data()+4064));
            if(pixel){b.Check(kCbPsFloats,2016,Be32(banks.data()+4096+2016));b.Check(kCbPsFloats,2048,Be32(banks.data()+4096+2048));}
            b.Check(kCbFlow,0,Be32(bools.data()));b.Check(kCbFlow,32,Be32(loops.data()));b.Check(kCbDraw,0,c.values[0]);
            assert(b.const_epoch_now_==epoch+1);const auto used2=r.used;const auto uploaded=g_perf.upload_bytes;
            assert(b.BindConstants(s,c));assert(r.used==used2&&g_perf.upload_bytes==uploaded);
        }else{
            assert(r.used==used&&b.const_epoch_now_==epoch&&b.held_[kCbFetch].epoch==old);
            b.fail=b.unmapped=false;s.bools=bools.data();assert(b.BindConstants(s,c));b.Check(kCbFetch,0,7);
        }
        ++cases;
    }
    for(bool floats:{false,true})for(bool have_old:{false,true})for(bool unmapped:{false,true}){
        VulkanBackend b;auto& r=b.frame.consts;r.size=16384;uint32_t value=42;uint64_t read[2]={1,0};
        if(have_old){assert(floats?b.BindFloats(ShaderStage::Vertex,banks.data(),read):b.BindBuffer(kCbDraw,&value,4));r.used=r.size;}
        auto epoch=b.const_epoch_now_;auto old=b.held_[kCbDraw].epoch;auto fe=b.const_epoch_[0];auto valid=b.const_valid_[0];
        value=43;read[0]=3;b.fail=!unmapped;b.unmapped=unmapped;
        assert(!(floats?b.BindFloats(ShaderStage::Vertex,banks.data(),read):b.BindBuffer(kCbDraw,&value,4)));
        assert(b.const_epoch_now_==epoch&&b.held_[kCbDraw].epoch==old&&b.const_epoch_[0]==fe&&b.const_valid_[0]==valid);
        b.fail=b.unmapped=false;assert(floats?b.BindFloats(ShaderStage::Vertex,banks.data(),read):b.BindBuffer(kCbDraw,&value,4));
        b.Check(floats?kCbFloats:kCbDraw,0,floats?Be32(banks.data()):43);++cases;
    }
    for(unsigned mode=0;mode<8;++mode){VulkanBackend b;b.frame.consts.size=65536;auto s=state;if(mode==0)s.vs=nullptr;if(mode==1)s.consts=nullptr;if(mode==2)s.loops=nullptr;if(mode==3)b.stream_consts_.clear();if(mode==4)b.stream_consts_.resize(33);if(mode==5)b.ubo_align_=3;if(mode==6)b.frame.consts.size=4096;if(mode==7)b.ubo_align_=65536;assert(!b.BindConstants(s,c)&&b.creates==0);++cases;}
    std::cout<<cases<<" native constant binding cases passed\n";
}
