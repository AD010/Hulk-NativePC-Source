#include "Sm3SourceFetchCatalog.h"
#include "Sm3MaterialRuns.h"
#include <cassert>
#include <fstream>
#include <iostream>
#include <iterator>
using namespace hulkpc::sm3;
static std::vector<uint8_t> Read(const char* path){std::ifstream f(path,std::ios::binary);assert(f);return {std::istreambuf_iterator<char>(f),{}};}
static uint32_t U(const uint8_t* p){return uint32_t(p[0])|uint32_t(p[1])<<8|uint32_t(p[2])<<16|uint32_t(p[3])<<24;}
static void TestSimple(){
    SourceFetchPass pass{};pass.psInherited=1;pass.psSamples=1;
    SourcePixelSamplerPlan source{};source.occupied=1;
    NativeSimpleSourceSamplers out;
    const std::array<uint32_t,7> min{1,2,2,2,3,3,3},mip{1,1,2,2,2,2,2},aniso{1,1,1,1,2,4,8};
    for(unsigned p=0;p<7;++p)for(unsigned u=0;u<2;++u)for(unsigned v=0;v<2;++v){
        source.states[0]={uint8_t(p),uint8_t(u),uint8_t(v),0,SourceSamplerPresets[p],true};
        const auto original=out;
        assert(ResolveSimpleSourceSamplers(pass,source,out)==(p<4));
        if(p>=4){assert(out==original);auto forced=pass;forced.psInherited=0;forced.psPoint=1;
            assert(!ResolveSimpleSourceSamplers(forced,source,out)&&out==original);continue;}
        const auto& x=out.states[0];assert(x.u==u+1&&x.v==v+1&&x.w==1&&x.min==min[p]&&x.mag==(p?2u:1u)&&x.mip==mip[p]&&x.maxAnisotropy==aniso[p]);
        auto forced=pass;forced.psInherited=0;forced.psPoint=1;auto saved=out;
        assert(ResolveSimpleSourceSamplers(forced,source,out)==(p<4));
        if(p<4)assert(out.states[0].min==1&&out.states[0].mag==1&&out.states[0].mip==1&&out.states[0].maxAnisotropy==1);
        else assert(out==saved);
        saved=out;auto bad=pass;bad.psComplex=1;assert(!ResolveSimpleSourceSamplers(bad,source,out)&&out==saved);
        bad=pass;bad.vsMask=1;assert(!ResolveSimpleSourceSamplers(bad,source,out)&&out==saved);
        bad=pass;bad.psSpecial=1;assert(!ResolveSimpleSourceSamplers(bad,source,out)&&out==saved);
        bad=pass;bad.psPoint=1;assert(!ResolveSimpleSourceSamplers(bad,source,out)&&out==saved);
        auto wrong=source;wrong.occupied=0;assert(!ResolveSimpleSourceSamplers(pass,wrong,out)&&out==saved);
        wrong=source;wrong.states[0].filter.mag^=1;assert(!ResolveSimpleSourceSamplers(pass,wrong,out)&&out==saved);
        wrong=source;wrong.states[0].u=2;assert(!ResolveSimpleSourceSamplers(pass,wrong,out)&&out==saved);
    }
}
int main(int argc,char** argv){
    TestSimple();assert(argc==1||argc==4);if(argc==1){std::cout<<"28 preset/address cases and transactional rejections passed\n";return 0;}
    auto mat=Read(argv[1]),sam=Read(argv[2]),fetch=Read(argv[3]);MaterialRuns table;assert(table.Parse(mat));
    SourceSamplerCatalog defaults;assert(defaults.Parse(sam,table));SourceFetchCatalog cat;assert(cat.Parse(fetch,table));
    unsigned simple=0,reject=0,point=0,slots=0,verified=0,mutations=0,conflicts=0;
    for(size_t i=0;i<SourceSamplerPassCount;++i){const auto* row=fetch.data()+16+24*i;auto e=U(row),o=U(row+4);const auto* f=cat.Find(e,o);const auto* p=table.Find(e,o);assert(f&&p);
        std::array<std::vector<uint32_t>,3> words;std::array<std::vector<uint8_t>,3> known;std::array<SourceSamplerOverrideBlock,3> blocks;
        for(unsigned g=0;g<3;++g){words[g].resize(p->slots[g]);known[g].resize(p->slots[g],1);blocks[g]={words[g],known[g]};}
        SourcePixelSamplerPlan plan;assert(defaults.Resolve(table,e,o,blocks,plan));NativeSimpleSourceSamplers out;
        bool allowed=!f->vsMask&&!f->vsComplex&&!f->psComplex&&!f->psSpecial;
        assert(ResolveSimpleSourceSamplers(*f,plan,out)==allowed);
        if(allowed){++simple;slots+=std::popcount(out.occupied);
            std::array<std::vector<std::array<uint32_t,13>>,3> values;
            std::array<std::vector<bool>,3> used;
            for(unsigned g=0;g<3;++g){values[g].resize(p->slots[g]);used[g].resize(p->slots[g]);}
            bool conflict=false;
            for(const auto& r:table.Runs(*p))if(r.registerSet==3)for(unsigned j=0;j<r.count;++j){
                const auto& x=out.states[r.reg+j];std::array<uint32_t,13> s{};
                s[0]=x.u;s[1]=x.v;s[2]=x.w;s[5]=x.min;s[4]=x.mag;s[6]=x.mip;s[9]=x.maxAnisotropy;
                const auto g=r.group,slot=r.slot+j;
                if(used[g][slot]&&values[g][slot]!=s)conflict=true;
                values[g][slot]=s;used[g][slot]=true;
            }
            auto reader=[&](unsigned g,unsigned slot){return used[g][slot]?&values[g][slot]:nullptr;};
            assert(VerifySimpleSourceSamplerInputs(table,e,o,out,reader)==!conflict);
            if(conflict)++conflicts;
            else{++verified;
                for(unsigned g=0;g<3;++g)for(unsigned slot=0;slot<used[g].size();++slot)if(used[g][slot]){
                    auto& s=values[g][slot];for(unsigned field:{0u,1u,2u,4u,5u,6u,9u}){
                        s[field]^=0x100;assert(!VerifySimpleSourceSamplerInputs(table,e,o,out,reader));s[field]^=0x100;++mutations;
                    }
                    used[g][slot]=false;assert(!VerifySimpleSourceSamplerInputs(table,e,o,out,reader));used[g][slot]=true;
                }
            }
        }else ++reject;
        if(f->psPoint){++point;assert(f->psPoint==2);}
        // Mutate exactly one source identity mask bit outside its permitted mask.
        // Existing bank must remain intact after rejection.
        auto& x=fetch[16+24*i+8];const auto old=x;x^=16;assert(!cat.Parse(fetch,table)&&cat.PassCount()==2597);x=old;
    }
    assert(point==3&&simple+reject==2597);
    assert(!cat.Parse(std::span<const uint8_t>(fetch).first(fetch.size()-1),table));
    std::cout<<simple<<" simple passes, "<<reject<<" conservatively excluded, "<<slots<<" simple PS slots; "<<verified<<" logical state plans verified, "<<conflicts<<" conflicts, "<<mutations<<" changed fields rejected; 2597 invalid mask mutations rejected\n";
}
