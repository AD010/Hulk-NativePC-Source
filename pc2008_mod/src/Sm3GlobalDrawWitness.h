#pragma once
#include <array>
#include <bitset>
#include <cstdint>

namespace hulkpc::sm3 {
// Union of group-0 float slots consumed by the 98 original retail PC
// passes (36 effects). Identical descriptor layouts are not evidence
// that the other source slots have been produced by the PC renderer.
inline constexpr bool OriginalPcGlobalFloatSlot(unsigned s) noexcept {
    return s==0||s==1||(s>=3&&s<=14)||s==30||s==31;
}
// Reader(stage, register, bits) reads one actual D3D9 float constant.
// Only accept group-0 slots read by the active PC pass and matching
// the original block bit for bit. Validate all float register ranges
// to reject overlapping ownership by other parameter groups.
template<class Snapshot,class Routes,class Reader>
bool WitnessOriginalGlobalFloats(const Snapshot& raw,const Routes& routes,
                                 Reader&& read,Snapshot& out) {
    Snapshot candidate=raw;
    candidate.valid.fill(0);
    std::array<std::bitset<256>,2> registers{};
    for(const auto& r:routes){
        if(r.kind!=0)continue;
        if(r.stage<1||r.stage>2||r.group>2||!r.count)return false;
        const unsigned limit=r.stage==1?256u:224u;
        if(r.reg>=limit||r.count>limit-r.reg)return false;
        for(unsigned j=0;j<r.count;++j){
            auto& mask=registers[r.stage-1];
            if(mask.test(r.reg+j))return false;
            mask.set(r.reg+j);
        }
        if(r.group!=0)continue;
        if(r.slot>=69||r.count>69-r.slot)return false;
        for(unsigned j=0;j<r.count;++j){
            const unsigned s=r.slot+j;
            if(!OriginalPcGlobalFloatSlot(s)||raw.valid[s]!=1)return false;
            std::array<uint32_t,4> actual{};
            if(!read(r.stage,r.reg+j,actual)||actual!=raw.slots[s])return false;
            candidate.valid[s]=1;
        }
    }
    out=candidate;return true;
}
template<class Runs,class Snapshot>
bool SourceGlobalFloatsCovered(const Runs& runs,const Snapshot& global) noexcept {
    for(const auto& r:runs){
        if(r.group!=0||r.registerSet!=2)continue;
        if(!r.count||r.slot>=69||r.count>69-r.slot)return false;
        for(unsigned j=0;j<r.count;++j)if(global.valid[r.slot+j]!=1)return false;
    }
    return true;
}
}
