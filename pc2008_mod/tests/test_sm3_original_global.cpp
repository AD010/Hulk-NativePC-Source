#include "Sm3OriginalGlobal.h"
#include <algorithm>
#include <fstream>
#include <iostream>
#include <iterator>
using namespace hulkpc::sm3;
#define CHECK(x) do { if(!(x)){std::cerr<<"check failed at "<<__LINE__<<"\n";return 1;} } while(false)
int main(int argc,char** argv){
    if(argc!=2)return 2;
    std::ifstream f(argv[1],std::ios::binary);
    std::vector<uint8_t> schema((std::istreambuf_iterator<char>(f)),{});
    CHECK(schema.size()==364);
    std::map<uint32_t,std::vector<uint8_t>> mem;
    auto put=[&](uint32_t address,const void* p,size_t n){
        auto a=static_cast<const uint8_t*>(p);mem[address]={a,a+n};
    };
    auto u=[&](uint32_t addr,uint32_t value){put(addr,&value,4);};
    put(0x5c6412,OriginalGlobalCall.data(),OriginalGlobalCall.size());
    put(0x5a403a,OriginalParameterWrapper.data(),OriginalParameterWrapper.size());
    u(OriginalRendererPointer,0x100000);u(0x100384,0x110000);
    std::array<uint32_t,3> w{0x120000,0,0x130000};put(0x110000,w.data(),12);
    std::array<uint8_t,36> d{};std::memcpy(d.data(),schema.data(),28);
    uint32_t h=0x140000,v=0x150000;
    std::memcpy(d.data()+28,&h,4);std::memcpy(d.data()+32,&v,4);put(0x120000,d.data(),36);
    put(h,schema.data()+28,168);put(v,schema.data()+196,168);
    std::array<RawMaterialSlot,83> slots{};
    for(unsigned i=0;i<83;++i)slots[i][0]=i+100;
    put(0x130000,slots.data(),sizeof(slots));
    auto read=[&](uint32_t address,void* dst,size_t n){
        auto i=mem.find(address);if(i==mem.end()||i->second.size()!=n)return false;
        std::memcpy(dst,i->second.data(),n);return true;
    };
    auto verify=[&](const auto& b){return std::equal(b.begin(),b.end(),schema.begin(),schema.end());};
    OriginalGlobalSnapshot out;
    CHECK(ReadOriginalGlobal(read,verify,out));CHECK(out.slots==slots);
    for(unsigned i=0;i<83;++i)CHECK(out.valid[i]==(i<69));
    auto previous=out;
    for(uint32_t addr:{0x5c6412u,0x5a403au,0x85b1a0u,0x100384u,0x110000u,0x120000u,0x140000u,0x150000u}){
        auto& block=mem[addr];block[0]^=1;
        CHECK(!ReadOriginalGlobal(read,verify,out));CHECK(out.slots==previous.slots&&out.valid==previous.valid);
        block[0]^=1;
    }
    unsigned reads=0;
    auto changed=[&](uint32_t addr,void* dst,size_t n){
        bool ok=read(addr,dst,n);
        if(ok&&addr==OriginalRendererPointer&&++reads==2){uint32_t other=0x200000;std::memcpy(dst,&other,4);}
        return ok;
    };
    CHECK(!ReadOriginalGlobal(changed,verify,out));CHECK(out.slots==previous.slots&&out.valid==previous.valid);
    std::cout<<"original global schema 42 parameters, 83 slots; 69 float slots; 9 rejection cases\n";
}
