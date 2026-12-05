#include "Sm3OwnedExternalTextures.h"
#include "Sm3MaterialRuns.h"
#include <cassert>
#include <fstream>
#include <iostream>
#include <iterator>
using namespace hulkpc::sm3;
struct Signs {std::array<uint16_t,2> known{},gamma{},signedSource{};};
using Witness=OwnedExternalTextureWitness<uint32_t>;
struct SmallCatalog {
    std::array<SourceTextureLayout,3> layouts{{{1,0,4,{{1,0x100a0001,11},{2,0x100a0002,12}}},
        {1,1,0,{}},{1,2,2,{{0,0x004a0000,13}}}}};
    const SourceTextureLayout* Find(uint32_t e,unsigned g)const{return e==1&&g<3?&layouts[g]:nullptr;}
};
struct SmallTable {
    MaterialPass pass{{4,0,2},0,3};
    std::array<MaterialRun,3> runs{{{2,3,0,1,0,1,11},{2,3,0,2,1,1,12},{2,3,2,0,2,1,13}}};
    const MaterialPass* Find(uint32_t e,uint32_t o)const{return e==1&&!o?&pass:nullptr;}
    auto Runs(const MaterialPass&)const{return std::span<const MaterialRun>(runs);}
};
static auto Read(const char* p){std::ifstream f(p,std::ios::binary);assert(f);return std::vector<uint8_t>(std::istreambuf_iterator<char>(f),{});}
template<class Catalog,class Table>
static unsigned Exercise(const Catalog& catalog,const Table& table,uint32_t effect,uint32_t ordinal,unsigned& rejected){
    std::array<OwnedSourceTextureBlock,3> blocks;
    std::array<std::array<uint32_t,512>,3> actual{};
    for(unsigned g=0;g<3;++g)assert(blocks[g].InitializeZeroed(*catalog.Find(effect,g)));
    const auto* pass=table.Find(effect,ordinal);assert(pass);
    Signs signs;std::vector<Witness> witnesses;
    for(const auto& r:table.Runs(*pass))if(r.registerSet==3&&r.group!=1){
        for(unsigned j=0;j<r.count;++j){
            unsigned slot=r.slot+j,stage=r.stage-1;const auto bit=uint16_t(1u<<(r.reg+j));
            const auto* f=catalog.Find(effect,r.group)->Find(slot);assert(f);
            auto it=std::find_if(witnesses.begin(),witnesses.end(),[&](const auto& w){return w.group==r.group&&w.slot==slot;});
            if(it==witnesses.end()){
                const uint32_t token=100+unsigned(witnesses.size()),native=1000+token;
                assert(blocks[r.group].SetDirect(f->encoded,token));
                actual[r.group][slot]=native;
                witnesses.push_back({r.group,slot,f->encoded,{SourceTextureReferenceKind::Direct,token},native,false});
            }
            signs.known[stage]|=bit;
        }
    }
    auto reader=[&](unsigned g,unsigned s,uint32_t& out){out=actual[g][s];return out!=0;};
    auto verify=[&](const auto& b,const auto& w,const Signs& sig){return VerifyOwnedExternalTextures(catalog,table,effect,ordinal,b,std::span<const Witness>(w),sig,reader);};
    assert(verify(blocks,witnesses,signs));
    auto badSigns=signs;badSigns.signedSource[1]=1;assert(!verify(blocks,witnesses,badSigns));++rejected;
    badSigns=signs;badSigns.known[1]^=1;assert(!verify(blocks,witnesses,badSigns));++rejected;
    badSigns=signs;badSigns.gamma[1]^=1;assert(!verify(blocks,witnesses,badSigns));++rejected;
    for(size_t i=0;i<witnesses.size();++i){
        auto w=witnesses;w[i].native^=1;assert(!verify(blocks,w,signs));++rejected;
        w=witnesses;w[i].reference.token^=1;assert(!verify(blocks,w,signs));++rejected;
        w=witnesses;w[i].reference.kind=SourceTextureReferenceKind::Owner;assert(!verify(blocks,w,signs));++rejected;
        w=witnesses;w[i].encoded^=0x10000;assert(!verify(blocks,w,signs));++rejected;
        w=witnesses;w[i].pwl=true;assert(!verify(blocks,w,signs));++rejected;
        w=witnesses;w.erase(w.begin()+i);assert(!verify(blocks,w,signs));++rejected;
        w=witnesses;w.push_back(w[i]);assert(!verify(blocks,w,signs));++rejected;
        auto b=blocks;assert(b[witnesses[i].group].SetDirect(witnesses[i].encoded,0));assert(!verify(b,witnesses,signs));++rejected;
        const auto& a=witnesses[i];actual[a.group][a.slot]^=1;assert(!verify(blocks,witnesses,signs));++rejected;actual[a.group][a.slot]^=1;
    }
    if(witnesses.size()>1){
        auto w=witnesses;auto b=blocks;w[1].reference=w[0].reference;
        assert(b[w[1].group].SetDirect(w[1].encoded,w[0].reference.token));
        assert(!verify(b,w,signs));++rejected; // same token, conflicting native identity
        auto& value=actual[w[1].group][w[1].slot];auto saved=value;value=w[1].native=w[0].native;
        assert(verify(b,w,signs));value=saved; // repeated source reference, same identity allowed
    }
    // A genuine PWL witness must exactly cover all physical register routes
    // for the source slot, not only the first use of it.
    for(size_t i=0;i<witnesses.size();++i){
        auto w=witnesses;auto sig=signs;w[i].pwl=true;bool vertex=false;
        for(const auto& r:table.Runs(*pass))if(r.registerSet==3&&r.group==w[i].group&&w[i].slot>=r.slot&&w[i].slot-r.slot<r.count){
            vertex|=r.stage==1;sig.gamma[r.stage-1]|=uint16_t(1u<<(r.reg+w[i].slot-r.slot));
        }
        assert(verify(blocks,w,sig)==!vertex);
    }
    return unsigned(witnesses.size());
}
int main(int argc,char** argv){
    unsigned rejected=0;SmallCatalog small;SmallTable smallTable;
    assert(Exercise(small,smallTable,1,0,rejected)==3);
    if(argc==1){std::cout<<rejected<<" synthetic rejections passed\n";return 0;}
    assert(argc==3);auto m=Read(argv[1]),s=Read(argv[2]);MaterialRuns table;SourceTextureSlotCatalog catalog;
    assert(table.Parse(m)&&catalog.Parse(s,table));
    rejected=0;unsigned passes=0,external=0,slots=0,routes=0;
    for(const auto& l:catalog.Layouts())if(l.group==0){
        for(unsigned o=0;const auto* p=table.Find(l.effect,o);++o){
            unsigned n=Exercise(catalog,table,l.effect,o,rejected);++passes;external+=n!=0;slots+=n;
            for(const auto& r:table.Runs(*p))if(r.registerSet==3&&r.group!=1)routes+=r.count;
        }
    }
    assert(passes==2597&&routes==425);
    std::cout<<passes<<" original passes, "<<external<<" external-textured passes, "<<slots<<" external slot identities, "<<routes<<" source routes, "<<rejected<<" rejected mutations\n";
}
