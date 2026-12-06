#include "Sm3PcBreakableResource.h"
#include <cassert>
#include <fstream>
#include <iostream>
#include <iterator>
#ifdef HULK_STAGE_OPENSSL_TEST
#include <openssl/sha.h>
#endif
using namespace hulkpc::sm3;
struct Memory {
    std::vector<uint8_t> bytes=std::vector<uint8_t>(0x5000);
    bool operator()(uint32_t address,std::span<uint8_t> dst)const{
        if(address>bytes.size()||dst.size()>bytes.size()-address)return false;
        std::copy_n(bytes.data()+address,dst.size(),dst.data());return true;
    }
    void put(uint32_t address,uint32_t value){for(unsigned i=0;i<4;++i)bytes.at(address+i)=uint8_t(value>>(8*i));}
};
static constexpr uint32_t object=0x100,resource=0x400,indirect=0x800,data=0x1000,stages=0x2000;
static Memory setup(uint32_t qd,uint32_t count,uint32_t ordinal,bool tagged){
    Memory m;m.put(object,PcBruceBreakableVtable);m.put(object+0x114,resource);
    m.put(object+0x118,0x20);m.put(resource+0x1fc,tagged?(data-0x20)|1u:indirect);
    m.put(indirect,data-0x20);m.put(data+0x38,stages);m.put(stages-4,count);
    m.put(resource+8,PcBreakableQdManager);m.put(resource+12,qd);
    m.bytes[object+0xd6]=uint8_t(ordinal);return m;
}
static void unit(){
    auto m=setup(123,1,0,true);PcBreakableResourceWitness w{};
    assert(ObservePcBreakableResource(m,object,w)&&w.qd==123&&w.relative==0x20);
    const auto saved=w;m.put(resource+8,0);
    assert(!ObservePcBreakableResource(m,object,w)&&w==saved);
    m.put(resource+8,PcBreakableQdManager);m.put(resource+12,0);
    assert(!ObservePcBreakableResource(m,object,w)&&w==saved);
    m.put(resource+12,123);unsigned calls=0;
    auto moving=[&](uint32_t addr,std::span<uint8_t> dst){
        if(addr==resource+12&&++calls==2)m.put(addr,124);
        return m(addr,dst);
    };
    assert(!ObservePcBreakableResource(moving,object,w)&&w==saved);
    SourceBreakableRecordBank originals;
    SourceBreakableStageCatalog catalog;GeometryCatalog geometry;
    auto hash=[](std::span<const uint8_t>,std::array<uint8_t,32>&){return false;};
    assert(originals.Find(123).empty()&&!originals.Load({},catalog,geometry,hash));
    SourceBreakableStage output{};std::span<const GeometryCatalogRecord> rows;
    assert(!ResolveObservedPcSourceStage(w,resource,123,0x20,{},originals,catalog,geometry,hash,output,rows));
}
#ifdef HULK_STAGE_OPENSSL_TEST
static std::vector<uint8_t> read(const char* path){
    std::ifstream f(path,std::ios::binary);assert(f);
    return {std::istreambuf_iterator<char>(f),std::istreambuf_iterator<char>()};
}
static bool hash(std::span<const uint8_t> b,std::array<uint8_t,32>& d){return SHA256(b.data(),b.size(),d.data())!=nullptr;}
static void corpus(const char* gixPath,const char* stagePath,const char* canonicalPath,const char* genPath){
    auto gix=read(gixPath),bank=read(stagePath),canonical=read(canonicalPath),gen=read(genPath);
    GeometryCatalog geometry;assert(geometry.Parse(gix,GeometryBankBytes));
    SourceBreakableStageCatalog catalog;assert(catalog.Parse(bank,geometry));
    SourceBreakableRecordBank originals;assert(originals.Load(canonical,catalog,geometry,hash));
    auto corrupt=canonical;corrupt.back()^=1;
    assert(!originals.Load(std::move(corrupt),catalog,geometry,hash));
    size_t pos=0,genPos=0,total=0,rejected=0,exact=0,nonexact=0,missing=0;
    for(const auto& r:catalog.Records()){
        assert(r.bytes<=canonical.size()-pos&&r.count<=128);
        const auto raw=originals.Find(r.qd);
        assert(raw.size()==r.bytes&&std::equal(raw.begin(),raw.end(),canonical.begin()+pos));
        assert(gen.size()-genPos>=8&&GeoU32(gen.data()+genPos)==r.qd);
        const auto genSize=GeoU32(gen.data()+genPos+4);genPos+=8;
        assert(genSize<=gen.size()-genPos);
        const auto actual=std::span<const uint8_t>(gen).subspan(genPos,genSize);genPos+=genSize;
        bool same=actual.size()==raw.size()&&std::equal(raw.begin(),raw.end(),actual.begin());
        if(same)++exact;else if(actual.empty())++missing;else ++nonexact;
        for(uint32_t ordinal=0;ordinal<r.count;++ordinal){
            SourceBreakableStage original{};std::span<const GeometryCatalogRecord> expected;
            assert(catalog.Resolve(r.qd,ordinal,raw,geometry,hash,original,expected));
            for(bool tagged:{false,true}){
                auto m=setup(r.qd,r.count,ordinal,tagged);
                std::copy_n(raw.data()+72+original.offset,92,m.bytes.data()+stages+92*ordinal);
                PcBreakableResourceWitness w{};assert(ObservePcBreakableResource(m,object,w));
                SourceBreakableStage selected{};std::span<const GeometryCatalogRecord> rows;
                auto check=[&](uint32_t owner,uint32_t key,std::span<const uint8_t> bytes){
                    return ResolveObservedPcSourceStage(w,owner,key,0x20,bytes,originals,catalog,geometry,hash,selected,rows);
                };
                assert(check(resource,r.qd,raw)&&selected.model==original.model&&rows.data()==expected.data());++total;
                assert(check(resource,r.qd,actual)==same);
                assert(!check(resource+4,r.qd,raw));++rejected;
                assert(!check(resource,r.qd^1u,raw));++rejected;
                auto mutated=std::vector<uint8_t>(raw.begin(),raw.end());mutated.back()^=1;
                assert(!check(resource,r.qd,mutated));++rejected;
                ++w.stage.count;assert(!check(resource,r.qd,raw));--w.stage.count;++rejected;
                w.relative^=4;assert(!check(resource,r.qd,raw));w.relative^=4;++rejected;
                w.stage.field18^=1;assert(!check(resource,r.qd,raw));w.stage.field18^=1;++rejected;
                w.stage.field1c^=1;assert(!check(resource,r.qd,raw));w.stage.field1c^=1;++rejected;
                w.stage.model^=1;assert(!check(resource,r.qd,raw));w.stage.model^=1;++rejected;
                assert(selected.model==original.model&&rows.data()==expected.data());
            }
        }
        pos+=r.bytes;
    }
    assert(pos==canonical.size()&&genPos==gen.size()&&total==3418&&rejected==27344);
    assert(exact==228&&nonexact==156&&missing==434);
    std::cout<<"canonical records=818 observations="<<total<<" rejected="<<rejected
             <<" gen17 exact="<<exact<<" different="<<nonexact<<" missing="<<missing<<'\n';
}
#endif
int main(int argc,char** argv){
    unit();
#ifdef HULK_STAGE_OPENSSL_TEST
    if(argc==5)corpus(argv[1],argv[2],argv[3],argv[4]);else assert(argc==1);
#else
    (void)argc;(void)argv;
#endif
}
