#include "Sm3OriginalModelOwner.h"
#include <cassert>
#include <cstring>
#include <map>
using namespace hulkpc::sm3;
struct Memory {
    std::map<uint32_t,uint8_t> bytes;
    bool operator()(uint32_t p,void* dst,size_t n)const{
        auto* d=static_cast<uint8_t*>(dst);
        for(size_t i=0;i<n;++i){auto x=bytes.find(p+uint32_t(i));if(x==bytes.end())return false;d[i]=x->second;}
        return true;
    }
    void write(uint32_t p,const void* src,size_t n){
        auto d=static_cast<const uint8_t*>(src);for(size_t i=0;i<n;++i)bytes[p+uint32_t(i)]=d[i];
    }
    void u(uint32_t p,uint32_t v){write(p,&v,4);}
    void arr(uint32_t p,uint32_t ptr,uint32_t count,uint32_t cap){u(p,ptr);u(p+4,count);u(p+8,cap);}
};
int main(){
    Memory m;constexpr uint32_t a=0x10000,t=0x20000,g=0x30000,meshRows=0x40000,
        surfRows=0x50000,surf=0x60000,mesh=0x70000,mat=0x80000;
    m.u(a,0x7fd078);m.u(a+4,0x90002);m.write(0x90002,"Taxi",5);
    m.u(a+0x2c0,t);m.u(t,0x7fadb8);
    m.arr(a+0x200,g|1,1,1);m.arr(t+8,0x51000,1,1);m.u(0x51000,surfRows);m.u(surfRows,surf);
    m.arr(g,meshRows|1,1,1);m.arr(meshRows,mesh,0,0);
    m.u(surf,0x7fccdc);m.u(surf+0xc,mat);m.u(surf+0x24,0x1234);
    m.u(mesh,0x8021a8);m.u(mesh+0x10,60);m.u(mesh+0xc,32);
    OriginalModelReader<Memory> r(m);
    std::vector<OriginalModelMeshOwner> rows;
    assert(r.Capture(a,rows)&&rows.size()==1);
    auto owner=rows.front();assert(owner.mesh==mesh&&owner.modelId==OriginalModelNameCrc("TAXI")&&owner.triangles==20&&owner.vertices==32);
    assert(r.Verify(owner));m.u(meshRows+8,1);assert(!r.Verify(owner)&&!r.Capture(a,rows)&&rows.size()==1);
    m.u(meshRows+8,0);m.u(surf+0xc,mat+4);assert(!r.Verify(owner));m.u(surf+0xc,mat);
    m.u(a+0x200,0xfffffffdu);assert(!r.Capture(a,rows));m.u(a+0x200,g|1);
    m.u(mesh+0x10,61);assert(!r.Verify(owner));m.u(mesh+0x10,60);
    m.u(a+4,0x91001);m.write(0x91000,"Taxi",5);assert(r.Verify(owner));
    m.u(a+4,0x92000);m.u(0x92000,0x91000);assert(r.Verify(owner));
    m.write(0x91000,"Truck",6);assert(!r.Verify(owner));
    m.write(0x91000,"Taxi",5);m.u(g+4,0);assert(!r.Verify(owner));
    m.u(g+4,1);m.u(t+12,2);assert(!r.Verify(owner));
    return 0;
}
