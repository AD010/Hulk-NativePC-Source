#pragma once
#include <array>
#include <bitset>
#include <cstdint>

namespace hulkpc::sm3 {
// Shared schemas have identical group-1 slot identity, not identical
// physical registers. Prove the source-required slots using the live PC
// pass and its actual constant uploads before replacing its Draw.
template<class Snapshot,class PcRoutes,class SourceRuns,class Reader>
bool WitnessSharedFloatUploads(const Snapshot& material,const PcRoutes& pc,
                               const SourceRuns& source,Reader&& read) {
    if(material.count>material.slots.size())return false;
    std::bitset<4> needed,seen;
    for(const auto& r:source){
        if(r.group!=1||r.registerSet!=2)continue;
        if(!r.count||r.slot>=material.count||r.count>material.count-r.slot)return false;
        for(unsigned j=0;j<r.count;++j){
            const unsigned slot=r.slot+j;
            if(material.floatValid[slot]!=1)return false;
            needed.set(slot);
        }
    }
    std::array<std::bitset<256>,2> owned{};
    for(const auto& r:pc){
        if(r.kind!=0)continue;
        if(r.stage<1||r.stage>2||r.group>2||!r.count)return false;
        const unsigned limit=r.stage==1?256u:224u;
        if(r.reg>=limit||r.count>limit-r.reg)return false;
        for(unsigned j=0;j<r.count;++j){
            auto& mask=owned[r.stage-1];
            if(mask.test(r.reg+j))return false;
            mask.set(r.reg+j);
        }
        if(r.group!=1)continue;
        if(r.slot>=material.count||r.count>material.count-r.slot)return false;
        for(unsigned j=0;j<r.count;++j){
            const unsigned slot=r.slot+j;
            if(material.floatValid[slot]!=1)return false;
            std::array<uint32_t,4> actual{};
            if(!read(r.stage,r.reg+j,actual)||actual!=material.slots[slot])return false;
            seen.set(slot);
        }
    }
    return (needed&~seen).none();
}
}
