#include "Sm3OriginalModelReadTrace.h"
#include "Sm3AliasOwnerCrosswalk.h"
#include <cassert>
#include <cstring>
#include <iostream>
#ifdef HULK_STAGE_OPENSSL_TEST
#include <openssl/sha.h>
#include <fstream>
#include <iterator>
#endif
using namespace hulkpc::sm3;
static constexpr uint32_t file=0x10000,base=0x8000;
#ifdef HULK_STAGE_OPENSSL_TEST
static bool readPart(OriginalModelReadTrace& t,std::span<const uint8_t> data,size_t offset,size_t count,bool stringRead=false,uint32_t capacity=0){
    return t.Observe(file,base+uint32_t(offset),base+uint32_t(offset+count),stringRead?capacity:uint32_t(count),uint32_t(count),stringRead,true,
        [&](std::span<uint8_t> dst){std::copy_n(data.begin()+offset,count,dst.begin());return true;});
}
#endif
static void unit(){
    OriginalModelReadTrace t;
    assert(!t.Begin(0,base,8));assert(!t.Begin(file,0xffffffff,8));assert(!t.Begin(file,base,0));assert(!t.Begin(file,base,OriginalModelReadTrace::MaxRecord+1));
    auto copy=[](std::span<uint8_t> d){std::fill(d.begin(),d.end(),0);return true;};
    assert(t.Begin(file,base,8));assert(!t.Observe(file,base,base+4,5,4,false,true,copy));
    assert(t.Begin(file,base,8));assert(!t.Observe(file,base,base+4,4,4,false,false,copy));
    assert(t.Begin(file,base,8));assert(!t.Observe(file,base,base+4,3,4,true,true,copy));
    assert(t.Begin(file,base,8));assert(!t.Observe(file,base,base+4,4,4,true,true,copy));
    assert(t.Begin(file,base,8));assert(!t.Observe(file,base+1,base+5,4,4,false,true,copy));
    assert(t.Begin(file,base,8));assert(!t.Observe(file+4,base,base+4,4,4,false,true,copy));
    assert(t.Begin(file,base,8));assert(!t.Observe(file,base,base+9,9,9,false,true,copy));
    assert(t.Begin(file,base,8));assert(!t.Observe(file,base,base+4,4,4,false,true,[](auto){return false;}));
    assert(t.Begin(file,base,8));assert(!t.Observe(file,base,base-1,0,0,false,true,copy));
    assert(t.Begin(file,base,8));assert(t.Observe(file,base,base,0,0,false,false,copy));
    assert(!t.Observe(file,base,base,128,0,true,true,copy));
    assert(t.Begin(file,base,8));assert(!t.Observe(file,base,base+4,4,4,false,true,[](auto)->bool{throw 1;}));
}
#ifdef HULK_STAGE_OPENSSL_TEST
static bool digest(std::span<const uint8_t> b,std::array<uint8_t,32>& d){return SHA256(b.data(),b.size(),d.data())!=nullptr;}
static std::vector<uint8_t> readFile(const char* p){std::ifstream f(p,std::ios::binary);assert(f);return {std::istreambuf_iterator<char>(f),{}};}
static void corpus(char** argv){
    auto bank=readFile(argv[1]),geo=readFile(argv[2]),mat=readFile(argv[3]),fixtures=readFile(argv[4]);
    GeometryCatalog g;AuthoredMaterialCatalog m;AliasOwnerCrosswalk c;
    assert(g.Parse(geo,GeometryBankBytes)&&m.Parse(mat)&&c.Load(bank,g,m,digest));
    auto lookup=[&](uint32_t id){return c.Model(id);};
    size_t accepted=0,rejected=0,total=0,models=0;
    std::set<uint32_t> seen;
    for(size_t i=0;i<fixtures.size();){
        assert(fixtures.size()-i>=8);auto id=GeoU32(fixtures.data()+i),n=GeoU32(fixtures.data()+i+4);i+=8;
        assert(n<=fixtures.size()-i&&seen.insert(id).second);auto b=std::span<const uint8_t>(fixtures).subspan(i,n);i+=n;
        const auto* model=c.Model(id);std::array<uint8_t,32> h{};assert(model&&digest(b,h)&&h==model->nativeDigest);
        auto nul=std::find(b.begin()+6,b.end(),0);assert(nul!=b.end());size_t nameLen=size_t(nul-(b.begin()+6))+1;
        OriginalModelReadTrace t;
        // Three simulated schedules of native read return values, not a
        // claim that the unexecuted game emits exactly these calls.
        for(unsigned schedule=0;schedule<3;++schedule){
            assert(t.Begin(file,base,n));size_t pos=0;
            if(schedule){for(unsigned j=0;j<3;++j){assert(readPart(t,b,pos,2));pos+=2;}
                assert(readPart(t,b,pos,nameLen,true,129));pos+=nameLen;}
            while(pos<n){size_t step=schedule==2?1+(pos*17+id)%257:n-pos;step=std::min(step,n-pos);assert(readPart(t,b,pos,step));pos+=step;}
            auto got=t.Finish(file,base+n,lookup,digest);assert(got.size()==n&&std::equal(got.begin(),got.end(),b.begin()));++accepted;
            assert(t.Finish(file,base+n,lookup,digest).empty());++rejected;
        }
        for(size_t offset:{size_t(0),size_t(6),size_t(n/2),size_t(n-1)}){
            auto bad=std::vector<uint8_t>(b.begin(),b.end());bad[offset]^=1;
            assert(t.Begin(file,base,n)&&readPart(t,bad,0,n));assert(t.Finish(file,base+n,lookup,digest).empty());++rejected;
        }
        assert(t.Begin(file,base,n)&&readPart(t,b,0,n-1));assert(t.Finish(file,base+n-1,lookup,digest).empty());++rejected;
        assert(t.Begin(file,base,n)&&readPart(t,b,0,n));assert(t.Finish(file,base+n+1,lookup,digest).empty());++rejected;
        assert(t.Begin(file,base,n)&&readPart(t,b,0,n));assert(t.Finish(file+4,base+n,lookup,digest).empty());++rejected;
        assert(t.Begin(file,base,n)&&readPart(t,b,0,n));assert(t.Finish(file,base+n,[](auto)->const AliasOwnerModel*{return nullptr;},digest).empty());++rejected;
        assert(t.Begin(file,base,n)&&readPart(t,b,0,n));t.Invalidate();assert(t.Finish(file,base+n,lookup,digest).empty());++rejected;
        assert(t.Begin(file,base,n)&&readPart(t,b,0,6));assert(!readPart(t,b,6,nameLen,true,uint32_t(nameLen-1)));++rejected;
        total+=n;++models;
    }
    assert(models==(bank.size()==AliasOwnerGenerations[1].Bytes()?750u:697u)&&seen.size()==c.Models().size());std::cout<<"models="<<models<<" bytes="<<total<<" complete_simulations="<<accepted<<" rejections="<<rejected<<'\n';
}
#endif
int main(int argc,char** argv){unit();
#ifdef HULK_STAGE_OPENSSL_TEST
    if(argc==1)return 0;
    assert(argc==5);corpus(argv);
#else
    (void)argv;assert(argc==1);
#endif
}
