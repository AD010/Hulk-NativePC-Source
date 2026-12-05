#include "Sm3SharedTextureRoutes.h"
#include <cassert>
#include <fstream>
#include <iostream>
using namespace hulkpc::sm3;
struct PcRun{uint32_t stage,kind,group,slot,reg,count;};
struct SourceRun{uint32_t stage,registerSet,group,slot,reg,count,nameCrc;};
int main(int argc,char** argv){
    assert(argc==2);std::ifstream f(argv[1]);assert(f);
    unsigned cases=0,accepted=0,bindings=0;
    uint32_t effect=0,ordinal=0,slots=0,floats=0,np=0,ns=0,expected=0;
    while(f>>effect>>ordinal>>slots>>floats>>np>>ns>>expected){
        assert(slots<=4&&floats<=slots);std::vector<uint8_t> valid(slots,1);
        for(unsigned i=0;i<floats;++i)valid[i]=0;
        std::vector<PcRun> pc(np);std::vector<SourceRun> source(ns);
        for(auto& p:pc)assert(f>>p.stage>>p.kind>>p.group>>p.slot>>p.reg>>p.count);
        for(auto& r:source)assert(f>>r.stage>>r.registerSet>>r.group>>r.slot>>r.reg>>r.count>>r.nameCrc);
        std::vector<SharedTextureRoute> out;
        const bool ok=BuildSharedTextureRoutes(std::span<const PcRun>(pc),std::span<const SourceRun>(source),valid,out);
        assert(ok==bool(expected));++cases;if(ok){++accepted;bindings+=out.size();}
        if(!out.empty()){
            const auto previous=out;auto bad=source;
            for(auto& r:bad)if(r.registerSet==3){r.reg=16;break;}
            assert(!BuildSharedTextureRoutes(std::span<const PcRun>(pc),std::span<const SourceRun>(bad),valid,out)&&out==previous);
            valid[out.front().slot]=0;
            assert(!BuildSharedTextureRoutes(std::span<const PcRun>(pc),std::span<const SourceRun>(source),valid,out)&&out==previous);
        }
    }
    assert(f.eof()&&cases==8&&accepted==7&&bindings==5);
    std::cout<<cases<<" original shared passes; "<<accepted<<" route-complete; "<<bindings<<" texture bindings\n";
    // Different physical sampler is allowed only for a unique same-stage source slot.
    std::vector<PcRun> pc{{2,1,1,0,5,1}};std::vector<SourceRun> src{{2,3,1,0,2,1,1}};
    std::array<uint8_t,1> valid{1};std::vector<SharedTextureRoute> out;
    auto check=[&]{return BuildSharedTextureRoutes(std::span<const PcRun>(pc),std::span<const SourceRun>(src),valid,out);};
    assert(check()&&out.size()==1&&out[0].pcSampler==5&&out[0].xboxSampler==2);
    const auto old=out;pc.push_back({2,1,1,0,6,1});assert(!check()&&out==old);pc.pop_back();
    pc[0].stage=1;assert(!check()&&out==old);pc[0].stage=2;
    src[0].group=2;assert(!check()&&out==old);
}
