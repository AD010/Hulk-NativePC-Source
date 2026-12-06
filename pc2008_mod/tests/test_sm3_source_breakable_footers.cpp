#include "Sm3SourceBreakableFooters.h"
#include <cassert>
#include <fstream>
#include <iostream>
#include <iterator>
#ifdef HULK_FOOTER_OPENSSL_TEST
#include <openssl/sha.h>
#endif
using namespace hulkpc::sm3;
#ifdef HULK_FOOTER_OPENSSL_TEST
static std::vector<uint8_t> read(const char* p){std::ifstream in(p,std::ios::binary);assert(in);return {std::istreambuf_iterator<char>(in),{}};}
static bool hash(std::span<const uint8_t> b,std::array<uint8_t,32>& d){return SHA256(b.data(),b.size(),d.data())!=nullptr;}
#endif
int main(int argc,char** argv){
    SourceBreakableFooterBank bank;GeometryCatalog geometry;
    SourceBreakableStage stage{};std::span<const uint8_t> out;
    assert(!bank.Resolve(stage,out));
    auto nohash=[](std::span<const uint8_t>,std::array<uint8_t,32>&){return false;};
    assert(!bank.Load({},geometry,nohash));
#ifdef HULK_FOOTER_OPENSSL_TEST
    if(argc!=5)return 2;
    const auto g=read(argv[1]),b=read(argv[2]),s=read(argv[3]),canonical=read(argv[4]);
    assert(geometry.Parse(g,GeometryBankBytes));SourceBreakableStageCatalog stages;assert(stages.Parse(s,geometry));
    assert(bank.Load(b,geometry,hash));assert(bank.Rows().size()==812);
    size_t offset=0,selected=0,missing=0;std::map<uint32_t,size_t> models;
    for(const auto& r:stages.Records()){
        auto raw=std::span<const uint8_t>(canonical).subspan(offset,r.bytes);offset+=r.bytes;
        for(uint32_t i=0;i<r.count;++i){
            std::span<const GeometryCatalogRecord> meshes;assert(stages.Resolve(r.qd,i,raw,geometry,hash,stage,meshes));
            if(!bank.Resolve(stage,out)){++missing;continue;}
            ++selected;++models[stage.model];assert(out.size()>=116);
            const auto saved=out;stage.sourceModel[0]^=1;assert(!bank.Resolve(stage,out)&&out.data()==saved.data());
        }
    }
    assert(offset==canonical.size()&&models.size()==812&&selected+missing==1709);
    for(size_t pos:{size_t(0),size_t(12),size_t(20),size_t(24),size_t(28),size_t(32),size_t(40),size_t(48),size_t(112),b.size()-1}){
        auto corrupt=b;corrupt[pos]^=1;assert(!bank.Load(std::move(corrupt),geometry,hash));assert(bank.Rows().size()==812);
    }
    std::cout<<"models="<<models.size()<<" stage_refs="<<selected<<" others="<<missing<<" rejected bank mutations=10\n";
#else
    (void)argc;(void)argv;
#endif
}
