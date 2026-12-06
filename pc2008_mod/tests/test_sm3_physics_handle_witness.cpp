#include "Sm3PhysicsHandleWitness.h"
#include <cassert>
#include <cstring>
#include <iostream>
#include <map>
using namespace hulkpc::sm3;
struct Fixture {
    std::map<uint32_t,uint8_t> bytes;
    uint32_t manager=0x20000,front=0x30000,pool=0x40000,list=0x50000;
    unsigned type,mode,cap=5,index=2,id=7,stride,offset;
    uint32_t handle,record;
    template<class T> void put(uint32_t addr,T v){const auto* p=reinterpret_cast<const uint8_t*>(&v);for(size_t i=0;i<sizeof(v);++i)bytes[addr+uint32_t(i)]=p[i];}
    bool read(uint32_t addr,void* dest,size_t n)const{auto* p=static_cast<uint8_t*>(dest);for(size_t i=0;i<n;++i){auto it=bytes.find(addr+uint32_t(i));if(it==bytes.end())return false;p[i]=it->second;}return true;}
    Fixture(unsigned t,unsigned m):type(t),mode(m),stride(t==2?0x80:m?0x1d0:0x110),offset(t==2?0x3c:0x40),handle(index<<16|type<<8|id),record(pool+index*stride){
        put(0x8777cc+4*id,manager);put(0x8777f8+4*id,front);put(manager+0x7b8,front);put(front+4,uint32_t(id));
        put(front+0x34+4*type,uint32_t(cap));put(front+0x10+2*type,uint16_t(cap));put(front+0x18+4*type,list);
        put(front+0x28+2*type,uint16_t(0));put(front+0x4c+4*type,uint32_t(1));
        put(manager+0xad0,uint8_t(mode));put(front+0x48,uint8_t(mode));put(manager+0x96c+4*type,pool);put(manager+0x97c+4*type,pool);
        put(list,uint16_t(1));put(list+2,uint16_t(3));put(list+6,uint16_t(4));put(list+8,uint16_t(0xffff));
        for(unsigned i=0;i<cap;++i)put(pool+i*stride+0xc,uint32_t(i<<16|type<<8|id));
        put(pool+4,pool+stride);put(pool+stride+4,pool+3*stride);put(pool+3*stride+4,pool+4*stride);put(pool+4*stride+4,uint32_t(0));
        for(unsigned i=0;i<16;++i)put(record+offset+4*i,std::bit_cast<uint32_t>(float(i)));
    }
    bool capture(PhysicsHandleWitness& w)const{return ReadPhysicsHandleWitness([&](uint32_t a,void* d,size_t n){return read(a,d,n);},handle,w);}
};
int main(){
    unsigned rejected=0;
    for(unsigned type:{2u,3u})for(unsigned mode:{0u,1u}){
        const Fixture original(type,mode);PhysicsHandleWitness w;
        assert(original.capture(w));assert(w.record==original.record&&w.stride==original.stride&&w.matrixOffset==original.offset);
        for(unsigned i=0;i<16;++i)assert(w.matrix[i]==std::bit_cast<uint32_t>(float(i)));
        const auto saved=w;
        // The terminal free slot remains reserved by 58cceb.
        auto terminal=original;
        terminal.put(terminal.front+0x28+2*type,uint16_t(4));
        terminal.put(terminal.front+0x4c+4*type,uint32_t(4));
        terminal.put(terminal.manager+0x97c+4*type,terminal.pool+4*terminal.stride);
        assert(terminal.capture(w));
        terminal.put(terminal.front+0x28+2*type,uint16_t(0xffff));
        terminal.put(terminal.front+0x4c+4*type,uint32_t(5));
        terminal.put(terminal.manager+0x97c+4*type,uint32_t(0));
        assert(!terminal.capture(w)&&w==saved);++rejected;
        auto bad=[&](auto mutate){auto f=original;mutate(f);assert(!f.capture(w)&&w==saved);++rejected;};
        bad([](auto& f){f.handle=0xffffffffu;});bad([](auto& f){f.handle=(f.handle&~255u)|10u;});
        bad([](auto& f){f.handle=(f.handle&~0xff00u)|0x100u;});bad([](auto& f){f.handle=(f.handle&0xffffu)|(f.cap<<16);});
        bad([](auto& f){f.put(f.manager+0x7b8,f.front+4);});bad([](auto& f){f.put(f.front+4,uint32_t(8));});
        bad([](auto& f){f.put(f.front+0x34+4*f.type,uint32_t(6));});bad([](auto& f){f.put(f.front+0x4c+4*f.type,uint32_t(2));});
        bad([](auto& f){f.put(f.list+2,uint16_t(0));});bad([](auto& f){f.put(f.list+2,uint16_t(9));});
        bad([](auto& f){f.put(f.list+2,uint16_t(2));});bad([](auto& f){f.put(f.pool+4,f.pool);});
        bad([](auto& f){f.put(f.pool+4,f.pool+1);});bad([](auto& f){f.put(f.pool+4,f.pool+f.cap*f.stride);});
        bad([](auto& f){f.put(f.pool+4,uint32_t(0));});bad([](auto& f){f.put(f.record+0xc,uint32_t(0));});
        bad([](auto& f){f.put(f.record+f.offset,uint32_t(0x7f800000));});bad([](auto& f){f.bytes.erase(f.record+f.offset);});
        bad([](auto& f){f.put(f.manager+0xad0,uint8_t(!f.mode));});bad([](auto& f){f.put(f.manager+0x96c+4*f.type,uint32_t(0xfffffff0));});
        // Different second capture must not overwrite previously valid output.
        unsigned reads=0;assert(!ReadPhysicsHandleWitness([&](uint32_t a,void* d,size_t n){if(!original.read(a,d,n))return false;if(a==original.record+original.offset&&++reads==2)static_cast<uint8_t*>(d)[0]^=1;return true;},original.handle,w)&&w==saved);++rejected;
    }
    std::cout<<"4 pool configurations; "<<rejected<<" rejected mutations\n";
}
