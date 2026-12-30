#include "../src/sdk/hulk_6534_indexed_up.h"
#include "../../src/eor_engine_index_allocation.h"
#include <array>
#include <atomic>
#include <cassert>
#include <cstdint>
#include <iostream>
#include <map>
#include <mutex>
#include <utility>
#include <vector>
namespace gpu {struct DrawArgs{uint32_t prim=0,count=0,index_endian=0;int32_t base_vertex=0;const uint8_t* indices=nullptr;bool index32=false;};}
struct PendingVertices {gpu::DrawArgs draw;uint32_t buffer=0,ring_at=0,data=0,bytes=0,index_data=0,index_bytes=0;};
std::map<uint32_t,PendingVertices> g_pending;
std::atomic<size_t> g_pending_count=0;
std::recursive_mutex g_lock;
constexpr uint32_t device=0x10000,kDevRingWrite=48,kDevVerticesEnd=0x3484;
constexpr uint32_t vertices=0x20ff0,indices16=0x30ffe,indices32=0x30ffc,index_out=0x50000,vertex_out=0x50004;
static uint32_t expected_index_address;
static uint32_t room,expected_total,expected_stride,expected_index_bytes;
static uint32_t rejected_page,expected_vertices;
static unsigned flushes,allocs,host_ptrs,draws,snapshots,reads;
static bool snapshot;
static std::vector<std::pair<uint32_t,uint32_t>> writes;
static std::array<uint8_t,16> index_storage{};
bool HulkShaderRange(uint64_t at,uint64_t bytes){
    if(!at||at>=0x100000000ull||bytes>0x100000000ull-at)return false;
    for(uint64_t page=at&~0xfffull;page<at+bytes;page+=0x1000ull)
        if(page==rejected_page)return false;
    return true;
}
void* HostPtr(uint32_t at){assert(at==expected_index_address);++host_ptrs;return index_storage.data();}
void FlushVertices(uint32_t d){assert(d==device);++flushes;}
uint32_t RoomFor(uint32_t d,uint32_t bytes){assert(d==device&&bytes==expected_total);++allocs;return room;}
uint32_t R32(uint32_t at){assert(at==device+kDevRingWrite);++reads;return 0x60000;}
void W32(uint32_t at,uint32_t value){writes.emplace_back(at,value);}
uint32_t RecordingTo(uint32_t d){assert(d==device);return 0x70000;}
void ValidateDraw(const gpu::DrawArgs& d){assert(d.prim==5&&d.count==3&&d.index32==(expected_index_bytes==12)&&d.index_endian==1&&d.base_vertex==-2);}
bool Snapshot(uint32_t dev,const gpu::DrawArgs& d,uint32_t at,uint32_t bytes,uint32_t stride,gpu::DrawArgs& out){
    assert(dev==device&&at==room&&bytes==16&&stride==expected_stride);ValidateDraw(d);++snapshots;out=d;return snapshot;
}
void Draw(uint32_t dev,const gpu::DrawArgs& d,uint32_t at,uint32_t bytes,uint32_t stride){
    assert(dev==device&&at==expected_vertices&&bytes==16&&stride==expected_stride&&d.indices==index_storage.data());ValidateDraw(d);++draws;
}
#define HLE_FUNC(n) uint64_t n(const std::array<uint32_t,9>& a)
#include "methods.inc"
void SetIndex(unsigned i,uint32_t value,bool index32){
    const unsigned width=index32?4u:2u,at=i*width;
    index_storage[at]=0;index_storage[at+1]=uint8_t(value);
    if(index32){index_storage[at+2]=0;index_storage[at+3]=0;}
}
void Reset(bool index32){
    g_pending.clear();g_pending_count=0;writes.clear();flushes=allocs=host_ptrs=draws=snapshots=reads=0;
    room=0x40ff0;rejected_page=0;snapshot=true;expected_stride=4;expected_vertices=vertices+8;
    expected_index_address=index32?indices32:indices16;
    expected_index_bytes=index32?12:6;expected_total=index32?28:24;
    index_storage.fill(0);SetIndex(0,2,index32);SetIndex(1,3,index32);SetIndex(2,4,index32);
}
int main(){
    unsigned cases=0;
    for(bool index32:{false,true})for(unsigned mode=0;mode<10;++mode){
        Reset(index32);
        std::array<uint32_t,9> a{device,5,2,4,3,expected_index_address,index32?5u:1u,vertices,4};
        if(mode==1)rejected_page=0x20000;
        if(mode==2)rejected_page=0x21000;
        if(mode==3)rejected_page=0x30000;
        if(mode==4)rejected_page=0x31000;
        if(mode==5)a[5]=0;
        if(mode==6)a[7]=0xfffffffcu;
        if(mode==7)a[3]=0;
        if(mode==8)SetIndex(0,6,index32); // index == min+vertex_count is out of range
        if(mode==9)SetIndex(0,1,index32); // index below min is out of range
        assert(D3DDevice_DrawIndexedVerticesUP(a)==0);
        assert(draws==unsigned(mode==0)&&host_ptrs==unsigned(mode==0||mode==8||mode==9)&&writes.empty());++cases;
    }
    for(bool index32:{false,true})for(unsigned mode=0;mode<10;++mode){
        Reset(index32);
        std::array<uint32_t,9> a{device,5,uint32_t(-2),4,3,index32?5u:1u,4,index_out,vertex_out};
        if(mode==1)a[7]=0;
        if(mode==2)a[8]=0xfffffffdu;
        if(mode==3)rejected_page=0x50000;
        if(mode==4)a[3]=0;
        if(mode==5)room=0;
        if(mode==6)room=0xfffffff0u;
        if(mode==7)rejected_page=0x40000;
        if(mode==8)rejected_page=0x41000;
        if(mode==9)snapshot=false;
        const bool ok=mode==0||mode==9;
        assert(D3DDevice_BeginIndexedVertices(a)==(ok?0u:0x8007000Eu));
        assert(flushes==unsigned(mode==0||mode>=5)&&allocs==flushes);
        assert(snapshots==unsigned(ok)&&reads==snapshots&&host_ptrs==0&&draws==0);
        if(ok){
            assert((writes==std::vector<std::pair<uint32_t,uint32_t>>{{index_out,room+16},{vertex_out,room},{device+kDevVerticesEnd,0x60004}}));
            assert(g_pending_count==unsigned(snapshot));
            if(snapshot){const auto& p=g_pending.at(device);assert(p.buffer==0x70000&&p.ring_at==0x60000&&p.data==room&&p.bytes==16&&p.index_data==room+16&&p.index_bytes==expected_index_bytes);}
        }else{
            assert(g_pending.empty()&&g_pending_count==0);
            if(mode<=3)assert(writes.empty());
            else assert((writes==std::vector<std::pair<uint32_t,uint32_t>>{{index_out,0},{vertex_out,0}}));
        }
        ++cases;
    }
    std::cout<<cases<<" indexed UP HLE range and publication cases passed\n";
}
