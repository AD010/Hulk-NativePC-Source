#include "Sm3RetailPacketDraw.h"
#include <cassert>
#include <cstring>
#include <iostream>
#include <map>
using namespace hulkpc::sm3;
struct Memory {
    std::map<uint32_t,uint8_t> bytes;
    template<class T> void put(uint32_t p,const T& v){const auto* d=reinterpret_cast<const uint8_t*>(&v);for(size_t i=0;i<sizeof(v);++i)bytes[p+uint32_t(i)]=d[i];}
    bool read(uint32_t p,void* d,size_t n)const{auto* dst=static_cast<uint8_t*>(d);for(size_t i=0;i<n;++i){auto it=bytes.find(p+uint32_t(i));if(it==bytes.end())return false;dst[i]=it->second;}return true;}
};
int main(){
    constexpr uint32_t frame=0x20000,stack=frame-0x94,it=0x30000,q=0x40000,entries=0x50000,packet=0x60000,surface=0x70000,mesh=0x80000,material=0x90000,renderer=0xa0000,wrapper=0xb0000,device=0xc0000,vt=0xd0000,key=0x31234580;
    Memory m;
    m.put(stack,std::array<uint32_t,18>{0x5def78,device,4,0,0,32,0,20,wrapper,mesh,0x5da7e5,4,0,20,0xe0000,packet,0x5d6fee,wrapper});
    m.put(it,std::array<uint32_t,7>{q,packet,key,1,2,0xf0000000,0x30000000});
    m.put(q,std::array<uint32_t,3>{4,3,entries});m.put(entries+8,std::array<uint32_t,2>{key,packet});
    m.put(packet,std::array<uint32_t,8>{surface,0xf0000,3,0,0,mesh,0xf0000,5});m.put(packet+32,uint8_t(1));
    m.put(surface,uint32_t(0x007fccdc));m.put(surface+0xc,material);m.put(frame+0x14,material);
    m.put(mesh,uint32_t(0x008021a8));m.put(mesh+0xc,uint32_t(32));m.put(mesh+0x10,uint32_t(60));m.put(mesh+0x48,uint32_t(1536));m.put(mesh+0x58,uint32_t(48));
    m.put(0x85b1a0u,renderer);m.put(renderer+0x380,wrapper);m.put(wrapper,device);m.put(wrapper+0xc,mesh+0x50);m.put(wrapper+0x10,mesh+0x3c);m.put(wrapper+0x14,mesh+0x24);m.put(wrapper+0x18,uint32_t(48));m.put(device,vt);m.put(vt+0x148,uint32_t(0x100000));
    RetailPacketDraw out;auto capture=[&](const Memory& a,uint32_t sp,uint32_t bp,uint32_t bx){return ReadRetailPacketDraw([&](uint32_t p,void* d,size_t n){return a.read(p,d,n);},sp,bp,bx,out);};
    assert(capture(m,stack,frame,it));const auto saved=out;assert(out.packet[5]==mesh&&out.material==material&&out.vertexCount==32&&out.indexCount==60);
    unsigned negative=0;auto reject=[&](uint32_t p,uint32_t v){auto bad=m;bad.put(p,v);assert(!capture(bad,stack,frame,it)&&out==saved);++negative;};
    for(unsigned lane:{0u,1u,2u,3u,4u,5u,6u,7u,8u,9u,10u,11u,12u,13u,15u,16u,17u})reject(stack+4*lane,0xffffffffu);
    for(auto p:{it,it+4,it+8,it+12,it+16,it+24,q,q+4,q+8,entries+8,entries+12,packet,packet+20,surface,surface+0xc,frame+0x14,mesh,mesh+0xc,mesh+0x10,mesh+0x48,mesh+0x58,0x85b1a0u,renderer+0x380,wrapper,wrapper+0xc,wrapper+0x10,wrapper+0x14,wrapper+0x18,device,vt+0x148})reject(p,0);
    reject(q,0xffffffffu);reject(it+12,3);reject(it+16,3);reject(mesh+0x48,1537);reject(mesh+0x10,61);reject(wrapper+0x18,0);
    assert(!capture(m,stack+4,frame,it)&&out==saved);++negative;
    for(auto p:{stack,it,q,entries+8,packet,surface,mesh,wrapper,device}){auto bad=m;bad.bytes.erase(p);assert(!capture(bad,stack,frame,it)&&out==saved);++negative;}
    // State changes that are otherwise legal must not pass two observations.
    for(const auto& [p,n,offset]:std::array<std::array<uint32_t,3>,6>{{{packet,32,8},{packet+32,1,0},{stack,72,56},{q,12,0},{it,28,20},{vt+0x148,4,4-2}}}){
        unsigned hits=0;assert(!ReadRetailPacketDraw([&](uint32_t a,void* d,size_t bytes){if(!m.read(a,d,bytes))return false;if(a==p&&bytes==n&&++hits==2)static_cast<uint8_t*>(d)[offset]^=1;return true;},stack,frame,it,out)&&out==saved);++negative;
    }
    std::cout<<"retail packet/Draw witness: 1 positive, "<<negative<<" negatives\n";
}
