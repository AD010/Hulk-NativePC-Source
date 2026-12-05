#include "Sm3SourceTextureSlots.h"
#include "Sm3SourceFetchCatalog.h"
#include "Sm3AuthoredMaterialCatalog.h"
#include "Sm3MaterialRuns.h"
#include <cassert>
#include <fstream>
#include <iostream>
#include <iterator>
using namespace hulkpc::sm3;
static std::vector<uint8_t> Read(const char* p){std::ifstream f(p,std::ios::binary);assert(f);return {std::istreambuf_iterator<char>(f),{}};}
static void Exercise(const SourceTextureLayout& layout){
    OwnedSourceTextureBlock b;assert(b.InitializeZeroed(layout)&&b.Matches(layout));
    for(const auto& f:layout.fields){
        auto e=f.encoded;assert(b.Get(e)&&*b.Get(e)==SourceTextureSlotWords{});
        for(unsigned p=0;p<7;++p){
            assert(b.SetPreset(e,p)&&b.Get(e)->preset==(0x80000000u|p));
            assert(!b.AuthoredId(e)&&b.SetOwner(e,0x12345678u)&&b.Get(e)->owner==0x12345678u&&!b.Get(e)->direct);
            SourceTextureReference ref;assert(b.Reference(e,ref)&&ref.kind==SourceTextureReferenceKind::Owner&&ref.token==0x12345678u);
            assert(b.SetDirect(e,0xfedcba98u)&&!b.Get(e)->owner&&b.Get(e)->direct==0xfedcba98u);
            assert(b.Reference(e,ref)&&ref.kind==SourceTextureReferenceKind::Direct&&ref.token==0xfedcba98u);
            assert(b.Get(e)->preset==(0x80000000u|p)&&b.Overrides().words[f.slot]==(0x80000000u|p)&&b.Overrides().known[f.slot]==1);
            assert(b.SetOwner(e,0)&&b.Reference(e,ref)&&ref==SourceTextureReference{});
            auto saved=*b.Get(e);
            assert(!b.SetPreset(e,7)&&!b.SetOwner(e^0x10000,1)&&!b.SetDirect(e^0x10000,1)&&*b.Get(e)==saved);
        }
    }
    for(unsigned s=0;s<layout.slots;++s)if(!layout.Find(s)){
        assert(!b.Overrides().known[s]&&!b.Get(s)&&!b.SetOwner(s,1));
    }
}
int main(int argc,char** argv){
    SourceTextureLayout example{1,1,4,{{1,0x002a0001,2},{3,0x102a0003,3}}};Exercise(example);
    auto bad=example;bad.fields[0].encoded^=1;OwnedSourceTextureBlock b;assert(b.InitializeZeroed(example)&&!b.InitializeZeroed(bad)&&b.Matches(example));
    assert(argc==1||argc==6);if(argc==1){std::cout<<"typed source texture setters passed\n";return 0;}
    auto mat=Read(argv[1]),slots=Read(argv[2]),wir=Read(argv[3]),sam=Read(argv[4]),fetch=Read(argv[5]);
    MaterialRuns table;assert(table.Parse(mat));SourceTextureSlotCatalog catalog;assert(catalog.Parse(slots,table));
    AuthoredMaterialCatalog materials;assert(materials.Parse(wir));SourceSamplerCatalog samplers;assert(samplers.Parse(sam,table));SourceFetchCatalog fetches;assert(fetches.Parse(fetch,table));
    unsigned fields=0,authored=0,plans=0,simple=0,changed=0,bindingChecks=0;
    std::map<uint32_t,const AuthoredMaterialRecord*> representative;
    for(const auto& l:catalog.Layouts()){Exercise(l);fields+=unsigned(l.fields.size());}
    for(const auto& r:materials.Rows()){
        representative.emplace(r.effect,&r);
        const auto* l=catalog.Find(r.effect,1);assert(l);
        // Test resolver uses distinct opaque tokens, not original resource
        // IDs or COM pointers. Runtime resource resolution is not simulated.
        std::vector<std::pair<uint32_t,uint32_t>> tokens;
        auto resolve=[&](uint32_t id,uint32_t& token){token=0x10000u+unsigned(tokens.size());tokens.emplace_back(id,token);return true;};
        OwnedSourceTextureBlock owner;
        assert(InitializeOwnedAuthoredTextureBlock(*l,r,resolve,owner)&&owner.Matches(*l));
        unsigned at=0;
        for(const auto& f:r.fields)if(f.kind==1){
            const auto* w=owner.Get(f.encoded);assert(w&&w->owner==tokens[at].second&&tokens[at].first==f.words[0]&&!w->direct&&!w->preset);
            assert(owner.AuthoredId(f.encoded)==f.words[0]);
            auto changed=owner;assert(changed.SetPreset(f.encoded,3)&&changed.AuthoredId(f.encoded)==f.words[0]);
            assert(changed.SetOwner(f.encoded,0xabcdu)&&!changed.AuthoredId(f.encoded));
            assert(changed.SetResolvedAuthoredOwner(f.encoded,f.words[0],0xabcdu)&&changed.AuthoredId(f.encoded)==f.words[0]);
            assert(changed.SetDirect(f.encoded,0xabcdu)&&!changed.AuthoredId(f.encoded));
            ++at;++authored;
        }
        assert(at==tokens.size());
        auto fail=[](uint32_t,uint32_t&){return false;};
        if(at)assert(!InitializeOwnedAuthoredTextureBlock(*l,r,fail,owner)&&owner.Matches(*l));
    }
    for(const auto& l:catalog.Layouts())if(l.group==0){
        std::array<OwnedSourceTextureBlock,3> owners;
        for(unsigned g=0;g<3;++g)assert(owners[g].InitializeZeroed(*catalog.Find(l.effect,g)));
        std::array<SourceSamplerOverrideBlock,3> blocks;
        assert(OwnedSourceSamplerBlocks(catalog,l.effect,owners,blocks));
        for(unsigned ordinal=0;const auto* p=table.Find(l.effect,ordinal);++ordinal){
            SourcePixelSamplerPlan plan;
            assert(samplers.Resolve(table,l.effect,ordinal,blocks,plan));++plans;
            const auto* f=fetches.Find(l.effect,ordinal);assert(f);
            NativeSimpleSourceSamplers native;
            simple+=ResolveSimpleSourceSamplers(*f,plan,native);
            for(const auto& r:table.Runs(*p))if(r.stage==2&&r.registerSet==3){
                for(unsigned j=0;j<r.count;++j){
                    const auto* field=catalog.Find(l.effect,r.group)->Find(r.slot+j);assert(field);
                    auto altered=owners;
                    assert(altered[r.group].SetPreset(field->encoded,6));
                    std::array<SourceSamplerOverrideBlock,3> modified;
                    assert(OwnedSourceSamplerBlocks(catalog,l.effect,altered,modified));
                    SourcePixelSamplerPlan after;assert(samplers.Resolve(table,l.effect,ordinal,modified,after));
                    assert(after.states[r.reg+j].preset==6&&after.states[r.reg+j].overrideApplied);
                    ++changed;
                }
            }
        }
    }
    for(const auto& [e,m]:representative){
        std::array<OwnedSourceTextureBlock,3> owners;
        for(unsigned g=0;g<3;++g){
            const auto* l=catalog.Find(e,g);assert(l&&owners[g].InitializeZeroed(*l));
            if(g!=1)for(const auto& f:l->fields)assert(owners[g].SetDirect(f.encoded,f.slot+1));
        }
        auto resolve=[](uint32_t id,uint32_t& token){token=id^0x55aa55aau;return token!=0;};
        assert(InitializeOwnedAuthoredTextureBlock(*catalog.Find(e,1),*m,resolve,owners[1]));
        for(unsigned ordinal=0;const auto* p=table.Find(e,ordinal);++ordinal){
            bool expected=true;
            for(const auto& r:table.Runs(*p))if(r.registerSet==3&&r.group==1)
                for(unsigned j=0;j<r.count;++j)expected&=m->Find(r.slot+j)!=nullptr;
            assert(VerifyOwnedSourceTextureBindings(catalog,table,*m,ordinal,owners)==expected);
            if(!expected)continue;
            ++bindingChecks;
            for(const auto& r:table.Runs(*p))if(r.registerSet==3&&r.group==1)for(unsigned j=0;j<r.count;++j){
                auto changed=owners;
                const auto* f=catalog.Find(e,1)->Find(r.slot+j);assert(f);
                assert(changed[1].SetOwner(f->encoded,0x1234)&&!VerifyOwnedSourceTextureBindings(catalog,table,*m,ordinal,changed));
            }
        }
    }
    // Every field's encoded type bit mutation must reject the whole bank.
    for(unsigned i=0;i<SourceTextureFieldCount;++i){
        auto& byte=slots[20+20*SourceTextureGroupCount+12*i+6];byte^=0x80;
        assert(!catalog.Parse(slots,table)&&catalog.Layouts().size()==SourceTextureGroupCount);byte^=0x80;
    }
    assert(fields==3976&&authored==42357&&plans==2597&&simple==2333&&changed==4419);
    std::cout<<fields<<" typed texture fields, "<<authored<<" authored owner resolutions, "<<plans<<" source plans, "<<simple<<" simple plans, "<<changed<<" override routes, "<<fields<<" corrupt types rejected; "<<bindingChecks<<" authored binding plans checked\n";
}
