#include "Sm3OriginalPcMaterial.h"
#include <cassert>
#include <algorithm>
#include <cstring>
#include <fstream>
#include <iostream>
#include <iterator>
#include <openssl/sha.h>
#include <string>
using namespace hulkpc::sm3;
static std::string digest(std::span<const uint8_t> b){
    unsigned char raw[SHA256_DIGEST_LENGTH];SHA256(b.data(),b.size(),raw);
    const char* hex="0123456789abcdef";std::string out;
    for(auto x:raw){out+=hex[x>>4];out+=hex[x&15];}return out;
}
int main(int argc,char** argv){
    assert(argc==2);std::ifstream f(argv[1],std::ios::binary);assert(f);
    std::vector<uint8_t> data((std::istreambuf_iterator<char>(f)),{});
    auto get=[](const uint8_t* p){uint32_t n;std::memcpy(&n,p,4);return n;};
    unsigned count=0;size_t pos=0;
    while(pos<data.size()){
        assert(data.size()-pos>=12);const unsigned size=get(data.data()+pos),passes=get(data.data()+pos+4);pos+=12;
        assert(size<=data.size()-pos&&size>=28);auto* schema=data.data()+pos;pos+=size;
        unsigned n=schema[4]|unsigned(schema[5])<<8,bytes=schema[6]|unsigned(schema[7])<<8;
        assert(size==28+8*n&&passes);
        constexpr uint32_t e=0x10000,group=0x10400,wrapper=0x10500,names=0x10600,enc=0x10700,block=0x11000;
        std::vector<uint8_t> mem(0x4000);
        auto put=[&](uint32_t a,uint32_t v){std::memcpy(mem.data()+a-e,&v,4);};
        auto copy=[&](uint32_t a,const void* p,size_t sz){assert(uint64_t(a-e)+sz<=mem.size());std::memcpy(mem.data()+a-e,p,sz);};
        auto read=[&](uint32_t a,void* p,size_t sz){if(a<e||uint64_t(a-e)+sz>mem.size())return false;std::memcpy(p,mem.data()+a-e,sz);return true;};
        put(e+0x240,passes|(passes<<8)|(passes<<16)|(3u<<24));put(e+0x274,group);put(e+0x2c8,passes-1);
        put(wrapper,group+36);put(wrapper+8,block);
        const auto runtime=PcDescriptorToRuntime(std::span<const uint8_t,28>(schema,28));
        copy(group+36,runtime.data(),runtime.size());put(group+64,names);put(group+68,enc);
        copy(names,schema+28,4*n);copy(enc,schema+28+4*n,4*n);
        for(unsigned i=0;i<bytes/4;++i)put(block+i*4,i+1);
        OriginalPcMaterialSnapshot out;assert(ReadOriginalPcMaterial(read,digest,e,wrapper,out));
        assert(out.parameters.size()==n&&out.slots.size()==bytes/16&&out.slots[0][0]==1);
        auto before=out;
        if(!std::equal(runtime.begin(),runtime.end(),schema)){
            copy(group+36,schema,28);assert(!ReadOriginalPcMaterial(read,digest,e,wrapper,out)&&out==before);
            copy(group+36,runtime.data(),runtime.size());
        }
        put(wrapper,group);assert(!ReadOriginalPcMaterial(read,digest,e,wrapper,out)&&out==before);put(wrapper,group+36);
        put(names,get(schema+28)^1u);assert(!ReadOriginalPcMaterial(read,digest,e,wrapper,out)&&out==before);put(names,get(schema+28));
        unsigned calls=0;auto unstable=[&](uint32_t a,void* p,size_t sz){if(a==block&&++calls==2)put(block,0);return read(a,p,sz);};
        assert(!ReadOriginalPcMaterial(unstable,digest,e,wrapper,out)&&out==before);
        ++count;
    }
    assert(count==35);std::cout<<count<<" original PC effect material schemas passed\n";
}
