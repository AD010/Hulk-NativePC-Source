#pragma once
#include <array>
#include <bitset>
#include <cstdint>

namespace hulkpc::sm3 {
// Only group-2 PC float slots actually consumed by this active pass may
// enter the witness. Never translate them to the incompatible Xbox layout.
struct PcLightDrawWitness {
    std::bitset<7> slots;
    std::array<std::bitset<256>,2> registers;
};
template<class Snapshot,class Routes,class Reader>
bool WitnessPcLightDraw(const Snapshot& source,const Routes& routes,Reader&& read,PcLightDrawWitness& out) {
    if(!source.effect||routes.effect!=source.effect||routes.ordinal>=routes.passes)return false;
    PcLightDrawWitness next;
    std::array<std::bitset<256>,2> owned{};
    for(const auto& r:routes.rows){
        if(r.kind!=0)continue;
        if(r.stage<1||r.stage>2||r.group>2||!r.count)return false;
        const unsigned limit=r.stage==1?256u:224u;
        if(r.reg>=limit||r.count>limit-r.reg)return false;
        for(unsigned j=0;j<r.count;++j){
            auto& mask=owned[r.stage-1];
            if(mask.test(r.reg+j))return false;
            mask.set(r.reg+j);
        }
        if(r.group!=2)continue;
        if(r.slot>=source.slots.size()||r.count>source.slots.size()-r.slot)return false;
        for(unsigned j=0;j<r.count;++j){
            std::array<uint32_t,4> actual{};
            if(!read(r.stage,r.reg+j,actual)||actual!=source.slots[r.slot+j])return false;
            next.slots.set(r.slot+j);
            next.registers[r.stage-1].set(r.reg+j);
        }
    }
    if(next.slots.none())return false;
    out=next;return true;
}
}
