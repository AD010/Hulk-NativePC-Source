#include "Sm3PcRelocatedBreakable.h"
#include <cassert>
#include <fstream>
#include <iostream>
#include <iterator>
#ifdef HULK_STAGE_OPENSSL_TEST
#include <openssl/sha.h>
#endif
using namespace hulkpc::sm3;
struct Memory {
    std::vector<uint8_t> bytes=std::vector<uint8_t>(0x20000);
    bool operator()(uint32_t a,std::span<uint8_t> dst)const{
        if(a>bytes.size()||dst.size()>bytes.size()-a)return false;
        std::copy_n(bytes.data()+a,dst.size(),dst.data());return true;
    }
    void put(uint32_t a,uint32_t value){assert(a+4<=bytes.size());PcPutWord(bytes,a,value);}
};
static constexpr uint32_t object=0x100,resource=0x400,indirect=0x800,base=0x1000;
static uint32_t metadata(uint32_t key){
    constexpr std::array<uint32_t,6> keys{0x9e3a10af,0x6bf3f4d9,0x52664003,0xbd344f53,0x41ba2835,0xbab06b49};
    auto it=std::find(keys.begin(),keys.end(),key);assert(it!=keys.end());return 0x10000+uint32_t(it-keys.begin())*0x400;
}
static Memory setup(uint32_t qd,uint32_t ordinal,bool tagged,const PcRelocatedBreakableImage& im){
    Memory m;assert(im.payload.size()<0xf000);
    m.put(object,PcBruceBreakableVtable);m.put(object+0x114,resource);m.bytes[object+0xd6]=uint8_t(ordinal);
    m.put(resource+8,PcBreakableQdManager);m.put(resource+12,qd);
    m.put(resource+0x1fc,tagged?base|1u:indirect);m.put(indirect,base);
    m.put(resource+0x200,base);m.put(resource+0x204,uint32_t(im.payload.size()));
    m.put(resource+0x210,base+im.classTable);m.put(resource+0x214,im.classCount);
    std::copy(im.payload.begin(),im.payload.end(),m.bytes.begin()+base);
    for(const auto& f:im.classes){
        const uint32_t meta=metadata(f.key),alloc=meta+0x300;
        m.put(meta+8,PcQdMetadataManager);m.put(meta+12,f.key);m.put(meta+0x1fc,alloc|1u);
        m.put(meta+0x200,alloc);m.put(meta+0x21c,alloc|1u);m.put(meta+0x220,f.key);
        m.put(base+f.offset,meta+0x21c);
    }
    return m;
}
static void unit(){
    PcRelocatedBreakableImage out;
    assert(!BuildPcRelocatedBreakableImage({},base,out));
    assert(PcBreakableClassKey("&bruceclasslib_BruceBreakableData")==0x9e3a10af);
    assert(!PcBreakableClassKey("&bruceclasslib_BruceBreakableOther"));
    Memory m;
    assert(!ReadPcBreakableMetadataOwner(m,0,123));
    assert(!ReadPcBreakableMetadataOwner(m,0xffffffff,123));
    PcRelocatedBreakableImage im;im.payload.resize(256);im.classes.push_back({0,0x9e3a10af});
    im.classTable=240;im.classCount=1;
    auto loaded=setup(123,0,true,im);
    PcBreakableResourceWitness w{};w.stage.resource=resource;w.stage.data=base;
    assert(MatchPcRelocatedBreakableImage(loaded,w,im));
    loaded.bytes[base+8]^=1;assert(!MatchPcRelocatedBreakableImage(loaded,w,im));
}
#ifdef HULK_STAGE_OPENSSL_TEST
static std::vector<uint8_t> read(const char* path){
    std::ifstream f(path,std::ios::binary);assert(f);return {std::istreambuf_iterator<char>(f),std::istreambuf_iterator<char>()};
}
static bool hash(std::span<const uint8_t> b,std::array<uint8_t,32>& d){return SHA256(b.data(),b.size(),d.data())!=nullptr;}
static void corpus(const char* gixPath,const char* stagePath,const char* rawPath,const char* referencePath){
    auto gix=read(gixPath),bank=read(stagePath),canonical=read(rawPath),reference=read(referencePath);
    GeometryCatalog geometry;assert(geometry.Parse(gix,GeometryBankBytes));
    SourceBreakableStageCatalog catalog;assert(catalog.Parse(bank,geometry));
    SourceBreakableRecordBank originals;assert(originals.Load(canonical,catalog,geometry,hash));
    size_t pos=0,refPos=0,total=0,rejected=0,classes=0;
    for(const auto& r:catalog.Records()){
        const auto raw=originals.Find(r.qd);
        assert(raw.size()==r.bytes&&std::equal(raw.begin(),raw.end(),canonical.begin()+pos));
        PcRelocatedBreakableImage im;assert(BuildPcRelocatedBreakableImage(raw,base,im));
        assert(refPos+8<=reference.size()&&GeoU32(reference.data()+refPos)==r.qd);
        const auto refSize=GeoU32(reference.data()+refPos+4);refPos+=8;
        assert(refSize==im.payload.size()&&refSize<=reference.size()-refPos);
        assert(std::equal(im.payload.begin(),im.payload.end(),reference.begin()+refPos));refPos+=refSize;
        classes+=im.classes.size();
        auto invalid=std::vector<uint8_t>(raw.begin(),raw.end());invalid.back()^=0x80;
        PcRelocatedBreakableImage untouched;
        assert(!BuildPcRelocatedBreakableImage(invalid,base,untouched));
        assert(!BuildPcRelocatedBreakableImage(raw,0xfffffffcu,untouched));
        for(uint32_t ordinal=0;ordinal<r.count;++ordinal){
            SourceBreakableStage original{};std::span<const GeometryCatalogRecord> expected;
            assert(catalog.Resolve(r.qd,ordinal,raw,geometry,hash,original,expected));
            for(bool tagged:{false,true}){
                auto m=setup(r.qd,ordinal,tagged,im);
                SourceBreakableStage selected{};std::span<const GeometryCatalogRecord> rows;
                auto check=[&]{return ResolveRelocatedPcSourceStage(m,object,originals,catalog,geometry,hash,selected,rows);};
                assert(check()&&selected.model==original.model&&rows.data()==expected.data());++total;
                const auto mutate=[&](uint32_t at){m.bytes[at]^=1;assert(!check());m.bytes[at]^=1;++rejected;};
                mutate(base+im.classTable); // actual class table pointer
                mutate(base+uint32_t(im.payload.size())-2); // actual type string
                mutate(base+original.offset+0x18); // stage field
                mutate(resource+0x200);mutate(resource+0x204);mutate(resource+0x208);
                mutate(resource+0x210);mutate(resource+0x214);mutate(resource+0x218);mutate(resource+0x21c);
                mutate(metadata(0x9e3a10af)+8);mutate(metadata(0x9e3a10af)+12);mutate(metadata(0x9e3a10af)+0x220);
                mutate(base); // actual root type descriptor
                assert(selected.model==original.model&&rows.data()==expected.data());
            }
        }
        pos+=r.bytes;
    }
    assert(pos==canonical.size()&&refPos==reference.size()&&total==3418&&rejected==total*14);
    std::cout<<"records=818 observations="<<total<<" class fixups="<<classes<<" rejected="<<rejected<<'\n';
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
