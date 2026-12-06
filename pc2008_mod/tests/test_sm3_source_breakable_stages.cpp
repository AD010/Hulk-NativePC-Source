#include "Sm3SourceBreakableStages.h"
#include <cassert>
#include <fstream>
#include <iostream>
#include <iterator>
#ifdef HULK_STAGE_OPENSSL_TEST
#include <openssl/sha.h>
#endif
using namespace hulkpc::sm3;
static void put(std::vector<uint8_t>& b,size_t at,uint32_t x){
    for(unsigned i=0;i<4;++i)b.at(at+i)=uint8_t(x>>(8*i));
}
static void unit(){
    std::vector<uint8_t> b(256,0);put(b,0,72);put(b,4,72);put(b,24,184);
    put(b,128,64);put(b,132,1);put(b,180,17);put(b,184,19);
    SourceBreakableStage s{};s.offset=64;s.model=17;s.havok=19;
    SourceBreakableRecord r{};r.qd=123;r.count=1;r.bytes=uint32_t(b.size());r.canonical[0]=12;
    auto hash=[](std::span<const uint8_t>,auto& d){d[0]=12;return true;};
    auto check=[&](){return MatchCanonicalBreakableRecord(r,std::span<const SourceBreakableStage>(&s,1),b,hash);};
    assert(check());
    put(b,180,18);assert(!check());put(b,180,17);
    put(b,128,0xffffffff);assert(!check());put(b,128,64);
    put(b,132,2);assert(!check());put(b,132,1);
    r.canonical[0]=13;assert(!check());
    r.canonical[0]=12;b.pop_back();assert(!check());
}
#ifdef HULK_STAGE_OPENSSL_TEST
static std::vector<uint8_t> read(const char* path){
    std::ifstream f(path,std::ios::binary);assert(f);
    return {std::istreambuf_iterator<char>(f),std::istreambuf_iterator<char>()};
}
static bool hash(std::span<const uint8_t> b,std::array<uint8_t,32>& d){
    return SHA256(b.data(),b.size(),d.data())!=nullptr;
}
#endif
int main(int argc,char** argv){
    unit();
#ifdef HULK_STAGE_OPENSSL_TEST
    if(argc==4){
        auto gix=read(argv[1]),bank=read(argv[2]),fixture=read(argv[3]);
        GeometryCatalog geometry;assert(geometry.Parse(gix,GeometryBankBytes));
        SourceBreakableStageCatalog catalog;assert(catalog.Parse(bank,geometry));
        size_t pos=0,stages=0,meshRefs=0,skinnedRefs=0,rejected=0;
        for(const auto& r:catalog.Records()){
            assert(pos<=fixture.size()&&r.bytes<=fixture.size()-pos);
            auto bytes=std::span<const uint8_t>(fixture).subspan(pos,r.bytes);
            SourceBreakableStage stage;std::span<const GeometryCatalogRecord> meshes;
            for(uint32_t i=0;i<r.count;++i){
                assert(catalog.Resolve(r.qd,i,bytes,geometry,hash,stage,meshes));++stages;
                assert(meshes.size()==stage.geometryCount);
                for(const auto& m:meshes){assert(m.model==stage.model&&m.source==stage.sourceModel);++meshRefs;skinnedRefs+=m.paletteCount!=0;}
                auto wrong=std::vector<uint8_t>(bytes.begin(),bytes.end());
                wrong.at(72+stage.offset+44)^=1;
                assert(!catalog.Resolve(r.qd,i,wrong,geometry,hash,stage,meshes));++rejected;
            }
            assert(!catalog.Resolve(r.qd,r.count,bytes,geometry,hash,stage,meshes));++rejected;
            auto wrong=std::vector<uint8_t>(bytes.begin(),bytes.end());
            wrong.back()^=1;
            assert(!catalog.Resolve(r.qd,0,wrong,geometry,hash,stage,meshes));++rejected;
            assert(!catalog.Resolve(r.qd,0,bytes.first(bytes.size()-1),geometry,hash,stage,meshes));++rejected;
            pos+=r.bytes;
        }
        assert(pos==fixture.size()&&stages==SourceBreakableStageCount);
        // Independently test every invalid geometry span, including model-less rows.
        constexpr size_t start=24+SourceBreakableRecordCount*SourceBreakableRecordBytes;
        for(size_t i=0;i<SourceBreakableStageCount;++i){
            const size_t at=start+i*SourceBreakableStageBytes+28;
            auto corrupt=bank;put(corrupt,at,GeoU32(bank.data()+at)+1);
            assert(!catalog.Parse(corrupt,geometry));++rejected;
        }
        assert(catalog.Records().size()==SourceBreakableRecordCount);
        std::cout<<"records="<<catalog.Records().size()<<" stages="<<stages
                 <<" meshRefs="<<meshRefs<<" skinnedRefs="<<skinnedRefs<<" rejected="<<rejected<<"\n";
    }else assert(argc==1);
#else
    (void)argc;(void)argv;
#endif
}
