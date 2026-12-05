#pragma once
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <cstring>

namespace hulkpc::sm3 {
// Both original view producers write only lane x of Time, slot 17.
inline constexpr uint32_t OriginalTimeName=0xcfa6377bu;
inline constexpr uint32_t OriginalTimeEncoding=0x10020411u;
inline constexpr unsigned OriginalTimeSlot=17;
template<class Snapshot>
bool WitnessOriginalTime(const Snapshot& first,const Snapshot& second,
                         uint32_t cacheFirst,uint32_t cacheSecond,Snapshot& out) noexcept {
    constexpr auto s=OriginalTimeSlot;
    if(cacheFirst!=OriginalTimeEncoding||cacheSecond!=cacheFirst||
       first.valid[s]!=1||second.valid[s]!=1||out.valid[s]||
       first.slots[s][0]!=second.slots[s][0]||
       !std::isfinite(std::bit_cast<float>(first.slots[s][0])))return false;
    // Unknown tail lanes stay invalid. This is a CPU value witness, not
    // proof that a particular original view is current.
    out.slots[s][0]=first.slots[s][0];
    return true;
}
template<class Run>
bool IsOriginalTimeRun(const Run& r) noexcept {
    return r.group==0&&r.registerSet==2&&r.slot==OriginalTimeSlot&&
           r.count==1&&r.nameCrc==OriginalTimeName&&
           (r.stage==1?r.reg<256:r.stage==2&&r.reg<224);
}
template<class Runs,class Snapshot>
bool SourceGlobalFloatsCoveredWithTime(const Runs& runs,const Snapshot& global,bool timeKnown) noexcept {
    for(const auto& r:runs){
        if(r.group!=0||r.registerSet!=2)continue;
        if(!r.count||r.slot>=69||r.count>69-r.slot)return false;
        for(unsigned j=0;j<r.count;++j){
            if(global.valid[r.slot+j]==1)continue;
            if(!timeKnown||!IsOriginalTimeRun(r))return false;
        }
    }
    return true;
}
// Call only after ApplyAvailableMaterialFloats. The existing SM3 lane
// proof must still validate every physical use; full validity stays false.
template<class Runs,class Block,class Inputs,class Partial>
bool ApplyOriginalTimeRuns(const Runs& runs,const Block& block,Inputs& in,Partial& partial) noexcept {
    constexpr auto s=OriginalTimeSlot;
    if(block.slots.size()!=83||block.valid.size()!=83||block.valid[s]||
       !std::isfinite(std::bit_cast<float>(block.slots[s][0])))return false;
    bool found=false;
    for(const auto& r:runs){
        if(r.group!=0||r.registerSet!=2||r.slot>s||!r.count||r.count<=s-r.slot)continue;
        if(!IsOriginalTimeRun(r))return false;
        const auto& widths=r.stage==1?partial.vs:partial.ps;
        const auto& valid=r.stage==1?in.vsValid:in.psValid;
        if(widths[r.reg]||valid.test(r.reg))return false;
        found=true;
    }
    if(!found)return false;
    for(const auto& r:runs){
        if(!IsOriginalTimeRun(r))continue;
        auto& widths=r.stage==1?partial.vs:partial.ps;
        auto& values=r.stage==1?in.vs:in.ps;
        auto& value=values[r.reg];value={};
        std::memcpy(value.data(),block.slots[s].data(),4);
        widths[r.reg]=1;
    }
    return true;
}
}
