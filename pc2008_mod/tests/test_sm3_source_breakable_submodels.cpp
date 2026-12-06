#include "Sm3SourceBreakableSubmodels.h"
#include <cassert>
#include <fstream>
#include <iostream>
#include <iterator>
#ifdef HULK_SUBMODEL_OPENSSL_TEST
#include <openssl/sha.h>
#endif
using namespace hulkpc::sm3;
struct Memory {
    std::vector<uint8_t> bytes=std::vector<uint8_t>(0x20000);
    bool operator()(uint32_t address,std::span<uint8_t> dst)const{
        if(address>bytes.size()||dst.size()>bytes.size()-address)return false;
        std::copy_n(bytes.data()+address,dst.size(),dst.data());return true;
    }
    void put(uint32_t address,uint32_t value){for(unsigned i=0;i<4;++i)bytes.at(address+i)=uint8_t(value>>(i*8));}
};
static Memory setup(uint32_t model,uint32_t groups,std::span<const uint32_t> ids,bool tagged){
    Memory m;m.put(0x100,0x007fd078);m.put(0x108,0x00877860);m.put(0x10c,model);
    m.put(0x304,groups);m.put(0x318,tagged?0x1001:0x800);m.put(0x800,0x1000);
    m.put(0x31c,uint32_t(ids.size()));m.put(0x320,uint32_t(ids.size()));
    for(size_t i=0;i<ids.size();++i)m.put(0x1000+uint32_t(i)*4,ids[i]);
    return m;
}
static void unit(){
    const std::array<uint32_t,4> ids{3,4,3,0};
    assert(FindBreakableSubmodel(ids,3)==0&&FindBreakableSubmodel(ids,0)==3&&FindBreakableSubmodel(ids,9)==-1);
    auto m=setup(7,4,ids,true);PcBreakableModelGroups g;
    assert(ReadPcBreakableModelGroups(m,0x100,g)&&g.ids==std::vector<uint32_t>(ids.begin(),ids.end()));
    m.put(0x31c,5);assert(!ReadPcBreakableModelGroups(m,0x100,g)&&g.count==4);
    std::vector<uint32_t> out{5};assert(!DecodeBreakableSubmodelIds({},out)&&out==std::vector<uint32_t>{5});
}
#ifdef HULK_SUBMODEL_OPENSSL_TEST
static std::vector<uint8_t> read(const char* p){std::ifstream in(p,std::ios::binary);assert(in);return {std::istreambuf_iterator<char>(in),{}};}
static bool hash(std::span<const uint8_t> b,std::array<uint8_t,32>& d){return SHA256(b.data(),b.size(),d.data())!=nullptr;}
#endif
int main(int argc,char** argv){
    unit();
#ifdef HULK_SUBMODEL_OPENSSL_TEST
    if(argc!=6)return 2;
    const auto g=read(argv[1]),f=read(argv[2]),s=read(argv[3]),canonical=read(argv[4]),reference=read(argv[5]);
    GeometryCatalog geometry;assert(geometry.Parse(g,GeometryBankBytes));SourceBreakableStageCatalog stages;assert(stages.Parse(s,geometry));
    SourceBreakableFooterBank bank;assert(bank.Load(f,geometry,hash));
    size_t at=0,refAt=0,observations=0,rejected=0,mainFound=0,disabledFound=0;
    for(const auto& r:stages.Records()){
        const auto raw=std::span<const uint8_t>(canonical).subspan(at,r.bytes);at+=r.bytes;
        for(uint32_t i=0;i<r.count;++i){
            SourceBreakableStage stage;std::span<const GeometryCatalogRecord> meshes;std::span<const uint8_t> footer;
            assert(stages.Resolve(r.qd,i,raw,geometry,hash,stage,meshes));if(!bank.Resolve(stage,footer))continue;
            assert(refAt+24<=reference.size());const auto* p=reference.data()+refAt;
            const uint32_t n=GeoU32(p+12),groups=GeoU32(p+8);assert(GeoU32(p)==r.qd&&GeoU32(p+4)==i);
            const auto main=std::bit_cast<int32_t>(GeoU32(p+16)),disabled=std::bit_cast<int32_t>(GeoU32(p+20));
            refAt+=24;assert(refAt+size_t(n)*4<=reference.size());
            std::vector<uint32_t> ids;assert(DecodeBreakableSubmodelIds(footer,ids)&&ids.size()==n);
            for(uint32_t j=0;j<n;++j)assert(ids[j]==GeoU32(reference.data()+refAt+j*4));
            refAt+=size_t(n)*4;mainFound+=main>=0;disabledFound+=disabled>=0;
            for(bool tag:{false,true}){
                auto m=setup(stage.model,groups,ids,tag);SourceBreakableSubmodels out;
                auto check=[&]{return ResolvePcBreakableSubmodels(m,0x100,stage,footer,meshes,out);};
                assert(check()&&out.model==stage.model&&out.groupCount==groups&&out.main==main&&out.disabled==disabled);++observations;
                for(auto [address,value]:std::array<std::pair<uint32_t,uint32_t>,4>{{{0x100,0},{0x108,1},{0x10c,stage.model^1u},{0x31c,10001}}}){
                    const auto old=GeoU32(m.bytes.data()+address);m.put(address,value);assert(!check());m.put(address,old);++rejected;
                }
                if(n){const auto old=ids.front();m.put(0x1000,old^1u);assert(!check());m.put(0x1000,old);++rejected;}
            }
        }
    }
    assert(at==canonical.size()&&refAt==reference.size()&&observations==1720);
    std::cout<<"observations="<<observations<<" rejects="<<rejected<<" main_found="<<mainFound<<" disabled_found="<<disabledFound<<'\n';
#else
    (void)argc;(void)argv;
#endif
}
