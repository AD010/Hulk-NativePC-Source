#include "Sm3SharedFloatWitness.h"
#include <cassert>
#include <iostream>
#include <vector>
using namespace hulkpc::sm3;
struct Material {
    std::array<std::array<uint32_t,4>,4> slots{};
    std::array<uint8_t,4> floatValid{};
    unsigned count{};
};
struct PcRun {unsigned stage,kind,group,slot,reg,count;};
struct SourceRun {unsigned group,registerSet,slot,count;};
int main(){
    for(unsigned i=0;i<10000;++i){
        Material m; m.count=3; m.floatValid={1,1,0,0};
        m.slots[0]={i,0x80000000u,0x3f800000u,0x7fc01234u};
        m.slots[1]={i+1,2,3,4};
        const unsigned vs=i%255,ps=i%223;
        std::vector<PcRun> pc{{1,0,1,0,vs,2},{2,0,1,1,ps,1},{2,1,1,2,0,1}};
        std::vector<SourceRun> source{{1,2,0,2},{1,3,2,1}};
        auto read=[&](unsigned stage,unsigned reg,std::array<uint32_t,4>& out){
            if(stage==1&&reg==vs){out=m.slots[0];return true;}
            if((stage==1&&reg==vs+1)||(stage==2&&reg==ps)){out=m.slots[1];return true;}
            return false;
        };
        assert(WitnessSharedFloatUploads(m,pc,source,read));
        auto bad=pc;bad.erase(bad.begin());
        assert(!WitnessSharedFloatUploads(m,bad,source,read));
        bad=pc;bad.push_back({1,0,0,0,vs,1});
        assert(!WitnessSharedFloatUploads(m,bad,source,read));
        bad=pc;bad[0].stage=0;assert(!WitnessSharedFloatUploads(m,bad,source,read));
        bad=pc;bad[0].reg=255;assert(!WitnessSharedFloatUploads(m,bad,source,read));
        bad=pc;bad[0].count=0;assert(!WitnessSharedFloatUploads(m,bad,source,read));
        bad=pc;bad[0].slot=2;assert(!WitnessSharedFloatUploads(m,bad,source,read));
        auto changed=[&](unsigned stage,unsigned reg,std::array<uint32_t,4>& out){
            if(!read(stage,reg,out))return false;
            out[1]^=0x80000000u;return true;
        };
        assert(!WitnessSharedFloatUploads(m,pc,source,changed));
        auto invalid=m;invalid.floatValid[0]=0;
        assert(!WitnessSharedFloatUploads(invalid,pc,source,read));
        invalid=m;invalid.count=5;assert(!WitnessSharedFloatUploads(invalid,pc,source,read));
        auto badSource=source;badSource[0].slot=2;
        assert(!WitnessSharedFloatUploads(m,pc,badSource,read));
        const std::vector<PcRun> emptyPc;
        const std::vector<SourceRun> emptySource;
        assert(WitnessSharedFloatUploads(m,emptyPc,emptySource,read));
        assert(!WitnessSharedFloatUploads(m,emptyPc,source,read));
    }
    std::cout<<"10000 shared material upload fixtures and rejection sets passed\n";
}
