#include "Sm3PreparedRelocatedBreakable.h"
#include "Sm3PreparedRigOwner.h"
#include "Sm3AliasOwnerCrosswalk.h"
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
    assert(argc==11);auto gix=read(argv[1]),bst=read(argv[2]),wir=read(argv[3]),canonical=read(argv[4]),physical=read(argv[5]),rigBytes=read(argv[6]),ownerBytes=read(argv[7]),qds=read(argv[8]),anim=read(argv[9]),modelFixture=read(argv[10]);
    // Actual source and archive payloads; addresses below are a modeled
    // relocated allocation. Physics authority is deliberately simulated in
    // this test, not evidence of a running Havok instance.
    GeometryCatalog geometry;assert(geometry.Parse(gix,GeometryBankBytes));
    SourceBreakableStageCatalog catalog;assert(catalog.Parse(bst,geometry));
    AuthoredMaterialCatalog materials;assert(materials.Parse(wir));
    PreparedBreakablePhysicsBank bank;assert(bank.Load(canonical,physical,hash));
    PreparedRigOwnerCatalog rig;assert(rig.Load(rigBytes,geometry,materials,hash));
    AliasOwnerCrosswalk owners;assert(owners.Load(ownerBytes,geometry,materials,hash));
    assert(modelFixture.size()>12&&!std::memcmp(modelFixture.data(),"RIGFIX01",8)&&GeoU32(modelFixture.data()+8)==3);
    auto models=entries(modelFixture,12),animations=entries(anim,0);assert(models.size()==3&&animations.size()==13);
    auto getModel=[&](uint32_t id){auto p=models.find(id);return p==models.end()?std::span<const uint8_t>{}:p->second;};
    auto getAnimation=[&](uint32_t id){auto p=animations.find(id);return p==animations.end()?std::span<const uint8_t>{}:p->second;};
    auto model=[&](uint32_t,uint32_t,const SourceBreakableStage& stage,std::span<const GeometryCatalogRecord> meshes,uint32_t& target){
        if(std::any_of(meshes.begin(),meshes.end(),[](const auto& m){return m.paletteCount!=0;}))return rig.Verify(stage,meshes,getModel,hash,target);
        // Authenticate the actual rigid owner record and source geometry.
        const auto& all=owners.Models();const auto it=std::find_if(all.begin(),all.end(),[&](const auto& m){return m.source==stage.model;});
        if(it==all.end()||it->count!=meshes.size()||it->sourceDigest!=stage.sourceModel)return false;
        const auto& rows=owners.Rows();const auto first=std::lower_bound(rows.begin(),rows.end(),it->native,[](const auto& row,uint32_t id){return row.native<id;});
        if(size_t(rows.end()-first)<meshes.size())return false;
        for(size_t j=0;j<meshes.size();++j){const auto& r=first[j];const auto& g=meshes[j];if(r.native!=it->native||r.source!=g.model||r.group!=g.group||r.mesh!=g.mesh||r.surface!=g.surface||r.vertices!=g.vertices||r.indices!=g.indices||r.sourceClass!=g.classId||r.paletteCount!=g.paletteCount)return false;}
        auto b=getModel(it->native);std::array<uint8_t,32> digest{};if(b.empty()||!hash(b,digest)||digest!=it->nativeDigest)return false;target=it->native;return true;
    };
    auto permit=[](uint32_t,const PreparedPhysicsRoot&,std::span<const PreparedPhysicsStage>){return true;};
    auto deny=[](uint32_t,const PreparedPhysicsRoot&,std::span<const PreparedPhysicsStage>){return false;};
    size_t graphs=0,positive=0,negative=0,oldRejects=0;
    for(size_t p=0;p<qds.size();){
        assert(qds.size()-p>=12);uint32_t id=GeoU32(qds.data()+p),n=GeoU32(qds.data()+p+4),m=GeoU32(qds.data()+p+8);p+=12;assert(n<=qds.size()-p);p+=n;assert(m<=qds.size()-p);auto bound=std::span<const uint8_t>(qds).subspan(p,m);p+=m;if(!m)continue;++graphs;
        auto stages=bank.Stages(id);PcRelocatedBreakableImage im;assert(BuildPcRelocatedBreakableImage(bound,base,im));
        for(uint32_t j=0;j<stages.size();++j)for(bool tagged:{false,true}){
            auto mem=setup(id,j,tagged,im);PreparedRelocatedStage out{};std::span<const GeometryCatalogRecord> selected;
            assert(ResolvePreparedRelocatedStageWithAnimations(mem,object,bank,catalog,geometry,hash,permit,model,getAnimation,out,selected));++positive;
            assert(out.nativeModel==GeoU32(bound.data()+72+stages[j].offset+44)&&out.nativeHavok==stages[j].targetHavok);
            const auto saved=out;const auto old=selected;auto unchanged=[&]{assert(out.nativeModel==saved.nativeModel&&out.nativeHavok==saved.nativeHavok&&out.source.model==saved.source.model&&out.physicalRoot==saved.physicalRoot&&selected.data()==old.data()&&selected.size()==old.size());};
            auto missing=[](uint32_t){return std::span<const uint8_t>{};};
            assert(!ResolvePreparedRelocatedStageWithAnimations(mem,object,bank,catalog,geometry,hash,permit,model,missing,out,selected));unchanged();++negative;
            assert(!ResolvePreparedRelocatedStageWithAnimations(mem,object,bank,catalog,geometry,hash,deny,model,getAnimation,out,selected));unchanged();++negative;
            Bytes wrong;auto wrongAnimation=[&](uint32_t k){auto b=getAnimation(k);assert(!b.empty());wrong.assign(b.begin(),b.end());wrong[0]^=1;return std::span<const uint8_t>(wrong);};
            assert(!ResolvePreparedRelocatedStageWithAnimations(mem,object,bank,catalog,geometry,hash,permit,model,wrongAnimation,out,selected));unchanged();++negative;
            auto at=base+BreakableAnimWord(bound,124);mem.bytes[at]^=1;assert(!ResolvePreparedRelocatedStageWithAnimations(mem,object,bank,catalog,geometry,hash,permit,model,getAnimation,out,selected));unchanged();++negative;mem.bytes[at]^=1;
            if(id==0xf9118df6u){assert(!ResolvePreparedRelocatedStage(mem,object,bank,catalog,geometry,hash,permit,model,out,selected));unchanged();++oldRejects;}
        }
    }
    assert(graphs==5&&positive==12&&negative==48&&oldRejects==2);
    std::cout<<"5 actual native QDs, 12 relocated stage/pointer observations, 48 negative cases, 2 old-route rejections\n";
}
