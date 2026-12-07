#include "Sm3PreparedRelocatedBreakable.h"
#include <cassert>
#include <fstream>
#include <iostream>
#include <iterator>
#ifdef HULK_STAGE_OPENSSL_TEST
#include <openssl/sha.h>
#endif
using namespace hulkpc::sm3;
#ifdef HULK_STAGE_OPENSSL_TEST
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
static std::vector<uint8_t> read(const char* path){
    std::ifstream f(path,std::ios::binary);assert(f);return {std::istreambuf_iterator<char>(f),std::istreambuf_iterator<char>()};
}
static bool hash(std::span<const uint8_t> b,std::array<uint8_t,32>& d){return SHA256(b.data(),b.size(),d.data())!=nullptr;}
static void corpus(const char* gixPath,const char* stagePath,const char* canonicalPath,const char* physicsPath){
    const auto gix=read(gixPath),stages=read(stagePath),canonical=read(canonicalPath),prepared=read(physicsPath);
    GeometryCatalog geometry;assert(geometry.Parse(gix,GeometryBankBytes));
    SourceBreakableStageCatalog catalog;assert(catalog.Parse(stages,geometry));
    PreparedBreakablePhysicsBank bank;assert(bank.Load(canonical,prepared,hash));
    // Explicitly modeled authorities, not proof that these model aliases are
    // present in the game. Physics aliases use the actual pinned bank.
    auto physics=[](uint32_t,const PreparedPhysicsRoot&,std::span<const PreparedPhysicsStage>){return true;};
    auto model=[](uint32_t,uint32_t,const SourceBreakableStage& s,std::span<const GeometryCatalogRecord>,uint32_t& native){native=s.model^0x80000000u;return native!=0;};
    auto modelId=[](uint32_t,uint32_t,uint32_t source,uint32_t& native){native=source^0x80000000u;return native!=0;};
    auto denyPhysics=[](uint32_t,const PreparedPhysicsRoot&,std::span<const PreparedPhysicsStage>){return false;};
    auto denyModel=[](uint32_t,uint32_t,const SourceBreakableStage&,std::span<const GeometryCatalogRecord>,uint32_t&){return false;};
    size_t count=0,negative=0,changedSkeleton=0;
    for(const auto& r:catalog.Records()){
        std::vector<uint8_t> composed;assert(bank.Compose(r.qd,modelId,composed));
        PcRelocatedBreakableImage im;assert(BuildPcRelocatedBreakableImage(composed,base,im));
        auto routes=bank.Stages(r.qd);assert(routes.size()==r.count);PreparedPhysicsRoot root{};assert(bank.Root(r.qd,root));changedSkeleton+=root.sourceSkeleton!=root.targetSkeleton;
        for(uint32_t ordinal=0;ordinal<r.count;++ordinal)for(bool tagged:{false,true}){
            auto m=setup(r.qd,ordinal,tagged,im);
            PreparedRelocatedStage selected{};std::span<const GeometryCatalogRecord> rows;
            auto check=[&]{return ResolvePreparedRelocatedStage(m,object,bank,catalog,geometry,hash,physics,model,selected,rows);};
            assert(check());const auto& s=routes[ordinal];
            assert(selected.source.offset==s.offset&&selected.source.model==s.sourceModel&&selected.source.havok==s.sourceHavok&&selected.nativeHavok==s.targetHavok&&selected.physicalRoot==root);
            assert(selected.nativeModel==(s.sourceModel?s.sourceModel^0x80000000u:0));++count;
            auto mutate=[&](uint32_t at){m.bytes[at]^=1;assert(!check());m.bytes[at]^=1;++negative;};
            for(auto at:{base+44,base+48,base+s.offset+44,base+s.offset+48,base+s.offset+0x18,base+s.offset+0x1c,base+im.classTable,resource+0x200,resource+0x204,resource+0x208,resource+0x210,resource+0x214,resource+0x218,resource+0x21c,metadata(0x9e3a10af)+8,metadata(0x9e3a10af)+12,base})mutate(at);
            assert(!ResolvePreparedRelocatedStage(m,object,bank,catalog,geometry,hash,denyPhysics,model,selected,rows));++negative;
            if(std::any_of(routes.begin(),routes.end(),[](const auto& t){return t.sourceModel!=0;})){
                assert(!ResolvePreparedRelocatedStage(m,object,bank,catalog,geometry,hash,physics,denyModel,selected,rows));++negative;
            }
            assert(selected.source.model==s.sourceModel&&selected.nativeHavok==s.targetHavok);
        }
    }
    assert(count==3418&&changedSkeleton==6);
    std::cout<<"818 prepared records; "<<count<<" relocated observations; "<<negative<<" rejected cases\n";
}
#endif
int main(int argc,char** argv){
#ifdef HULK_STAGE_OPENSSL_TEST
    if(argc==5){corpus(argv[1],argv[2],argv[3],argv[4]);return 0;}assert(argc==1);
#else
    (void)argc;(void)argv;
#endif
    PreparedBreakablePhysicsBank b;assert(!b.Size());
}
