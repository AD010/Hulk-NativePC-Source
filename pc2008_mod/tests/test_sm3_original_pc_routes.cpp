#include "Sm3OriginalPcRoutes.h"
#include <cassert>
#include <cstring>
#include <vector>
using namespace hulkpc::sm3;
int main(){
    constexpr uint32_t base=0x10000,e=base,groups=base+0x400,runs=base+0x500,vs=base+0x600,ps=base+0x700;
    std::vector<uint8_t> mem(4096);
    auto put=[&](uint32_t a,uint32_t v,unsigned n=4){for(unsigned i=0;i<n;++i)mem.at(a-base+i)=uint8_t(v>>(8*i));};
    auto read=[&](uint32_t a,void* p,size_t n){if(a<base||uint64_t(a-base)+n>mem.size())return false;std::memcpy(p,mem.data()+a-base,n);return true;};
    put(e+0x240,2,1);put(e+0x243,3,1);put(e+0x248,6,2);put(e+0x24a,6,2);put(e+0x24c,4,2);put(e+0x2c8,1);
    auto vec=[&](unsigned off,uint32_t address,unsigned n){put(e+off,address);put(e+off+4,n);put(e+off+8,n);};
    vec(0x274,groups,3);vec(0x280,runs,4);vec(0x28c,vs,6);vec(0x298,ps,6);
    for(unsigned g=0;g<3;++g){put(groups+g*36,g);put(groups+g*36+6,16*8,2);}
    auto route=[&](uint32_t a,unsigned first,unsigned f,unsigned t,unsigned b){put(a,first);put(a+8,f,1);put(a+9,t,1);put(a+10,b,1);};
    auto run=[&](unsigned i,unsigned slot,unsigned reg,unsigned count){put(runs+4*i,slot,2);put(runs+4*i+2,(count<<9)|reg,2);};
    route(vs+36,0,1,0,0);run(0,2,10,3);
    route(ps+48,1,1,1,1);run(1,0,4,1);run(2,1,2,1);run(3,3,1,1);
    OriginalPcRoutes out;
    assert(ReadOriginalPcRoutes(read,e,out)&&out.ordinal==1&&out.rows.size()==4);
    assert((out.rows[0]==OriginalPcRoute{1,0,0,2,10,3}));
    assert((out.rows[2]==OriginalPcRoute{2,1,1,1,2,1}));
    assert((out.rows[3]==OriginalPcRoute{2,2,1,3,1,1}));
    auto previous=out;
    run(2,1,16,1);assert(!ReadOriginalPcRoutes(read,e,out)&&out==previous);run(2,1,2,1);
    run(0,7,10,3);assert(!ReadOriginalPcRoutes(read,e,out)&&out==previous);run(0,2,10,3);
    route(ps+48,3,1,1,1);assert(!ReadOriginalPcRoutes(read,e,out)&&out==previous);route(ps+48,1,1,1,1);
    put(e+0x284,3);assert(!ReadOriginalPcRoutes(read,e,out)&&out==previous);put(e+0x284,4);
    unsigned calls=0;
    auto unstable=[&](uint32_t a,void* p,size_t n){if(a==runs&&++calls==2)run(0,1,10,3);return read(a,p,n);};
    assert(!ReadOriginalPcRoutes(unstable,e,out)&&out==previous);
    assert(!ReadOriginalPcRoutes(read,0xfffffff0u,out)&&out==previous);
}
