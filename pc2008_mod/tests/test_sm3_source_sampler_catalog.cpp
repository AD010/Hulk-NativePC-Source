#include "Sm3SourceSamplerCatalog.h"
#include "Sm3MaterialRuns.h"
#include <cassert>
#include <fstream>
#include <iostream>
#include <iterator>
using namespace hulkpc::sm3;
static std::vector<uint8_t> Read(const char* path){std::ifstream f(path,std::ios::binary);assert(f);return {std::istreambuf_iterator<char>(f),{}};}
static uint32_t U(const uint8_t* p){return uint32_t(p[0])|(uint32_t(p[1])<<8)|(uint32_t(p[2])<<16)|(uint32_t(p[3])<<24);}
// Public CI uses a deterministic synthetic corpus of the same shape. The
// private original regression takes both authenticated file paths explicitly.
static void Put(std::vector<uint8_t>& dst,uint32_t x){for(unsigned j=0;j<4;++j)dst.push_back(uint8_t(x>>(j*8)));}
static std::pair<std::vector<uint8_t>,std::vector<uint8_t>> Synthetic(){
    std::vector<uint8_t> mat{'H','S','M','3','M','A','T','1'},sam{'H','S','M','3','S','S','P','1'},runs,rows;
    for(uint32_t v:{1u,2597u,27132u})Put(mat,v);
    for(uint32_t v:{1u,2597u,4419u})Put(sam,v);
    unsigned runFirst=0,rowFirst=0;
    for(unsigned i=0;i<2597;++i){
        const unsigned count=i<1162?11:10,tex=i<1822?2:1;
        for(uint32_t v:{1u,i,83u,4u,34u,runFirst,count})Put(mat,v);
        for(uint32_t v:{1u,i,rowFirst,tex})Put(sam,v);
        for(unsigned j=0;j<tex;++j){
            const unsigned reg=(i+j)%16,group=(i+j)%3,slot=group==1?j:10+j;
            for(uint32_t v:{2u,3u,group,slot,reg,1u,1u})Put(runs,v);
            rows.insert(rows.end(),{uint8_t(reg),uint8_t(i%3==2?3:i%3),uint8_t(i%2),uint8_t(j%2)});
        }
        for(unsigned j=0;j<count-tex;++j)for(uint32_t v:{1u,2u,0u,j,j,1u,1u})Put(runs,v);
        runFirst+=count;rowFirst+=tex;
    }
    mat.insert(mat.end(),runs.begin(),runs.end());sam.insert(sam.end(),rows.begin(),rows.end());
    return {std::move(mat),std::move(sam)};
}
int main(int argc,char** argv){
    assert(argc==1||argc==3);auto [m,b]=argc==3?std::pair{Read(argv[1]),Read(argv[2])}:Synthetic();
    MaterialRuns table;assert(table.Parse(m));SourceSamplerCatalog cat;assert(cat.Parse(b,table));
    unsigned passes=0,rows=0,overrides=0,missing=0;
    for(size_t i=0;i<SourceSamplerPassCount;++i){const auto* p=b.data()+20+16*i;auto e=U(p),o=U(p+4);const auto* pass=table.Find(e,o);assert(pass);
        std::span<const SourceSamplerDefault> defaults;assert(cat.Defaults(e,o,defaults));assert(defaults.size()==U(p+12));
        std::array<std::vector<uint32_t>,3> words;std::array<std::vector<uint8_t>,3> known;std::array<SourceSamplerOverrideBlock,3> blocks;
        for(unsigned g=0;g<3;++g){words[g].resize(pass->slots[g],0x12345678u);known[g].resize(pass->slots[g]);blocks[g]={words[g],known[g]};}
        for(const auto& r:table.Runs(*pass))if(r.stage==2&&r.registerSet==3)for(unsigned j=0;j<r.count;++j)known[r.group][r.slot+j]=1;
        SourcePixelSamplerPlan plan;assert(cat.Resolve(table,e,o,blocks,plan));
        uint16_t mask=0;for(const auto& d:defaults){mask|=uint16_t(1u<<d.reg);const auto& s=plan.states[d.reg];assert(s.preset==d.preset&&s.u==d.u&&s.v==d.v&&s.w==0&&!s.overrideApplied&&s.filter==SourceSamplerPresets[d.preset]);++rows;}
        assert(plan.occupied==mask);++passes;
        for(const auto& r:table.Runs(*pass))if(r.stage==2&&r.registerSet==3)for(unsigned j=0;j<r.count;++j){
            auto& word=words[r.group][r.slot+j];auto& k=known[r.group][r.slot+j];const auto saved=plan;
            k=0;assert(!cat.Resolve(table,e,o,blocks,plan)&&plan==saved);k=1;++missing;
            for(uint32_t preset=0;preset<7;++preset){word=0x80000000u|preset;assert(cat.Resolve(table,e,o,blocks,plan));const auto& s=plan.states[r.reg+j];assert(s.overrideApplied&&s.preset==preset&&s.filter==SourceSamplerPresets[preset]&&s.u==saved.states[r.reg+j].u&&s.v==saved.states[r.reg+j].v);++overrides;}
            const auto last=plan;word=0x80000007u;assert(!cat.Resolve(table,e,o,blocks,plan)&&plan==last);word=0x12345678u;assert(cat.Resolve(table,e,o,blocks,plan)&&plan==saved);
        }
    }
    assert(passes==2597&&rows==4419&&missing==4419&&overrides==4419*7);
    // Reject every individual out-of-range sampler register and retain the good catalog.
    const size_t offset=20+16*SourceSamplerPassCount;
    for(size_t i=0;i<SourceSamplerRowCount;++i){auto& x=b[offset+4*i];auto old=x;x=16;assert(!cat.Parse(b,table)&&cat.PassCount()==2597);x=old;}
    auto save=b[20+8];b[20+8]=1;assert(!cat.Parse(b,table));b[20+8]=save;
    assert(!cat.Parse(std::span<const uint8_t>(b).first(b.size()-1),table));
    std::cout<<passes<<" passes, "<<rows<<" defaults, "<<overrides<<" overrides, "<<missing<<" missing witnesses, "<<rows<<" invalid registers checked\n";
}
