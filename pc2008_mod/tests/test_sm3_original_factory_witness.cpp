#include "Sm3OriginalFactoryWitness.h"
#include <cassert>
#include <cstring>
#include <fstream>
#include <iostream>
#include <iterator>
#include <map>
#include <vector>
using namespace hulkpc::sm3;
struct Memory {
    std::map<uint32_t,uint8_t> data;
    uint32_t driftAddress{},driftValue{};unsigned seen{};
    void put(uint32_t a,uint32_t v){for(unsigned i=0;i<4;++i)data[a+i]=uint8_t(v>>(i*8));}
    bool operator()(uint32_t a,void* p,size_t n){
        if(n==4&&a==driftAddress&&++seen==2){std::memcpy(p,&driftValue,4);return true;}
        auto* b=static_cast<uint8_t*>(p);
        for(size_t i=0;i<n;++i){auto x=data.find(a+uint32_t(i));if(x==data.end())return false;b[i]=x->second;}
        return true;
    }
};
static constexpr uint32_t item=0x100000,factory=0x110000,effect=0x120000,wrapper=0x130000,indirect=0x140000;
static Memory fixture(const OriginalFactorySpec& s,bool tagged){
    Memory m;
    m.put(item,0x007fc2c0);m.put(item+0x2c,factory);m.put(item+0x34,tagged?wrapper|1u:indirect);
    m.put(indirect,wrapper);m.put(0x007fc2c0+0x30,0x0058d52b);
    m.put(factory,0x007fba68);m.put(factory+0xc,s.type);m.put(factory+0x10,s.mode);
    m.put(factory+0x18,s.classId);m.put(factory+0x30,effect);
    m.put(0x007fba68+0x14,0x005979fd);m.put(0x007fba68+0x18,0x005c5fdf);
    for(unsigned i=0;i<OriginalTaggedGetterCode.size();++i)m.data[0x0058d52b+i]=OriginalTaggedGetterCode[i];
    return m;
}
static uint32_t u(const uint8_t* p){return uint32_t(p[0])|uint32_t(p[1])<<8|uint32_t(p[2])<<16|uint32_t(p[3])<<24;}
int main(int argc,char** argv){
    unsigned cases=0;
    for(const auto& s:OriginalFactorySpecs)for(bool tag:{false,true}){
        auto m=fixture(s,tag);OriginalFactoryWitness f{};
        uint32_t w=0;
        assert(ReadOriginalFactoryWitness(m,item,factory,s.classId,f)&&f.effect==effect);
        assert(ReadOriginalTaggedMaterialWrapper(m,item,w)&&w==wrapper);
        const auto previous=f;
        for(auto a:{item,item+0x2c,factory,factory+0xc,factory+0x10,factory+0x18,factory+0x30,0x007fba68u+0x14,0x007fba68u+0x18}){
            auto bad=m;bad.put(a,0);
            assert(!ReadOriginalFactoryWitness(bad,item,factory,s.classId,f)&&f==previous);
            ++cases;
        }
        assert(!ReadOriginalFactoryWitness(m,item,factory+4,s.classId,f)&&f==previous);
        assert(!ReadOriginalFactoryWitness(m,item,factory,0,f)&&f==previous);
        for(unsigned i=0;i<OriginalTaggedGetterCode.size();++i){
            auto bad=m;bad.data[0x0058d52b+i]^=1;
            assert(!ReadOriginalTaggedMaterialWrapper(bad,item,w)&&w==wrapper);++cases;
        }
        for(uint32_t invalid:{0u,1u,3u,0xffffffffu,0xfffffffdu,0x10003u}){
            auto bad=m;bad.put(item+0x34,invalid);
            assert(!ReadOriginalTaggedMaterialWrapper(bad,item,w)&&w==wrapper);++cases;
        }
        auto changed=m;changed.driftAddress=item+0x34;changed.driftValue=wrapper+9;
        assert(!ReadOriginalTaggedMaterialWrapper(changed,item,w)&&w==wrapper);++cases;
        changed=m;changed.driftAddress=factory+0x30;changed.driftValue=effect+4;
        assert(!ReadOriginalFactoryWitness(changed,item,factory,s.classId,f)&&f==previous);++cases;
        if(!tag){changed=m;changed.driftAddress=indirect;changed.driftValue=wrapper+4;
            assert(!ReadOriginalTaggedMaterialWrapper(changed,item,w)&&w==wrapper);++cases;}
    }
    std::cout<<cases<<" invalid or changing snapshot cases passed\n";
    if(argc==1)return 0;
    assert(argc==2);
    std::ifstream f(argv[1],std::ios::binary);assert(f);
    std::vector<uint8_t> bank{std::istreambuf_iterator<char>(f),{}};
    assert(bank.size()==16+836*56&&!std::memcmp(bank.data(),"HSM3OWN4",8)&&u(bank.data()+8)==4&&u(bank.data()+12)==836);
    unsigned checked=0;
    for(size_t at=16;at<bank.size();at+=56){
        const uint32_t cls=u(bank.data()+at+24);
        const OriginalFactorySpec* spec=nullptr;
        for(const auto& s:OriginalFactorySpecs)if(s.classId==cls)spec=&s;
        assert(spec);auto m=fixture(*spec,(checked&1)!=0);OriginalFactoryWitness out{};
        assert(ReadOriginalFactoryWitness(m,item,factory,cls,out)&&out.classId==cls);++checked;
    }
    assert(checked==836);std::cout<<checked<<" actual catalog class IDs exercised on synthetic memory\n";
}
