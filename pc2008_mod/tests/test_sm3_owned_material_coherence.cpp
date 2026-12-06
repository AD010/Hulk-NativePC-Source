#include "Sm3OwnedExternalTextures.h"
#include "Sm3MaterialRuns.h"
#include <cassert>
#include <fstream>
#include <iostream>
#include <iterator>
#include <map>
using namespace hulkpc::sm3;
struct Field {uint32_t slot,kind,width,nameCrc,encoded;std::array<uint32_t,4> words;};
struct Record {
    uint32_t effect{},slots{};
    std::vector<Field> fields;
    const Field* Find(unsigned slot)const{
        auto i=std::find_if(fields.begin(),fields.end(),[&](const auto& f){return f.slot==slot;});
        return i==fields.end()?nullptr:&*i;
    }
};
using Witness=OwnedExternalTextureWitness<uint32_t>;
struct SmallCatalog{
    std::array<SourceTextureLayout,3> l{{{1,0,1,{{0,0x100a0000,9}}},
        {1,1,2,{{0,0x002a0000,10},{1,0x002a0001,11}}},{1,2,0,{}}}};
    const SourceTextureLayout* Find(uint32_t e,unsigned g)const{return e==1&&g<3?&l[g]:nullptr;}
};
struct SmallTable{
    MaterialPass p{{1,2,0},0,3};
    std::array<MaterialRun,3> r{{{2,3,0,0,0,1,9},{2,3,1,0,1,1,10},{2,3,1,1,2,1,11}}};
    const MaterialPass* Find(uint32_t e,uint32_t o)const{return e==1&&!o?&p:nullptr;}
    auto Runs(const MaterialPass&)const{return std::span<const MaterialRun>(r);}
};
static void Small(){
    SmallCatalog c;SmallTable t;
    Record m{1,2,{{0,1,1,10,0x002a0000,{7,0,0,0}},{1,1,1,11,0x002a0001,{8,0,0,0}}}};
    std::array<OwnedSourceTextureBlock,3> b;
    for(unsigned g=0;g<3;++g)assert(b[g].InitializeZeroed(*c.Find(1,g)));
    assert(b[1].SetResolvedAuthoredOwner(0x002a0000,7,100));
    assert(b[1].SetResolvedAuthoredOwner(0x002a0001,8,101));
    auto before=*b[1].Get(0x002a0001);
    assert(!b[1].SetResolvedAuthoredOwner(0x002a0001,8,100));
    assert(*b[1].Get(0x002a0001)==before&&b[1].AuthoredId(0x002a0001)==8);
    std::array<uint32_t,2> tex{1000,1001};
    uint32_t mode=0;
    auto read=[&](unsigned s,uint32_t& out){out=tex[s];return true;};
    auto sign=[&](uint32_t,uint32_t& out){out=mode;return true;};
    std::vector<Witness> ext{{0,0,0x100a0000,{SourceTextureReferenceKind::Owner,100},1000,false}};
    auto check=[&](){return VerifyOwnedMaterialTextureCoherence(c,t,m,0,b,std::span<const Witness>(ext),read,sign);};
    assert(check());ext[0].native=1001;assert(!check());ext[0].native=1000;
    ext[0].pwl=true;assert(!check());mode=1;assert(check());mode=2;assert(!check());
    ext.clear();mode=0;
    assert(check());tex[0]=0;assert(!check());tex[0]=1000;
    // Same ID and owner is legal, but native resolution must be consistent.
    m.fields[1].words[0]=7;
    assert(b[1].SetResolvedAuthoredOwner(0x002a0001,7,100));
    assert(!check());tex[1]=1000;assert(check());
    assert(b[1].SetDirect(0x002a0001,100));assert(!check());
    // Failed initialization must not replace an existing valid state.
    m.fields[1].words[0]=8;
    auto alias=[](uint32_t,uint32_t& token){token=100;return true;};
    assert(!InitializeOwnedAuthoredTextureBlock(*c.Find(1,1),m,alias,b[1]));
    assert(b[1].Get(0x002a0001)->direct==100);
}
static auto Read(const char* p){std::ifstream f(p,std::ios::binary);assert(f);return std::vector<uint8_t>(std::istreambuf_iterator<char>(f),{});}
static uint32_t U(const uint8_t* p){return uint32_t(p[0])|uint32_t(p[1])<<8|uint32_t(p[2])<<16|uint32_t(p[3])<<24;}
int main(int argc,char** argv){
    Small();
    if(argc==1){std::cout<<"synthetic coherence regression passed\n";return 0;}
    assert(argc==4);auto mat=Read(argv[1]),tsl=Read(argv[2]),wir=Read(argv[3]);
    MaterialRuns table;SourceTextureSlotCatalog catalog;assert(table.Parse(mat)&&catalog.Parse(tsl,table));
    assert(wir.size()==3320488&&!std::memcmp(wir.data(),"HSM3WIR2",8)&&U(wir.data()+8)==2&&U(wir.data()+12)==11622);
    size_t at=16;unsigned records=0,ids=0,conflicting=0,plans=0,used=0,mutations=0;
    for(unsigned n=0;n<11622;++n){
        assert(at+40<=wir.size());const auto* r=wir.data()+at;at+=40;
        Record m{U(r+12),U(r+20),{}};const auto count=U(r+32);
        assert(count<513&&at+36ull*count<=wir.size());
        for(unsigned i=0;i<count;++i,at+=36){
            const auto* f=wir.data()+at;
            m.fields.push_back({U(f),U(f+4),U(f+8),U(f+12),U(f+16),{U(f+20),U(f+24),U(f+28),U(f+32)}});
        }
        const auto* l=catalog.Find(m.effect,1);assert(l);
        std::array<OwnedSourceTextureBlock,3> b;
        for(unsigned g=0;g<3;++g)assert(b[g].InitializeZeroed(*catalog.Find(m.effect,g)));
        std::map<uint32_t,uint32_t> tokens;
        auto resolve=[&](uint32_t id,uint32_t& token){auto [i,inserted]=tokens.emplace(id,unsigned(tokens.size()+1));(void)inserted;token=i->second;++ids;return true;};
        assert(InitializeOwnedAuthoredTextureBlock(*l,m,resolve,b[1]));++records;
        if(tokens.size()>1){
            auto alias=[](uint32_t,uint32_t& token){token=1;return true;};
            assert(!InitializeOwnedAuthoredTextureBlock(*l,m,alias,b[1]));++conflicting;
        }
        auto read=[&](unsigned slot,uint32_t& out){const auto* f=m.Find(slot);if(!f||f->kind!=1)return false;out=tokens.at(f->words[0])+100;return true;};
        // Simulated native identity/sign only: validates source token coherence,
        // not real texture content or D3D9 execution.
        auto sign=[](uint32_t,uint32_t& mode){mode=0;return true;};
        for(unsigned o=0;const auto* pass=table.Find(m.effect,o);++o){
            bool covered=true;std::vector<unsigned> slots;
            for(const auto& run:table.Runs(*pass))if(run.registerSet==3&&run.group==1){
                for(unsigned j=0;j<run.count;++j){const auto slot=run.slot+j;
                    const auto* f=m.Find(slot);
                    if(!f||f->kind!=1)covered=false;
                    else if(std::find(slots.begin(),slots.end(),slot)==slots.end())slots.push_back(slot);
                }
            }
            if(!covered)continue;
            std::vector<Witness> ext;
            assert(VerifyOwnedMaterialTextureCoherence(catalog,table,m,o,b,std::span<const Witness>(ext),read,sign));
            ++plans;used+=unsigned(slots.size());
            if(!slots.empty()){
                const auto slot=slots.front();const auto* f=l->Find(slot);
                SourceTextureReference ref;assert(b[1].Reference(f->encoded,ref));
                uint32_t native=0;assert(read(slot,native));
                // Hypothetical external reuse: compare against real pass's
                // material slot token. Full external route validation is separate.
                ext.push_back({0,0,0,ref,native,false});
                assert(VerifyOwnedMaterialTextureCoherence(catalog,table,m,o,b,std::span<const Witness>(ext),read,sign));
                ext[0].native^=1;
                assert(!VerifyOwnedMaterialTextureCoherence(catalog,table,m,o,b,std::span<const Witness>(ext),read,sign));++mutations;
                ext[0].native=native;ext[0].pwl=true;
                assert(!VerifyOwnedMaterialTextureCoherence(catalog,table,m,o,b,std::span<const Witness>(ext),read,sign));++mutations;
            }
        }
    }
    assert(at==wir.size()&&records==11622&&ids==42357);
    std::cout<<records<<" records, "<<ids<<" authored texture resolutions, "<<conflicting<<" owner-alias rejections, "
        <<plans<<" covered passes, "<<used<<" material slot uses, "<<mutations<<" cross-group mutations rejected\n";
}
