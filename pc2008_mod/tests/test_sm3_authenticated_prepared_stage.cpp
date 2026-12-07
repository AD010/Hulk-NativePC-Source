#include "Sm3PreparedStageAuthorities.h"
#include <cassert>
#include <fstream>
#include <iostream>
#include <iterator>
#include <map>
#include <openssl/sha.h>
using namespace hulkpc::sm3;
using Bytes=std::vector<uint8_t>;
static Bytes read(const char* p){std::ifstream f(p,std::ios::binary);assert(f);return {std::istreambuf_iterator<char>(f),{}};}
static bool hash(std::span<const uint8_t> b,std::array<uint8_t,32>& out){return SHA256(b.data(),b.size(),out.data())!=nullptr;}
struct Memory {
    Bytes bytes=Bytes(0x20000);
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
static std::map<uint32_t,std::span<const uint8_t>> entries(std::span<const uint8_t> raw,size_t at){
    std::map<uint32_t,std::span<const uint8_t>> map;
    while(at<raw.size()){assert(raw.size()-at>=8);uint32_t id=GeoU32(raw.data()+at),n=GeoU32(raw.data()+at+4);at+=8;assert(n&&n<=raw.size()-at&&map.emplace(id,raw.subspan(at,n)).second);at+=n;}
    return map;
}

int main(int argc,char** argv){
    assert(argc==13);
    auto gix=read(argv[1]),bst=read(argv[2]),wir=read(argv[3]),canonical=read(argv[4]),physical=read(argv[5]),rigBytes=read(argv[6]),ownerBytes=read(argv[7]),catalogBytes=read(argv[8]),qds=read(argv[9]),anim=read(argv[10]),modelFixture=read(argv[11]),physicalFixture=read(argv[12]);
    // Actual serialized resource bytes; only the memory witness and the
    // lifetime/ownership callback are modeled. No live game execution.
    GeometryCatalog geometry;assert(geometry.Parse(gix,GeometryBankBytes));
    SourceBreakableStageCatalog catalog;assert(catalog.Parse(bst,geometry));
    AuthoredMaterialCatalog materials;assert(materials.Parse(wir));
    PreparedBreakablePhysicsBank bank;assert(bank.Load(canonical,physical,hash));
    PreparedRigOwnerCatalog rigOwners;assert(rigOwners.Load(rigBytes,geometry,materials,hash));
    AliasOwnerCrosswalk owners;assert(owners.Load(ownerBytes,geometry,materials,hash));
    PreparedPhysicsResourceCatalog resources;assert(resources.Load(catalogBytes,hash));
    auto models=entries(modelFixture,0),animations=entries(anim,0),graphs=entries(qds,0);
    const bool generation403=graphs.size()==403, generation402=graphs.size()==402;
    assert(animations.size()==5&&(generation403?models.size()==766:(generation402?models.size()==764:(graphs.size()==393&&models.size()==750))));
    std::map<std::pair<PreparedPhysicsKind,uint32_t>,std::span<const uint8_t>> physics;
    for(size_t p=0;p<physicalFixture.size();){
        assert(physicalFixture.size()-p>=12);uint32_t kind=GeoU32(physicalFixture.data()+p),id=GeoU32(physicalFixture.data()+p+4),n=GeoU32(physicalFixture.data()+p+8);p+=12;
        assert(kind<=2&&n&&n<=physicalFixture.size()-p&&physics.emplace(std::pair{static_cast<PreparedPhysicsKind>(kind),id},std::span<const uint8_t>(physicalFixture).subspan(p,n)).second);p+=n;
    }
    assert(physics.size()==(generation403?760u:(generation402?758u:745u)));
    auto getModel=[&](uint32_t id){auto p=models.find(id);return p==models.end()?std::span<const uint8_t>{}:p->second;};
    auto getAnimation=[&](uint32_t id){auto p=animations.find(id);return p==animations.end()?std::span<const uint8_t>{}:p->second;};
    auto getPhysical=[&](PreparedPhysicsKind kind,uint32_t id){auto p=physics.find({kind,id});return p==physics.end()?std::span<const uint8_t>{}:p->second;};
    auto deny=[](uint32_t,const PreparedPhysicsRoot&,std::span<const PreparedPhysicsStage>){return false;};
    size_t positive=0,negative=0,rigStages=0,meshless=0,emptyModels=0,physicsRejections=0,animationRejections=0,modelRejections=0,rigRejections=0;
    for(const auto& [id,bound]:graphs){
        auto stages=bank.Stages(id);PcRelocatedBreakableImage im;assert(BuildPcRelocatedBreakableImage(bound,base,im));
        PreparedPhysicsRoot expectedRoot{};assert(bank.Root(id,expectedRoot));
        auto permit=[&](uint32_t qd,const PreparedPhysicsRoot& root,std::span<const PreparedPhysicsStage> rows){return qd==id&&root==expectedRoot&&std::equal(rows.begin(),rows.end(),stages.begin(),stages.end());};
        for(uint32_t j=0;j<stages.size();++j)for(bool tagged:{false,true}){
            auto mem=setup(id,j,tagged,im);PreparedRelocatedStage out{};std::span<const GeometryCatalogRecord> selected;
            auto run=[&](auto&& phy,auto&& mdl,auto&& ani,auto&& lifetime,const auto& rigCatalog){return ResolveAuthenticatedPreparedStageWithAnimations(mem,object,bank,catalog,geometry,resources,owners,rigCatalog,hash,phy,mdl,ani,lifetime,out,selected);};
            if(!run(getPhysical,getModel,getAnimation,permit,rigOwners)){std::cerr<<"positive failed "<<std::hex<<id<<" stage "<<j<<" tagged "<<tagged<<"\n";return 1;}++positive;
            assert(out.nativeModel==GeoU32(bound.data()+72+stages[j].offset+44)&&out.nativeHavok==stages[j].targetHavok&&out.physicalRoot==expectedRoot);
            const bool skinned=std::any_of(selected.begin(),selected.end(),[](const auto& g){return g.paletteCount!=0;});rigStages+=skinned;meshless+=selected.empty()&&out.nativeModel;emptyModels+=!out.nativeModel;
            const auto saved=out;const auto old=selected;auto unchanged=[&]{assert(out.nativeModel==saved.nativeModel&&out.nativeHavok==saved.nativeHavok&&out.source.model==saved.source.model&&out.physicalRoot==saved.physicalRoot&&selected.data()==old.data()&&selected.size()==old.size());};
            assert(!run(getPhysical,getModel,getAnimation,deny,rigOwners));unchanged();++negative;++rigRejections;
            const bool hasPhysics=expectedRoot.sourceSkeleton||expectedRoot.sourceMopp||std::any_of(stages.begin(),stages.end(),[](const auto& x){return x.sourceHavok!=0;});
            if(hasPhysics){auto missing=[](PreparedPhysicsKind,uint32_t){return std::span<const uint8_t>{};};assert(!run(missing,getModel,getAnimation,permit,rigOwners));unchanged();++negative;++physicsRejections;
                Bytes bad;auto corrupt=[&](PreparedPhysicsKind kind,uint32_t k){auto b=getPhysical(kind,k);assert(!b.empty());bad.assign(b.begin(),b.end());bad.back()^=1;return std::span<const uint8_t>(bad);};assert(!run(corrupt,getModel,getAnimation,permit,rigOwners));unchanged();++negative;++physicsRejections;}
            if(std::any_of(stages.begin(),stages.end(),[](const auto& x){return x.sourceModel!=0;})){auto missing=[](uint32_t){return std::span<const uint8_t>{};};assert(!run(getPhysical,missing,getAnimation,permit,rigOwners));unchanged();++negative;++modelRejections;
                Bytes bad;auto corrupt=[&](uint32_t k){auto b=getModel(k);assert(!b.empty());bad.assign(b.begin(),b.end());bad.back()^=1;return std::span<const uint8_t>(bad);};assert(!run(getPhysical,corrupt,getAnimation,permit,rigOwners));unchanged();++negative;++modelRejections;}
            if(BreakableAnimWord(bound,124)) {auto missing=[](uint32_t){return std::span<const uint8_t>{};};assert(!run(getPhysical,getModel,missing,permit,rigOwners));unchanged();++negative;++animationRejections;
                Bytes bad;auto corrupt=[&](uint32_t k){auto b=getAnimation(k);assert(!b.empty());bad.assign(b.begin(),b.end());bad.back()^=1;return std::span<const uint8_t>(bad);};assert(!run(getPhysical,getModel,corrupt,permit,rigOwners));unchanged();++negative;++animationRejections;}
            if(skinned){PreparedRigOwnerCatalog absent;assert(!run(getPhysical,getModel,getAnimation,permit,absent));unchanged();++negative;++rigRejections;}
            mem.bytes[base]^=1;assert(!run(getPhysical,getModel,getAnimation,permit,rigOwners));unchanged();++negative;
        }
    }
    assert(positive==(generation403?1652u:(generation402?1646u:1610u))&&rigStages>0);
    std::cout<<"graphs="<<graphs.size()<<" stage_pointer_observations="<<positive<<" rig_stages="<<rigStages<<" meshless="<<meshless<<" null_models="<<emptyModels<<" negative="<<negative<<" physics_rejections="<<physicsRejections<<" model_rejections="<<modelRejections<<" animation_rejections="<<animationRejections<<" lifetime_or_rig_rejections="<<rigRejections<<"\n";
}
