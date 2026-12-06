#include "Sm3AliasOwnerCrosswalk.h"
#include "Sm3OriginalFactoryWitness.h"
#ifdef HULK_STAGE_OPENSSL_TEST
#include <openssl/sha.h>
#endif
#include <cassert>
#include <fstream>
#include <iterator>
#include <map>
#include <iostream>
using namespace hulkpc::sm3;
#ifdef HULK_STAGE_OPENSSL_TEST
static bool digest(std::span<const uint8_t> b,std::array<uint8_t,32>& d){return SHA256(b.data(),b.size(),d.data())!=nullptr;}
static std::vector<uint8_t> readFile(const char* p){std::ifstream f(p,std::ios::binary);assert(f);return {std::istreambuf_iterator<char>(f),{}};}
#endif
struct Memory {
    std::map<uint32_t,uint8_t> bytes;
    bool operator()(uint32_t p,void* dst,size_t n)const{
        auto* d=static_cast<uint8_t*>(dst);
        for(size_t i=0;i<n;++i){auto x=bytes.find(p+uint32_t(i));if(x==bytes.end())return false;d[i]=x->second;}
        return true;
    }
    void write(uint32_t p,const void* src,size_t n){
        auto d=static_cast<const uint8_t*>(src);for(size_t i=0;i<n;++i)bytes[p+uint32_t(i)]=d[i];
    }
    void u(uint32_t p,uint32_t v){write(p,&v,4);}
    void arr(uint32_t p,uint32_t ptr,uint32_t count){u(p,ptr|1);u(p+4,count);u(p+8,count);}
};
static void unit(){
    AliasOwnerCrosswalk c;GeometryCatalog g;AuthoredMaterialCatalog m;
    assert(!c.Load({},g,m,[](auto,auto&){return true;}));
    OriginalModelMeshOwner owner{};assert(!c.Find(owner,1)&&!c.Model(1));
}
#ifdef HULK_STAGE_OPENSSL_TEST
static void corpus(char** argv){
    auto bank=readFile(argv[1]),geo=readFile(argv[2]),mat=readFile(argv[3]),fixtures=readFile(argv[4]);
    GeometryCatalog g;AuthoredMaterialCatalog m;
    assert(g.Parse(geo,GeometryBankBytes)&&m.Parse(mat));
    AliasOwnerCrosswalk c;assert(c.Load(bank,g,m,digest));
    const AliasOwnerGeneration* generation=nullptr;
    for(const auto& candidate:AliasOwnerGenerations)if(bank.size()==candidate.Bytes())generation=&candidate;
    assert(generation);
    const size_t models=generation->models,meshes=generation->meshes;
    assert(c.Models().size()==models&&c.Rows().size()==meshes);
    std::map<uint32_t,std::span<const uint8_t>> payloads;
    for(size_t pos=0;pos<fixtures.size();){
        assert(fixtures.size()-pos>=8);const uint32_t id=GeoU32(fixtures.data()+pos),n=GeoU32(fixtures.data()+pos+4);pos+=8;
        assert(n&&n<=fixtures.size()-pos&&payloads.emplace(id,std::span<const uint8_t>(fixtures).subspan(pos,n)).second);pos+=n;
    }
    assert(payloads.size()==models);
    unsigned ok=0,negative=0,aliases=0;
    for(const auto& row:c.Rows()){
        constexpr uint32_t a=0x10000,t=0x20000,gbase=0x30000,meshRows=0x100000,
          surfRows=0x200000,surf=0x210000,mesh=0x220000,material=0x230000,shader=0x240000,name=0x250002;
        auto loaded=payloads.at(row.native);auto nul=std::find(loaded.begin()+6,loaded.end(),0);
        assert(nul!=loaded.end());Memory mem;
        mem.u(a,0x7fd078);mem.u(a+4,name);mem.write(name,loaded.data()+6,size_t(nul-(loaded.begin()+6))+1);
        mem.u(a+0x2c0,t);mem.u(t,0x7fadb8);mem.arr(a+0x200,gbase,row.group+1);mem.arr(t+8,surfRows,row.surface+1);mem.u(surfRows+4*row.surface,surf);
        mem.arr(gbase+row.group*0x38,meshRows,row.mesh+1);mem.u(meshRows+row.mesh*12,mesh);mem.u(meshRows+row.mesh*12+4,0);mem.u(meshRows+row.mesh*12+8,row.surface);
        mem.u(surf,0x7fccdc);mem.u(surf+0xc,material);mem.u(surf+0x24,row.nameHash);mem.u(mesh,0x8021a8);mem.u(mesh+0xc,row.vertices);mem.u(mesh+0x10,row.indices);
        OriginalModelMeshOwner owner{a,row.native,row.group,row.mesh,row.surface,mesh,surf,row.nameHash,material,row.indices/3,row.vertices};
        const OriginalFactorySpec* spec=nullptr;
        for(const auto& candidate:OriginalFactorySpecs)if(candidate.classId==row.pcClass)spec=&candidate;
        assert(spec);mem.u(material,0x007fc2c0);mem.u(material+0x2c,shader);mem.u(shader,0x007fba68);
        mem.u(shader+0xc,spec->type);mem.u(shader+0x10,spec->mode);mem.u(shader+0x18,spec->classId);mem.u(shader+0x30,0x260000);
        mem.u(0x007fba68+0x14,0x005979fd);mem.u(0x007fba68+0x18,0x005c5fdf);
        auto check=[](Memory& r,uint32_t i,uint32_t s,uint32_t cls){OriginalFactoryWitness witness{};return ReadOriginalFactoryWitness(r,i,s,cls,witness);};
        assert(c.Resolve(mem,digest,check,owner,material,shader,loaded)==&row);++ok;aliases+=row.native!=row.source;
        assert(!c.Resolve(mem,digest,check,owner,material+4,shader,loaded));++negative;
        assert(!c.Resolve(mem,digest,check,owner,material,shader+4,loaded));++negative;
        assert(!c.Resolve(mem,digest,check,owner,material,shader,loaded.first(loaded.size()-1)));++negative;
        auto bad=owner;bad.modelId^=1;assert(!c.Resolve(mem,digest,check,bad,material,shader,loaded));++negative;
        mem.u(surf+0xc,material+4);assert(!c.Resolve(mem,digest,check,owner,material,shader,loaded));++negative;mem.u(surf+0xc,material);
        mem.u(mesh+0x10,row.indices+3);assert(!c.Resolve(mem,digest,check,owner,material,shader,loaded));++negative;
    }
    for(size_t offset:{size_t(0),size_t(8),size_t(24),size_t(24+44),bank.size()-1}){
        bank[offset]^=1;assert(!c.Load(bank,g,m,digest));bank[offset]^=1;assert(c.Rows().size()==meshes);++negative;
    }
    GeometryCatalog missing;assert(!c.Load(bank,missing,m,digest));++negative;
    AuthoredMaterialCatalog noMaterials;assert(!c.Load(bank,g,noMaterials,digest));++negative;
    assert(aliases==generation->aliasMeshes&&ok==meshes);std::cout<<"owners="<<ok<<" alias_meshes="<<aliases<<" rejected="<<negative<<'\n';
}
#endif
int main(int argc,char** argv){
    unit();
#ifdef HULK_STAGE_OPENSSL_TEST
    if(argc==1)return 0;
    assert(argc==5);corpus(argv);
#else
    (void)argv;assert(argc==1);
#endif
}
