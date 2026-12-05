#include "Sm3WorldSignedSources.h"
#include <cassert>
#include <fstream>
#include <iterator>
#include <iostream>
#include "Sm3WorldMaterialCatalog.h"
#include "Sm3MaterialRuns.h"
using namespace hulkpc::sm3;
static std::array<uint8_t,32> decode(std::string_view s){
    std::array<uint8_t,32> a{};auto digit=[](char c){return unsigned(c<='9'?c-'0':c-'a'+10);};
    for(unsigned i=0;i<32;++i)a[i]=uint8_t(digit(s[2*i])*16+digit(s[2*i+1]));
    return a;
}
static std::vector<uint8_t> read(const char* p){
    std::ifstream f(p,std::ios::binary);assert(f);return {std::istreambuf_iterator<char>(f),{}};
}
int main(int argc,char** argv){
    WorldTextureRecord r{SignedWorldPins[0].id,4,128+80*8,113,8,8,2,decode(SignedWorldPins[0].sha)};
    assert(IsVerifiedSignedWorldTexture(r));r.digest[0]^=1;assert(!IsVerifiedSignedWorldTexture(r));r.digest[0]^=1;
    auto extra=r;extra.id=0x8cf38e71u;assert(IsVerifiedSignedWorldTexture(extra));
    extra.digest[0]^=1;assert(!IsVerifiedSignedWorldTexture(extra));
    r.format=21;assert(!IsVerifiedSignedWorldTexture(r));r.format=113;
    WorldMaterialWire m{};m.textures[3]=r.id;
    WorldPassNeeds needs{};needs.materialTextures=8;needs.materialSamplers[1][3]=6;
    WorldResolvedSigns signs{};signs.signedSource[1]=6;signs.occupied[1]=6;
    WorldExternalSigns external{};
    auto find=[&](uint32_t k){return k==r.id?&r:nullptr;};
    assert(ValidateSignedWorldSources(m,needs,signs,external,find));
    signs.signedSource[1]=2;assert(!ValidateSignedWorldSources(m,needs,signs,external,find));
    signs.signedSource[1]=6;external.signedSource[1]=2;assert(!ValidateSignedWorldSources(m,needs,signs,external,find));
    external={};needs.externalSamplers[1]=2;assert(!ValidateSignedWorldSources(m,needs,signs,external,find));
    needs.externalSamplers[1]=0;signs.gamma[1]=4;assert(!ValidateSignedWorldSources(m,needs,signs,external,find));
    signs.gamma[1]=0;m.textures[3]^=1;assert(!ValidateSignedWorldSources(m,needs,signs,external,find));
    signs.signedSource[1]=0;assert(ValidateSignedWorldSources(m,needs,signs,external,find));
    if(argc==1)return 0;
    assert(argc==6);
    WorldTextureCatalog catalog;auto cat=read(argv[1]);
    assert(catalog.Parse(cat,WorldTextureArchiveBytes9));
    for(const auto& p:SignedWorldPins){
        if(p.id==0x8cf38e71u)continue; // supplemental catalog, not legacy Metal/Plastic subset
        const auto* v=catalog.Find(p.id);assert(v&&IsVerifiedSignedWorldTexture(*v));
    }
    WorldGammaPlan plan;assert(plan.Parse(read(argv[2]),read(argv[3])));
    WorldMaterialCatalog materials;assert(materials.Parse(read(argv[4])));
    MaterialRuns runs;assert(runs.Parse(read(argv[5])));
    unsigned routes=0,surfaces=0;
    for(const auto& row:plan.Rows()){
        if(!row.signedSource[0]&&!row.signedSource[1])continue;
        ++routes;bool found=false;
        for(const auto& mat:materials.Rows()){
            if(mat.key!=row.key||mat.material.effect!=row.effect)continue;
            found=true;++surfaces;WorldPassNeeds n{};
            assert(GetWorldPassNeeds(runs,mat.material,row.ordinal,n));
            assert(MatchesWorldGammaRoute(mat.material,n,row.ordinal,row,
                [&](uint32_t id,WorldSourceSign& mode){return plan.Sign(id,mode);}));
            WorldExternalSigns ext{};ext.known=row.external;
            WorldResolvedSigns resolved{};assert(plan.Resolve(row.effect,row.ordinal,row.key,ext,resolved));
            assert(ValidateSignedWorldSources(mat.material,n,resolved,ext,[&](uint32_t k){return catalog.Find(k);}));
        }
        assert(found);
    }
    std::cout<<"verified signed routes="<<routes<<" surface passes="<<surfaces<<"\n";
    assert(routes==488&&surfaces==536);
}
