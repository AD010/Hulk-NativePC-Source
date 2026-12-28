#include "../../native_port/src/eor_engine_index_allocation.h"
#include <algorithm>
#include <array>
#include <cassert>
#include <cstdint>
#include <iostream>
#include <map>
namespace gpu {
struct DrawArgs {
    uint32_t prim=0,count=0,index_endian=0;
    int32_t base_vertex=0;
    const uint8_t* indices=nullptr;
    bool index32=false;
};
}
constexpr uint32_t device=0x10000u,kDevIndices=0x3094u;
constexpr uint32_t XDK_IndexBuffer_Format=0u,XDK_IndexBuffer_Address=24u;
constexpr uint32_t object=0x20000u;
static std::map<uint32_t,uint32_t> words;
static uint32_t rejected_page,expected_address,expected_count,expected_mode,expected_width;
static unsigned draws,host_ptrs;
static uint8_t storage;
bool HulkShaderRange(uint64_t at,uint64_t size) {
    if(!at || !size || at>=0x100000000ull || size>0x100000000ull-at)return false;
    for(uint64_t page=at&~0xfffull;page<at+size;page+=0x1000ull)
        if(page==rejected_page)return false;
    return true;
}
uint32_t R32(uint32_t at) {return words.at(at);}
void* HostPtr(uint32_t at) {assert(at==expected_address);++host_ptrs;return &storage;}
void Draw(uint32_t dev,const gpu::DrawArgs& d) {
    assert(dev==device && d.prim==4u && d.base_vertex==-7 &&
        d.count==expected_count && d.index32==(expected_width==4u) &&
        d.index_endian==expected_mode && d.indices==&storage);
    ++draws;
}
#define HLE_FUNC(n) uint64_t n(const std::array<uint32_t,9>& a)
#include "methods.inc"
int main() {
    unsigned cases=0;
    for(uint32_t width:{2u,4u})for(uint32_t endian=0;endian<4u;++endian)
        for(unsigned mode=0;mode<16u;++mode) {
            const uint32_t flags=(width==4u?0x80000000u:0u)|(endian<<29u);
            uint32_t address=0x30ff0u,bytes=64u;
            std::array<uint32_t,9> args{device,4u,uint32_t(-7),2u,4u};
            rejected_page=0;draws=host_ptrs=0;
            bool valid=mode==0u || mode==13u || mode==14u;
            if(mode==1u)args[4]=0;
            if(mode==2u)args[3]=UINT32_MAX;
            if(mode==3u)args[4]=UINT32_MAX;
            if(mode==4u)args[0]=UINT32_MAX;
            if(mode==5u)args[0]=0;
            if(mode==6u)rejected_page=0x13000u;
            if(mode==8u)rejected_page=0x20000u;
            if(mode==9u)address+=1u;
            if(mode==10u)bytes=3u;
            if(mode==11u)address=0xfffffff0u;
            if(mode==12u) {args[3]=8u;rejected_page=0x31000u;}
            if(mode==13u) {args[3]=bytes/width-4u;args[4]=4u;}
            if(mode==14u) {args[3]=0;args[4]=bytes/width;}
            if(mode==15u) {args[3]=bytes/width;args[4]=1u;}
            words={{device+kDevIndices,mode==7u?0u:object},
                   {object,flags},{object+24u,address},{object+28u,bytes}};
            expected_width=width;expected_mode=endian;expected_count=args[4];
            expected_address=address+args[3]*width;
            assert(D3DDevice_DrawIndexedVertices(args)==0u);
            assert(draws==unsigned(valid) && host_ptrs==draws);
            ++cases;
        }
    // A swapped 16-bit lane outside the original resource is invalid
    // even when the logical index alone would fit.
    words={{device+kDevIndices,object},{object,2u<<29u},
           {object+24u,0x30002u},{object+28u,2u}};
    rejected_page=0;draws=host_ptrs=0;
    assert(D3DDevice_DrawIndexedVertices({device,4u,uint32_t(-7),0u,1u})==0u);
    assert(draws==0u && host_ptrs==0u);++cases;
    std::cout<<cases<<" actual patched bound-index HLE admission cases passed\n";
}
