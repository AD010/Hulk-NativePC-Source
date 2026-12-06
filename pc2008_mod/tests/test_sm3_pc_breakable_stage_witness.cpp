#include "Sm3PcBreakableStageWitness.h"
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
static Memory setup(uint32_t count,uint32_t ordinal,bool tagged){
    Memory m;m.put(object,PcBruceBreakableVtable);m.put(object+0x114,resource);
    m.put(object+0x118,0x20);m.put(resource+0x1fc,tagged?(data-0x20)|1u:indirect);
    m.put(indirect,data-0x20);m.put(data+0x38,stages);m.put(stages-4,count);
    m.bytes[object+0xd6]=uint8_t(ordinal);return m;
}
static void unit(){
    auto m=setup(3,1,true);PcBreakableStageWitness w{};
    m.put(stages+92+0x2c,17);assert(ObservePcBreakableStage(m,object,w));
    assert(w.ordinal==1&&w.record==stages+92&&w.model==17&&w.data==data);
    const auto saved=w;
    m.put(object,0);assert(!ObservePcBreakableStage(m,object,w)&&w==saved);
    m.put(object,PcBruceBreakableVtable);m.bytes[object+0xd6]=128;
    assert(!ObservePcBreakableStage(m,object,w)&&w==saved);
    m.bytes[object+0xd6]=3;assert(!ObservePcBreakableStage(m,object,w));
    m.bytes[object+0xd6]=1;m.put(resource+0x1fc,indirect);
    assert(ObservePcBreakableStage(m,object,w)&&w==saved);
    m.put(indirect,0xfffffff0);assert(!ObservePcBreakableStage(m,object,w));
    m.put(indirect,data-0x20);m.put(data+0x38,0xfffffffc);
    assert(!ObservePcBreakableStage(m,object,w));
    m.put(data+0x38,stages);m.put(stages-4,0xffffffff);
    assert(!ObservePcBreakableStage(m,object,w));m.put(stages-4,3);
    unsigned reads=0;
    auto moving=[&](uint32_t addr,std::span<uint8_t> dst){
        if(addr==object+0xd6&&++reads==2)m.bytes[addr]=2;
        return m(addr,dst);
    };
    assert(!ObservePcBreakableStage(moving,object,w)&&w==saved);
}
#ifdef HULK_STAGE_OPENSSL_TEST
static std::vector<uint8_t> read(const char* path){
    std::ifstream f(path,std::ios::binary);assert(f);
    return {std::istreambuf_iterator<char>(f),std::istreambuf_iterator<char>()};
}
static bool hash(std::span<const uint8_t> b,std::array<uint8_t,32>& d){return SHA256(b.data(),b.size(),d.data())!=nullptr;}
#endif
int main(int argc,char** argv){
    unit();
#ifdef HULK_STAGE_OPENSSL_TEST
    if(argc==4){
        auto gix=read(argv[1]),bank=read(argv[2]),fixture=read(argv[3]);
        GeometryCatalog geometry;assert(geometry.Parse(gix,GeometryBankBytes));
        SourceBreakableStageCatalog catalog;assert(catalog.Parse(bank,geometry));
        size_t pos=0,total=0,rejected=0;
        for(const auto& r:catalog.Records()){
            assert(r.bytes<=fixture.size()-pos&&r.count<=128);
            auto canonical=std::span<const uint8_t>(fixture).subspan(pos,r.bytes);
            for(uint32_t ordinal=0;ordinal<r.count;++ordinal){
                SourceBreakableStage s{};std::span<const GeometryCatalogRecord> meshes;
                assert(catalog.Resolve(r.qd,ordinal,canonical,geometry,hash,s,meshes));
                for(bool tagged:{false,true}){
                    auto m=setup(r.count,ordinal,tagged);
                    const uint32_t at=stages+92*ordinal;
                    std::copy_n(canonical.data()+72+s.offset,92,m.bytes.data()+at);
                    PcBreakableStageWitness w{};assert(ObservePcBreakableStage(m,object,w));
                    assert(MatchesPcSourceStageFields(w,ordinal,s));++total;
                    for(uint32_t offset:{0x2cu,0x30u,0x34u,0x38u,0x3cu}){
                        m.bytes[at+offset]^=1;assert(ObservePcBreakableStage(m,object,w));
                        assert(!MatchesPcSourceStageFields(w,ordinal,s));++rejected;m.bytes[at+offset]^=1;
                    }
                }
            }
            pos+=r.bytes;
        }
        assert(pos==fixture.size()&&total==2*SourceBreakableStageCount);
        std::cout<<"stage observations="<<total<<" mismatched fields rejected="<<rejected<<'\n';
    }else assert(argc==1);
#else
    (void)argc;(void)argv;
#endif
}
