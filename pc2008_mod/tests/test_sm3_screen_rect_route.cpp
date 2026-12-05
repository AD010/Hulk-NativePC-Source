#include "Sm3ScreenRectRoute.h"
#include <cassert>
#include <cstring>
#include <iostream>
#include <map>
using namespace hulkpc::sm3;
struct Memory {
    std::map<uint32_t,uint8_t> bytes;
    uint32_t drift{},value{};unsigned hits{};
    void put(uint32_t a,uint32_t v){for(unsigned i=0;i<4;++i)bytes[a+i]=uint8_t(v>>(8*i));}
    bool operator()(uint32_t a,void* dst,size_t n){
        if(n==4&&a==drift&&++hits==2){std::memcpy(dst,&value,4);return true;}
        auto* p=static_cast<uint8_t*>(dst);
        for(size_t i=0;i<n;++i){auto j=bytes.find(a+uint32_t(i));if(j==bytes.end())return false;p[i]=j->second;}
        return true;
    }
};
constexpr uint32_t f=0x100000,l=0x110000,node=0x120000,item=0x130000,wrap=0x140000,
    indirect=0x150000,root=0x160000,renderer=0x170000,buffer=0x180000,
    declaration=0x190000,vb=0x1a0000,device=0x1b0000,effect=0x1c0000;
static Memory fixture(bool tagged,uint32_t offset){
    Memory m;
    m.put(0x88af34,f);m.put(f,0x8024cc);m.put(0x8024dc,0x5dbb4d);
    m.put(f+0xc,0x204);m.put(f+0x10,3);m.put(f+0x18,0xdc906809);m.put(f+0x30,effect);
    m.put(l,node);m.put(node+0xc,item);m.put(item,0x802490);m.put(item+0x2c,f);
    m.put(0x8024c0,0x58d52b);m.put(item+0x34,tagged?wrap|1u:indirect);m.put(indirect,wrap);
    for(unsigned i=0;i<ScreenRectGetter.size();++i)m.bytes[0x58d52b+i]=ScreenRectGetter[i];
    m.put(0x85b1a0,root);m.put(root+0x380,renderer);m.put(renderer,device);
    m.put(renderer+0xc,f+0xc4);m.put(f+0xc8,declaration);m.put(f+0xcc,12);
    m.put(renderer+0x18,12);m.put(renderer+0x1c,buffer);m.put(buffer+4,vb);
    m.put(renderer+0x20,5);m.put(renderer+0x24,2);m.put(renderer+0x28,12);m.put(renderer+0x2c,offset);
    return m;
}
int main(){
    std::array<uint8_t,8> patch{};
    assert(!BuildScreenRectPatch(0,patch));
    assert(BuildScreenRectPatch(ScreenRectOriginal,patch)&&patch==ScreenRectCallBytes);
    assert(BuildScreenRectPatch(0x10000000,patch));
    uint32_t displacement=0;for(unsigned i=0;i<4;++i)displacement|=uint32_t(patch[4+i])<<(8*i);
    assert(ScreenRectCallBlock+8+displacement==0x10000000&&patch[3]==0xe8);
    ScreenRectContext ctx{},expected{f,l};
    assert(!ScreenRectScope::Get(ScreenRectDrawReturn,ctx));
    {
        ScreenRectScope s(expected);
        assert(!ScreenRectScope::Get(0x5def78,ctx));
        assert(ScreenRectScope::Get(ScreenRectDrawReturn,ctx)&&ctx.factory==f&&ctx.list==l);
        {ScreenRectScope nested({f+4,l+4});assert(ScreenRectScope::Get(ScreenRectDrawReturn,ctx)&&ctx.list==l+4);}
        assert(ScreenRectScope::Get(ScreenRectDrawReturn,ctx)&&ctx.list==l);
    }
    assert(!ScreenRectScope::Get(ScreenRectDrawReturn,ctx));
    unsigned success=0,rejected=0;
    for(bool tagged:{false,true})for(uint32_t offset:{0u,48u,4096u,65520u}){
        auto m=fixture(tagged,offset);ScreenRectWitness w{};
        assert(ReadScreenRectWitness(m,expected,device,5,0,2,w));
        assert((w==ScreenRectWitness{effect,item,wrap,renderer,declaration,vb,offset,12}));++success;
        auto saved=w;
        for(auto a:{0x88af34u,f,f+0xc,f+0x10,f+0x18,f+0x30,l,node+0xc,item,item+0x2c,
                    item+0x34,0x8024dcu,0x8024c0u,0x85b1a0u,root+0x380,renderer,renderer+0xc,
                    f+0xc8,f+0xcc,renderer+0x18,renderer+0x1c,buffer+4,renderer+0x20,
                    renderer+0x24,renderer+0x28}){
            auto bad=m;bad.put(a,0);
            assert(!ReadScreenRectWitness(bad,expected,device,5,0,2,w)&&w==saved);++rejected;
        }
        for(unsigned i=0;i<ScreenRectGetter.size();++i){
            auto bad=m;bad.bytes[0x58d52b+i]^=1;
            assert(!ReadScreenRectWitness(bad,expected,device,5,0,2,w)&&w==saved);++rejected;
        }
        for(auto a:{f+0x30,renderer+0x2c,buffer+4}){
            auto bad=m;bad.drift=a;bad.value=0x200000;
            assert(!ReadScreenRectWitness(bad,expected,device,5,0,2,w)&&w==saved);++rejected;
        }
        assert(!ReadScreenRectWitness(m,expected,device,4,0,2,w)&&w==saved);
        assert(!ReadScreenRectWitness(m,expected,device,5,1,2,w)&&w==saved);
        assert(!ReadScreenRectWitness(m,expected,device,5,0,1,w)&&w==saved);rejected+=3;
    }
    std::cout<<success<<" original ScreenRect fixture layouts, "<<rejected<<" malformed/changing state rejections\n";
}
