#include "Sm3PreparedPhysicsResources.h"
#include <cassert>
#include <fstream>
#include <iostream>
#include <iterator>
#ifdef HULK_STAGE_OPENSSL_TEST
#include <openssl/sha.h>
#endif
using namespace hulkpc::sm3;
#ifdef HULK_STAGE_OPENSSL_TEST
static bool hash(std::span<const uint8_t> bytes,std::array<uint8_t,32>& digest){return SHA256(bytes.data(),bytes.size(),digest.data())!=nullptr;}
static std::vector<uint8_t> read(const char* path){std::ifstream f(path,std::ios::binary);assert(f);return {std::istreambuf_iterator<char>(f),{}};}
static void corpus(const char* catalogPath,const char* fixturePath,const char* canonicalPath,const char* preparedPath){
    const auto manifest=read(catalogPath),fixture=read(fixturePath),canonical=read(canonicalPath),prepared=read(preparedPath);
    PreparedPhysicsResourceCatalog catalog;assert(catalog.Load(manifest,hash));assert(catalog.Rows().size()==2719);
    PreparedBreakablePhysicsBank bank;assert(bank.Load(canonical,prepared,hash));
    assert(fixture.size()>=12&&!std::memcmp(fixture.data(),"PHYFIX01",8)&&PhysicsBankWord(fixture.data()+8)==2719);
    std::map<std::pair<PreparedPhysicsKind,uint32_t>,std::span<const uint8_t>> actual;
    size_t at=12,negatives=0;
    for(const auto& row:catalog.Rows()){
        assert(fixture.size()-at>=20);const auto* p=fixture.data()+at;at+=20;
        assert(PhysicsBankWord(p)==static_cast<uint32_t>(row.kind)&&PhysicsBankWord(p+4)==row.source&&PhysicsBankWord(p+8)==row.target&&PhysicsBankWord(p+12)==row.sourceBytes&&PhysicsBankWord(p+16)==row.targetBytes);
        assert(row.sourceBytes<=fixture.size()-at);auto src=std::span<const uint8_t>(fixture).subspan(at,row.sourceBytes);at+=row.sourceBytes;
        assert(row.targetBytes<=fixture.size()-at);auto dst=std::span<const uint8_t>(fixture).subspan(at,row.targetBytes);at+=row.targetBytes;
        assert(catalog.VerifySource(row.kind,row.source,src,hash)&&catalog.VerifyTarget(row.kind,row.source,row.target,dst,hash));
        assert(actual.emplace(std::pair{row.kind,row.target},dst).second);
        assert(!catalog.VerifyTarget(row.kind,row.source,row.target^1u,dst,hash));++negatives;
        assert(!catalog.VerifyTarget(row.kind,row.source,row.target,dst.first(dst.size()-1),hash));++negatives;
        auto corrupt=std::vector<uint8_t>(dst.begin(),dst.end());corrupt.back()^=1;assert(!catalog.VerifyTarget(row.kind,row.source,row.target,corrupt,hash));++negatives;
        corrupt.assign(src.begin(),src.end());corrupt.back()^=1;assert(!catalog.VerifySource(row.kind,row.source,corrupt,hash));++negatives;
    }
    assert(at==fixture.size());
    auto provider=[&](PreparedPhysicsKind kind,uint32_t target){const auto i=actual.find({kind,target});return i==actual.end()?std::span<const uint8_t>{}:i->second;};
    std::array<size_t,3> occurrences{};size_t pos=16,verified=0,withDeps=0;
    for(size_t i=0;i<818;++i){const auto id=PhysicsBankWord(prepared.data()+pos),n=PhysicsBankWord(prepared.data()+pos+4);pos+=8+n;
        assert(catalog.VerifyReferences(bank,id,provider,hash));++verified;PreparedPhysicsRoot root{};assert(bank.Root(id,root));
        occurrences[0]+=bool(root.sourceSkeleton);occurrences[1]+=bool(root.sourceMopp);bool deps=root.sourceSkeleton||root.sourceMopp;
        for(const auto& s:bank.Stages(id)){occurrences[2]+=bool(s.sourceHavok);deps|=bool(s.sourceHavok);}
        if(deps){auto missing=[](PreparedPhysicsKind,uint32_t){return std::span<const uint8_t>{};};assert(!catalog.VerifyReferences(bank,id,missing,hash));++negatives;++withDeps;}
    }
    assert(pos==prepared.size()&&verified==818&&(occurrences==std::array<size_t,3>{13,1,1621}));
    assert(!catalog.VerifyReferences(bank,0,provider,hash));++negatives;
    auto corrupt=manifest;corrupt.back()^=1;assert(!catalog.Load(corrupt,hash)&&catalog.Rows().size()==2719);++negatives;
    std::cout<<"2719 source and native resources; "<<verified<<" QD graphs; "<<withDeps<<" with non-null physics refs; "<<negatives<<" rejected cases\n";
}
#endif
int main(int argc,char** argv){
    PreparedPhysicsResourceCatalog catalog;auto noHash=[](std::span<const uint8_t>,std::array<uint8_t,32>&){return false;};
    assert(!catalog.Load({},noHash)&&catalog.Rows().empty());
#ifdef HULK_STAGE_OPENSSL_TEST
    if(argc==5)corpus(argv[1],argv[2],argv[3],argv[4]);else assert(argc==1);
#else
    (void)argc;(void)argv;
#endif
}
