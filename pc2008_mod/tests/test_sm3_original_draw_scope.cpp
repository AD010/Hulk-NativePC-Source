#include "Sm3OriginalDrawScope.h"
#include <cassert>
#include <cstring>
#include <map>
using namespace hulkpc::sm3;
int main(){
    OriginalDrawContext a{0x10000,0x20000,0x30000,0x40000},b{1,2,3,4},out{};
    assert(!OriginalDrawScope::Take(0x5def78,out));
    {OriginalDrawScope s(a);assert(!OriginalDrawScope::Take(0x5def77,out));
     {OriginalDrawScope nested(b);assert(OriginalDrawScope::Take(0x5def78,out)&&out.mesh==1);assert(!OriginalDrawScope::Take(0x5def78,out));}
     assert(OriginalDrawScope::Take(0x5def78,out)&&out.mesh==a.mesh);assert(!OriginalDrawScope::Take(0x5def78,out));}
    assert(!OriginalDrawScope::Take(0x5def78,out));
    std::map<uint32_t,uint8_t> mem;
    auto put=[&](uint32_t at,uint32_t v){for(unsigned i=0;i<4;++i)mem[at+i]=uint8_t(v>>(8*i));};
    auto read=[&](uint32_t at,void* p,size_t n){auto* d=static_cast<uint8_t*>(p);for(size_t i=0;i<n;++i){auto it=mem.find(at+uint32_t(i));if(it==mem.end())return false;d[i]=it->second;}return true;};
    put(a.renderer,0x90000);put(a.mesh+0x10,18);put(a.shader+0x30,0x50000);put(a.item,0x7cc000);put(0x7cc030,0x401000);put(a.item+0x20,0x60000);
    put(0x401000,0xc320418b);put(0x401004,0);uint32_t e=0,w=0;
    assert(OriginalDrawMaterial(read,a,0x90000,6,e,w)&&e==0x50000&&w==0x60000);
    assert(!OriginalDrawMaterial(read,a,0x90001,6,e,w));assert(!OriginalDrawMaterial(read,a,0x90000,5,e,w));
    put(0x401000,0xc320418d);assert(!OriginalDrawMaterial(read,a,0x90000,6,e,w));
    put(0x401000,0x0020818b);put(0x401004,0x00c30000);assert(OriginalDrawMaterial(read,a,0x90000,6,e,w));
    put(0x7cc030,0x900000);assert(!OriginalDrawMaterial(read,a,0x90000,6,e,w));
    // Retail setters retain exact embedded descriptors; DrawIndexedPrimitive
    // consumes byte size / stride rather than ERMesh's authored vertex count.
    put(a.renderer+0xc,a.mesh+0x50);put(a.renderer+0x14,a.mesh+0x24);
    put(a.renderer+0x10,a.mesh+0x3c);put(a.renderer+0x18,32);
    put(a.mesh+0x54,0x91000);put(a.mesh+0x58,32);
    put(a.mesh+0x30,0x92000);put(a.mesh+0x40,0x93000);put(a.mesh+0x48,320);
    OriginalDrawGeometry g{};
    assert(ReadOriginalDrawGeometry(read,a,0x90000,10,6,g));
    assert(g.declaration==0x91000&&g.indexBuffer==0x92000&&g.vertexBuffer==0x93000&&
           g.stride==32&&g.vertexBytes==320&&g.vertices==10&&g.indices==18);
    const auto good=g;
    assert(!ReadOriginalDrawGeometry(read,a,0x90001,10,6,g)&&g==good);
    assert(!ReadOriginalDrawGeometry(read,a,0x90000,9,6,g)&&g==good);
    assert(!ReadOriginalDrawGeometry(read,a,0x90000,10,5,g)&&g==good);
    for(const auto& [offset,value]:std::array<std::pair<uint32_t,uint32_t>,4>{{
        {0xc,a.mesh+0x50},{0x10,a.mesh+0x3c},{0x14,a.mesh+0x24},{0x18,32}}}){
        put(a.renderer+offset,value+4);assert(!ReadOriginalDrawGeometry(read,a,0x90000,10,6,g));
        put(a.renderer+offset,value);
    }
    put(a.mesh+0x58,0);assert(!ReadOriginalDrawGeometry(read,a,0x90000,10,6,g));put(a.mesh+0x58,32);
    put(a.mesh+0x48,321);assert(!ReadOriginalDrawGeometry(read,a,0x90000,10,6,g));put(a.mesh+0x48,320);
    put(a.mesh+0x40,0);assert(!ReadOriginalDrawGeometry(read,a,0x90000,10,6,g));put(a.mesh+0x40,0x93000);
    unsigned captures=0;
    auto unstable=[&](uint32_t at,void* dst,size_t n){
        if(at==a.renderer&&++captures==2)put(a.mesh+0x40,0x94000);
        return read(at,dst,n);
    };
    assert(!ReadOriginalDrawGeometry(unstable,a,0x90000,10,6,g)&&g==good);
    // The original PC light group has 7 raw vectors, not the Xbox's 34.
    a.lightBlock=0xa0000;put(a.shader+0x30,0x50000);put(0x50243,3);put(0x50274,0xb0000);
    put(0xb0000,0);put(0xb0024,1);
    const auto lightRuntime=PcDescriptorToRuntime(OriginalPcLightDescriptor);
    for(size_t i=0;i<lightRuntime.size();++i)mem[0xb0048+uint32_t(i)]=lightRuntime[i];
    put(0xb0064,0xc0000);put(0xb0068,0xd0000);
    for(unsigned i=0;i<7;++i){
        put(0xc0000+i*4,OriginalPcLightNames[i]);put(0xd0000+i*4,OriginalPcLightSlots[i]);
    }
    for(unsigned i=0;i<28;++i)put(a.lightBlock+i*4,i+1);
    OriginalPcLightSnapshot light{};
    assert(ReadOriginalPcLighting(read,a,light)&&light.effect==0x50000&&light.descriptor==0xb0048&&
           light.block==a.lightBlock&&light.slots[6][3]==28);
    const auto lightGood=light;
    for(size_t i=0;i<OriginalPcLightDescriptor.size();++i)mem[0xb0048+uint32_t(i)]=OriginalPcLightDescriptor[i];
    assert(!ReadOriginalPcLighting(read,a,light)&&light==lightGood);
    for(size_t i=0;i<lightRuntime.size();++i)mem[0xb0048+uint32_t(i)]=lightRuntime[i];
    put(0xb004c,0x0220000c);assert(!ReadOriginalPcLighting(read,a,light)&&light==lightGood);
    put(0xb004c,0x00700007);put(0xc0000,0x51503467);assert(!ReadOriginalPcLighting(read,a,light));
    put(0xc0000,OriginalPcLightNames[0]);put(0xd0000,0x02460401);assert(!ReadOriginalPcLighting(read,a,light));
    put(0xd0000,OriginalPcLightSlots[0]);
    auto nullLight=a;nullLight.lightBlock=0;assert(!ReadOriginalPcLighting(read,nullLight,light));
    unsigned lightReads=0;
    auto changingLight=[&](uint32_t at,void* dst,size_t n){
        if(at==a.lightBlock&&++lightReads==2)put(a.lightBlock,0xdeadbeef);
        return read(at,dst,n);
    };
    assert(!ReadOriginalPcLighting(changingLight,a,light)&&light==lightGood);
}
