#include <atomic>
#include <cassert>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <limits>
#include <unordered_map>
#include <vector>
namespace xenos {
enum class Dimension { D2, Other };
enum class Convert { None, Other };
struct TextureFetch {uint32_t base, width, height, format, mip_min; Dimension dimension;};
struct FormatInfo {uint32_t block, host_bytes, bytes, host; Convert convert;};
TextureFetch DecodeTextureFetch(const uint32_t f[6]) {return {f[0],f[1],f[2],f[3],f[4],f[5] ? Dimension::Other : Dimension::D2};}
const FormatInfo& Info(uint32_t format) {
    static const FormatInfo valid{1,4,4,1,Convert::None}, invalid{4,4,8,2,Convert::Other};
    return format == 1 ? valid : invalid;
}
}
using VkDeviceSize=uint64_t;
constexpr unsigned kReadSlots=4, VK_BUFFER_USAGE_TRANSFER_DST_BIT=1, kHostRead=2, kCopySource=3, VK_IMAGE_ASPECT_COLOR_BIT=4;
struct Buffer {unsigned buffer=0; struct {const uint8_t* map=nullptr;} mem; VkDeviceSize size=0;};
struct Image {unsigned image=1, format=1; uint32_t w=4,h=4;};
struct Resolved {Image img; unsigned format=1, faces=1; float scale=1;};
#include "readback_layout.inc"
struct VkBufferImageCopy {struct {unsigned aspect,mip,layer,count;} imageSubresource; struct {uint32_t w,h,d;} imageExtent;};
static unsigned copies;
static uint8_t pixel[64];
static std::vector<uint32_t> written;
uint32_t TexelBytes(unsigned f) {return f == 1 ? 4 : 0;}
void vkCmdCopyImageToBuffer(unsigned, unsigned, unsigned, unsigned, unsigned count, const VkBufferImageCopy* c) {assert(count==1 && c->imageExtent.d==1); ++copies;}
void WriteTexels(const uint8_t* p,uint32_t row,float scale,const xenos::TextureFetch& t) {
    assert(p == pixel && row >= t.width*4 && scale == 1); written.push_back(t.width);
}
struct VulkanBackend {
    std::atomic<bool> lost_{false};
    uint64_t value_=5, completed_=5;
    std::unordered_map<uint32_t,CpuRead> cpu_reads_;
    bool fail_create=false, fail_wait=false, fail_begin=false, fail_submit=false;
    unsigned barriers=0, begins=0, waits=0, submits=0, retires=0;
    void Retire(Buffer& b) {++retires; b={};}
    bool CreateBuffer(VkDeviceSize bytes,unsigned,unsigned,Buffer& b) {if(fail_create)return false; b={1,{pixel},bytes};return true;}
    void Transition(Image&,unsigned) {}
    unsigned Cmd(){return 1;}
    void HostBarrier(){++barriers;}
    void Submit(bool wait){assert(!wait);++submits;if(fail_submit)lost_=true;else ++value_;}
    bool Begin(){++begins;if(fail_begin)lost_=true;return !fail_begin;}
    uint64_t Completed(){if(completed_>value_)lost_=true;return lost_ ? 0 : completed_;}
    bool WaitValue(uint64_t v){assert(v<=value_);++waits;if(fail_wait)lost_=true;else if(completed_<v)completed_=v;return !fail_wait;}
    void LatchCpuRead(const uint32_t fetch[6]);
    void ReadBackResolve(CpuRead&,Resolved&);
    void LandCpuReads(uint64_t);
    bool WaitForEventQuery();
};
#include "methods.inc"
int main(){
    unsigned cases=0;
    const uint32_t a[6]={1,4,4,1,0,0}, b[6]={1,2,2,1,0,0}, invalid[6]={1,4,4,1,1,0};
    for(unsigned mode=0;mode<8;++mode){
        VulkanBackend v; Resolved from; written.clear(); copies=0;
        v.LatchCpuRead(a); auto& r=v.cpu_reads_.at(1); assert(r.active && r.generation==1);
        v.ReadBackResolve(r,from); assert(copies==1 && r.value[0]==6 && r.slot_generation[0]==1);
        if(mode==1)v.LatchCpuRead(a);
        if(mode==2 || mode==3 || mode==4)v.LatchCpuRead(b);
        if(mode==3)v.LatchCpuRead(a);
        if(mode==4)v.ReadBackResolve(r,from);
        if(mode==5)v.LatchCpuRead(invalid);
        if(mode==6)r.staging[0].mem.map=nullptr;
        v.LandCpuReads(5); assert(written.empty() && r.value[0]==6);
        if(mode==7){v.LandCpuReads(6);assert(v.lost_ && r.value[0]==6);++cases;continue;}
        ++v.value_;v.LandCpuReads(6);
        if(mode==6){assert(v.lost_ && r.value[0]==6);++cases;continue;}
        assert(!v.lost_ && r.value[0]==0);
        if(mode==0 || mode==1)assert(written==std::vector<uint32_t>{4});
        else if(mode==4)assert(written==std::vector<uint32_t>{2});
        else assert(written.empty());
        v.LandCpuReads(6);assert(written.size()==unsigned(mode==0 || mode==1 || mode==4));++cases;
    }
    for(unsigned mode=0;mode<12;++mode){
        VulkanBackend v;Resolved from;written.clear();copies=0;
        v.LatchCpuRead(a);auto& r=v.cpu_reads_.at(1);
        if(mode==1)from.img.w=3;
        if(mode==2)from.img.h=3;
        if(mode==3)from.scale=std::numeric_limits<float>::quiet_NaN();
        if(mode==4)from.scale=0;
        if(mode==5)from.scale=std::numeric_limits<float>::infinity();
        if(mode==6)from.img.w=UINT32_MAX;
        if(mode==7)from.img.format=2;
        if(mode==8)v.fail_create=true;
        if(mode==9)from.faces=6;
        if(mode==10)v.value_=UINT64_MAX;
        if(mode==11)v.LatchCpuRead(invalid);
        v.ReadBackResolve(r,from);
        assert(copies==unsigned(mode==0) && v.barriers==copies && bool(r.value[0])==(mode==0));
        assert(v.lost_==(mode==8 || mode==10));++cases;
    }
    for(unsigned mode=0;mode<6;++mode){
        VulkanBackend v;Resolved from;written.clear();copies=0;
        v.LatchCpuRead(a);auto& r=v.cpu_reads_.at(1);v.ReadBackResolve(r,from);
        if(mode==1)v.fail_wait=true;
        if(mode==2)v.fail_begin=true;
        if(mode==3)v.fail_submit=true;
        if(mode==4)r.staging[0].mem.map=nullptr;
        if(mode==5)v.LatchCpuRead(b);
        assert(v.WaitForEventQuery()==(mode==0 || mode==5));
        assert(written.size()==unsigned(mode==0));
        assert(bool(r.value[0])==(mode>=1 && mode<=4));
        assert(v.lost_==(mode>=1 && mode<=4));++cases;
    }
    {VulkanBackend v;v.LatchCpuRead(a);auto& r=v.cpu_reads_.at(1);r.generation=UINT64_MAX;v.LatchCpuRead(b);assert(v.lost_ && r.fetch[1]==4);++cases;}
    {VulkanBackend v;v.LatchCpuRead(invalid);assert(v.cpu_reads_.empty());++cases;}
    // Ring pressure: the next resolve must either retain a new copy or
    // report failure. Exercise both recorded and already submitted prefixes.
    for(unsigned mode=0;mode<10;++mode){
        VulkanBackend v; Resolved from; written.clear(); copies=0;
        v.LatchCpuRead(a);auto& r=v.cpu_reads_.at(1);
        for(unsigned i=0;i<kReadSlots;++i)v.ReadBackResolve(r,from);
        assert(copies==kReadSlots && r.next==0 && r.value[0]==6);
        if(mode==1 || mode==2 || mode==5 || mode==8){++v.value_;}
        if(mode==1)v.completed_=6;
        if(mode==3)v.fail_submit=true;
        if(mode==4)v.fail_begin=true;
        if(mode==5)v.fail_wait=true;
        if(mode==6)v.fail_wait=true;
        if(mode==7){v.LatchCpuRead(b);}
        if(mode==8)v.completed_=7;
        if(mode==9)r.value[0]=7;
        v.ReadBackResolve(r,from);
        const bool success=mode<3 || mode==7;
        assert(v.lost_==!success);
        assert(copies==kReadSlots+unsigned(success));
        assert(r.next==unsigned(success));
        assert(v.submits==unsigned(mode==0 || mode==3 || mode==4 || mode==6 || mode==7));
        assert(v.waits==unsigned(mode==0 || mode==2 || mode==5 || mode==6 || mode==7));
        assert(written.size()==(mode<3 ? kReadSlots : 0u));
        if(success){assert(r.value[0]==7);++v.value_;v.LandCpuReads(7);assert(written.size()==(mode==7 ? 1u : kReadSlots+1));}
        ++cases;
    }
    std::cout<<cases<<" Vulkan readback lifetime, pre-Present event and pressure cases passed\n";
}
