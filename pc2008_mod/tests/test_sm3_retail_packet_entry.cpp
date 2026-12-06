#include "Sm3RetailPacketEntry.h"
#include <cassert>
#include <iostream>
#include <map>
using namespace hulkpc::sm3;
struct Memory {
    std::map<uint32_t,uint8_t> bytes;
    template<class T> void put(uint32_t p,const T& v){const auto* d=reinterpret_cast<const uint8_t*>(&v);for(size_t i=0;i<sizeof(v);++i)bytes[p+uint32_t(i)]=d[i];}
    bool read(uint32_t p,void* d,size_t n)const{auto* dst=static_cast<uint8_t*>(d);for(size_t i=0;i<n;++i){auto it=bytes.find(p+uint32_t(i));if(it==bytes.end())return false;dst[i]=it->second;}return true;}
};
int main(){
    constexpr uint32_t frame=0x20000,stack=frame-0x54,it=0x30000,q=0x40000,entries=0x50000,packet=0x60000,surface=0x70000,mesh=0x80000,material=0x90000,renderer=0xa0000,wrapper=0xb0000,device=0xc0000,shader=0xd0000,effect=0xe0000,key=0x31234580;
    Memory m;
    m.put(stack,std::array<uint32_t,2>{0x5d6fee,wrapper});
    m.put(it,std::array<uint32_t,7>{q,packet,key,1,2,0xf0000000,0x30000000});
    m.put(q,std::array<uint32_t,3>{4,3,entries});m.put(entries+8,std::array<uint32_t,2>{key,packet});
    m.put(packet,std::array<uint32_t,8>{surface,0xf0000,3,0x110000,0,mesh,0xf0000,5});m.put(packet+32,uint8_t(1));
    m.put(surface,uint32_t(0x007fccdc));m.put(surface+0xc,material);m.put(frame+0x14,material);m.put(shader+0x30,effect);
    m.put(mesh,uint32_t(0x008021a8));m.put(mesh+0xc,uint32_t(32));m.put(mesh+0x10,uint32_t(60));
    m.put(0x85b1a0u,renderer);m.put(renderer+0x380,wrapper);m.put(wrapper,device);
    RetailPacketEntry out;auto capture=[&](const Memory& a,uint32_t sp,uint32_t bp,uint32_t bx,uint32_t si,uint32_t cx,uint32_t di){return ReadRetailPacketEntry([&](uint32_t p,void* d,size_t n){return a.read(p,d,n);},sp,bp,bx,si,cx,di,out);};
    assert(capture(m,stack,frame,it,packet,mesh,shader));const auto saved=out;
    auto verify=[&](const Memory& a,std::array<uint32_t,8> args){return VerifyRetailPacketEntry([&](uint32_t p,void* d,size_t n){return a.read(p,d,n);},saved,args[0],args[1],args[2],args[3],args[4],args[5],args[6],args[7]);};
    const std::array<uint32_t,8> args{mesh,wrapper,shader,material,0x110000,device,32,20};assert(verify(m,args));
    unsigned negative=0;auto reject=[&](uint32_t p,uint32_t v){auto bad=m;bad.put(p,v);assert(!capture(bad,stack,frame,it,packet,mesh,shader)&&out==saved);++negative;};
    for(auto p:{stack,stack+4,it,it+4,it+8,it+16,it+24,q,q+4,q+8,entries+8,entries+12,packet,packet+20,surface,surface+0xc,frame+0x14,shader+0x30,mesh,mesh+0xc,mesh+0x10,0x85b1a0u,renderer+0x380,wrapper})reject(p,0);
    reject(q,0xffffffffu);reject(it+12,3);reject(it+16,3);reject(mesh+0x10,61);reject(mesh+0xc,65536);
    assert(!capture(m,stack+4,frame,it,packet,mesh,shader)&&out==saved);++negative;
    for(auto p:{stack,it,q,entries+8,packet,packet+32,surface,mesh,wrapper,shader+0x30}){auto bad=m;bad.bytes.erase(p);assert(!capture(bad,stack,frame,it,packet,mesh,shader)&&out==saved);++negative;}
    for(unsigned i=0;i<args.size();++i){auto bad=args;++bad[i];assert(!verify(m,bad));++negative;}
    // Valid isolated changes must fail both the double read and the later Draw comparison.
    for(const auto& [p,n,offset]:std::array<std::array<uint32_t,3>,7>{{{packet,32,8},{packet+32,1,0},{q,12,0},{it,28,20},{shader+0x30,4,2},{wrapper,4,2},{mesh+0xc,4,0}}}){
        unsigned hits=0;assert(!ReadRetailPacketEntry([&](uint32_t a,void* d,size_t bytes){if(!m.read(a,d,bytes))return false;if(a==p&&bytes==n&&++hits==2)static_cast<uint8_t*>(d)[offset]^=1;return true;},stack,frame,it,packet,mesh,shader,out)&&out==saved);++negative;
        auto changed=m;changed.bytes[p+offset]^=1;assert(!verify(changed,args));++negative;
    }
    // Geometry setter state is not expected at the pre-shim boundary.
    auto after=m;after.put(wrapper+0xc,mesh+0x50);after.put(wrapper+0x10,mesh+0x3c);after.put(wrapper+0x14,mesh+0x24);assert(verify(after,args));
    std::cout<<"retail pre-shim: 3 positive, "<<negative<<" negatives\n";
}
