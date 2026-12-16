#include "../src/sdk/hulk_6534_indexed_up.h"
#include <array>
#include <atomic>
#include <cassert>
#include <cstdint>
#include <iostream>
#include <map>
#include <mutex>
#include <utility>
namespace gpu {struct DrawArgs{uint32_t prim=0,count=0;};}
struct PendingVertices {gpu::DrawArgs draw;uint32_t buffer=0,ring_at=0,data=0,bytes=0;};
std::map<uint32_t,PendingVertices> g_pending;
std::atomic<size_t> g_pending_count=0;
std::recursive_mutex g_lock;
constexpr uint32_t kDevRingWrite=48,kDevVerticesEnd=0x3484,device=0x10000;
static uint32_t room,expected_bytes,expected_stride,expected_addr;
static unsigned flushes,allocs,reads,writes,snapshots,draws,checks;
static bool mapped,snapshot;
void FlushVertices(uint32_t d){assert(d==device);++flushes;}
uint32_t RoomFor(uint32_t d,uint32_t bytes){assert(d==device&&bytes==expected_bytes);++allocs;return room;}
bool HulkShaderRange(uint64_t addr,uint64_t bytes){assert(addr==expected_addr&&bytes==expected_bytes);++checks;return mapped;}
uint32_t R32(uint32_t a){assert(a==device+kDevRingWrite);++reads;return 0x20000;}
void W32(uint32_t a,uint32_t v){assert(a==device+kDevVerticesEnd&&v==0x20004);++writes;}
bool Snapshot(uint32_t dev,const gpu::DrawArgs& d,uint32_t at,uint32_t bytes,uint32_t stride,gpu::DrawArgs& out){assert(dev==device&&d.prim==5&&at==room&&bytes==expected_bytes&&stride==expected_stride);++snapshots;out=d;return snapshot;}
uint32_t RecordingTo(uint32_t d){assert(d==device);return 0x30000;}
void Draw(uint32_t dev,const gpu::DrawArgs& d,uint32_t at,uint32_t bytes,uint32_t stride){assert(dev==device&&d.prim==5&&d.count==3&&at==expected_addr&&bytes==expected_bytes&&stride==expected_stride);++draws;}
#define HLE_FUNC(n) uint64_t n(const std::array<uint32_t,9>& a)
#include "methods.inc"
int main(){
    unsigned cases=0;
    for(unsigned mode=0;mode<9;++mode){
        g_pending.clear();g_pending_count=0;flushes=allocs=reads=writes=snapshots=draws=checks=0;
        room=0x40000;expected_stride=4;expected_bytes=12;mapped=true;snapshot=true;
        std::array<uint32_t,9> a{device,5,3,4};
        if(mode==1)a[2]=0;
        if(mode==2)a[3]=0;
        if(mode==3)a[2]=UINT32_MAX;
        if(mode==4)room=0;
        if(mode==5)room=UINT32_MAX-3;
        if(mode==6)mapped=false;
        if(mode==7)snapshot=false;
        if(mode==8){a[3]=3;expected_stride=3;expected_bytes=9;}
        expected_addr=room;
        const bool ok=mode==0||mode==7||mode==8;
        assert(D3DDevice_BeginVertices(a)==(ok?room:0));
        assert(flushes==unsigned(mode==0||mode>=4)&&allocs==flushes);
        assert(checks==unsigned(mode==0||mode>=6));
        assert(reads==unsigned(ok)&&writes==reads&&snapshots==reads);
        assert(g_pending_count==unsigned(ok&&snapshot));
        if(ok&&snapshot){const auto& p=g_pending.at(device);assert(p.buffer==0x30000&&p.ring_at==0x20000&&p.data==room&&p.bytes==expected_bytes&&p.draw.count==3);}
        ++cases;
    }
    for(unsigned mode=0;mode<7;++mode){
        checks=draws=0;expected_addr=0x40000;expected_bytes=12;expected_stride=4;mapped=true;
        std::array<uint32_t,9> a{device,5,3,expected_addr,4};
        if(mode==1)a[2]=0;
        if(mode==2)a[4]=0;
        if(mode==3)a[2]=UINT32_MAX;
        if(mode==4)a[3]=0;
        if(mode==5)a[3]=UINT32_MAX-3;
        if(mode==6)mapped=false;
        assert(D3DDevice_DrawVerticesUP(a)==0);
        assert(checks==unsigned(mode==0||mode==6));assert(draws==unsigned(mode==0));++cases;
    }
    std::cout<<cases<<" actual patched non-indexed UP HLE cases passed\n";
}
