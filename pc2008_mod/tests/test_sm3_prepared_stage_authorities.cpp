#include "Sm3PreparedStageAuthorities.h"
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
static void corpus(char** argv,bool meshless){
    const auto gix=read(argv[1]),stages=read(argv[2]),canonical=read(argv[3]),prepared=read(argv[4]);
    const auto material=read(argv[5]),ownerBank=read(argv[6]),modelBytes=read(argv[7]);
    const auto physicsBank=read(argv[8]),physicsBytes=read(argv[9]);
    GeometryCatalog geometry;assert(geometry.Parse(gix,GeometryBankBytes));
    SourceBreakableStageCatalog catalog;assert(catalog.Parse(stages,geometry));
    PreparedBreakablePhysicsBank bank;assert(bank.Load(canonical,prepared,hash));
    AuthoredMaterialCatalog materials;assert(materials.Parse(material));
    AliasOwnerCrosswalk owners;assert(owners.Load(ownerBank,geometry,materials,hash));
    PreparedPhysicsResourceCatalog resources;assert(resources.Load(physicsBank,hash));
    std::map<uint32_t,std::span<const uint8_t>> actualModels;
    for(size_t p=0;p<modelBytes.size();){
        assert(modelBytes.size()-p>=8);const auto id=GeoU32(modelBytes.data()+p),n=GeoU32(modelBytes.data()+p+4);p+=8;
        assert(n&&n<=modelBytes.size()-p&&actualModels.emplace(id,std::span<const uint8_t>(modelBytes).subspan(p,n)).second);p+=n;
    }
    assert(actualModels.size()==owners.Models().size());
    const auto extra=meshless?read(argv[10]):std::vector<uint8_t>{};
    for(size_t p=0;p<extra.size();){
        assert(extra.size()-p>=8);const auto id=GeoU32(extra.data()+p),n=GeoU32(extra.data()+p+4);p+=8;
        assert(n&&n<=extra.size()-p&&actualModels.emplace(id,std::span<const uint8_t>(extra).subspan(p,n)).second);p+=n;
    }
    assert(actualModels.size()==owners.Models().size()+(meshless?4u:0u));
    auto getModel=[&](uint32_t id){auto it=actualModels.find(id);return it==actualModels.end()?std::span<const uint8_t>{}:it->second;};
    std::map<std::pair<PreparedPhysicsKind,uint32_t>,std::span<const uint8_t>> actualPhysics;
    assert(physicsBytes.size()>=12&&!std::memcmp(physicsBytes.data(),"PHYFIX01",8)&&GeoU32(physicsBytes.data()+8)==resources.Rows().size());
    size_t p=12;
    for(const auto& r:resources.Rows()){
        assert(physicsBytes.size()-p>=20);const auto* d=physicsBytes.data()+p;p+=20;
        assert(GeoU32(d)==uint32_t(r.kind)&&GeoU32(d+4)==r.source&&GeoU32(d+8)==r.target&&GeoU32(d+12)==r.sourceBytes&&GeoU32(d+16)==r.targetBytes);
        assert(r.sourceBytes<=physicsBytes.size()-p);p+=r.sourceBytes;
        assert(r.targetBytes<=physicsBytes.size()-p);auto v=std::span<const uint8_t>(physicsBytes).subspan(p,r.targetBytes);p+=r.targetBytes;
        assert(resources.VerifyTarget(r.kind,r.source,r.target,v,hash)&&actualPhysics.emplace(std::pair{r.kind,r.target},v).second);
    }
    assert(p==physicsBytes.size());
    auto getPhysics=[&](PreparedPhysicsKind kind,uint32_t id){auto it=actualPhysics.find({kind,id});return it==actualPhysics.end()?std::span<const uint8_t>{}:it->second;};
    size_t meshlessRejected=0;
    if(meshless)for(const auto& row:MeshlessModelIdentities){
        SourceBreakableStage s{};s.model=row.source;s.sourceModel=row.sourceDigest;
        uint32_t target=0;assert(VerifyPreparedModelRecord(owners,s,{},getModel,hash,target)&&target==row.native);
        const auto data=getModel(row.native);std::vector<uint8_t> corrupt(data.begin(),data.end());
        auto bad=[&](uint32_t){return std::span<const uint8_t>(corrupt);};
        for(size_t offset:{size_t(0),data.size()/2,data.size()-1}){
            corrupt[offset]^=1;assert(!VerifyPreparedModelRecord(owners,s,{},bad,hash,target)&&target==row.native);corrupt[offset]^=1;++meshlessRejected;
        }
        for(unsigned i=0;i<32;++i){s.sourceModel[i]^=1;assert(!VerifyPreparedModelRecord(owners,s,{},getModel,hash,target)&&target==row.native);s.sourceModel[i]^=1;++meshlessRejected;}
        s.firstGeometry=1;assert(!VerifyPreparedModelRecord(owners,s,{},getModel,hash,target));s.firstGeometry=0;++meshlessRejected;
        s.geometryCount=1;assert(!VerifyPreparedModelRecord(owners,s,{},getModel,hash,target));s.geometryCount=0;++meshlessRejected;
        s.model^=1;assert(!VerifyPreparedModelRecord(owners,s,{},getModel,hash,target));++meshlessRejected;
    }
    auto noModel=[](uint32_t){return std::span<const uint8_t>{};};
    auto noPhysics=[](PreparedPhysicsKind,uint32_t){return std::span<const uint8_t>{};};
    // Runtime ownership/rig compatibility is modeled only. Do not interpret
    // these serialized resource tests as a Havok simulation or live proof.
    auto rig=[](uint32_t,const PreparedPhysicsRoot&,std::span<const PreparedPhysicsStage>){return true;};
    auto denyRig=[](uint32_t,const PreparedPhysicsRoot&,std::span<const PreparedPhysicsStage>){return false;};
    size_t accepted=0,blocked=0,positive=0,negative=0,missing=0,withPhysical=0;
    for(const auto& r:catalog.Records()){
        const auto raw=bank.Canonical(r.qd);auto routes=bank.Stages(r.qd);PreparedPhysicsRoot root{};assert(bank.Root(r.qd,root));
        assert(resources.VerifyReferences(bank,r.qd,getPhysics,hash));
        std::vector<uint8_t> composed;
        auto modelCheck=[&](uint32_t qd,uint32_t ordinal,uint32_t id,uint32_t& native){
            SourceBreakableStage s{};std::span<const GeometryCatalogRecord> meshes;
            return catalog.Resolve(qd,ordinal,raw,geometry,hash,s,meshes)&&s.model==id&&VerifyPreparedModelRecord(owners,s,meshes,getModel,hash,native);
        };
        const bool available=bank.Compose(r.qd,modelCheck,composed);
        if(available)++accepted;else{++blocked;auto phys=bank.Physical(r.qd);composed.assign(phys.begin(),phys.end());}
        PcRelocatedBreakableImage im;assert(BuildPcRelocatedBreakableImage(composed,base,im));
        const bool hasModel=std::any_of(routes.begin(),routes.end(),[](const auto& s){return s.sourceModel!=0;});
        const bool hasPhysical=root.sourceSkeleton||root.sourceMopp||std::any_of(routes.begin(),routes.end(),[](const auto& s){return s.sourceHavok!=0;});
        for(uint32_t ordinal=0;ordinal<r.count;++ordinal)for(bool tagged:{false,true}){
            auto mem=setup(r.qd,ordinal,tagged,im);PreparedRelocatedStage out{};std::span<const GeometryCatalogRecord> selected;
            auto check=[&](auto&& phys,auto&& mod,auto&& rigCheck){return ResolveAuthenticatedPreparedStage(mem,object,bank,catalog,geometry,resources,owners,hash,phys,mod,rigCheck,out,selected);};
            if(!available){assert(!check(getPhysics,getModel,rig)&&!out.source.model&&selected.empty());++missing;continue;}
            assert(check(getPhysics,getModel,rig));++positive;
            const auto before=out;const auto beforeMeshes=selected;
            auto preserved=[&]{assert(out.source.model==before.source.model&&out.nativeModel==before.nativeModel&&out.nativeHavok==before.nativeHavok&&out.physicalRoot==before.physicalRoot&&selected.data()==beforeMeshes.data()&&selected.size()==beforeMeshes.size());};
            assert(out.source.model==routes[ordinal].sourceModel&&out.nativeHavok==routes[ordinal].targetHavok);
            assert(out.nativeModel==GeoU32(composed.data()+72+routes[ordinal].offset+44));
            assert(!check(getPhysics,getModel,denyRig));preserved();++negative;
            if(hasModel){
                assert(!check(getPhysics,noModel,rig));preserved();++negative;
                auto shortModel=[&](uint32_t id){auto b=getModel(id);return b.empty()?b:b.first(b.size()-1);};
                assert(!check(getPhysics,shortModel,rig));preserved();++negative;
            }
            if(hasPhysical){
                assert(!check(noPhysics,getModel,rig));preserved();++negative;++withPhysical;
                auto shortPhysics=[&](PreparedPhysicsKind kind,uint32_t id){auto b=getPhysics(kind,id);return b.empty()?b:b.first(b.size()-1);};
                assert(!check(shortPhysics,getModel,rig));preserved();++negative;
            }
            auto& b=mem.bytes[base+routes[ordinal].offset+48];b^=1;
            assert(!check(getPhysics,getModel,rig));preserved();++negative;
        }
    }
    assert(accepted+blocked==818&&positive+missing==3418&&positive>0&&missing>0);
    std::cout<<"meshless negative="<<meshlessRejected<<" source QDs accepted="<<accepted<<" blocked="<<blocked<<" relocated positive="<<positive<<" unavailable="<<missing<<" positive with physics="<<withPhysical<<" negative="<<negative<<'\n';
}
#endif
int main(int argc,char** argv){
#ifdef HULK_STAGE_OPENSSL_TEST
    if(argc==10||argc==11){corpus(argv,argc==11);return 0;}assert(argc==1);
#else
    (void)argc;(void)argv;
#endif
    AliasOwnerCrosswalk owners;SourceBreakableStage stage{};uint32_t native=123;
    auto provider=[](uint32_t){return std::span<const uint8_t>{};};
    auto hashEmpty=[](std::span<const uint8_t>,std::array<uint8_t,32>&){return false;};
    assert(!VerifyPreparedModelRecord(owners,stage,{},provider,hashEmpty,native)&&native==123);
}
