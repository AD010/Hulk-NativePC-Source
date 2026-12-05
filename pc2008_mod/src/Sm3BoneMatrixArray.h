#pragma once
#include <array>
#include <bit>
#include <bitset>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <span>

namespace hulkpc::sm3 {
// Original PC 005a35b8 -> 005a3301 and USA 825f6f28 -> 825f9590.
// The current and previous arrays each reserve 31 matrices of four vec4s.
// Unlike the World setter, the bone writer copies rows in source order.
inline constexpr uint32_t BoneMatsName=0xb27c0d61u, LastBoneMatsName=0xb8890bacu;
inline constexpr unsigned BoneMatrixCapacity=31, BoneArraySlots=BoneMatrixCapacity*4;
using BoneSlot=std::array<uint32_t,4>;
using EorBoneMatrix=std::array<BoneSlot,4>;
struct BoneArrayLayout {
    unsigned slots{},current{},previous{};
    bool operator==(const BoneArrayLayout&)const noexcept=default;
};
inline bool ValidBoneArrayLayout(const BoneArrayLayout& v)noexcept {
    return v.slots<=512&&v.current<v.slots&&v.slots-v.current>=2*BoneArraySlots&&
        v.previous==v.current+BoneArraySlots;
}
// Parameters must come from a previously authenticated full descriptor,
// not just the serialized material fields (which omit both bone arrays).
template<class Parameters>
bool FindBoneArrayLayout(unsigned slots,const Parameters& fields,BoneArrayLayout& out)noexcept {
    if(!slots||slots>512)return false;
    BoneArrayLayout v{slots,0,0};bool current=false,previous=false;
    for(const auto& p:fields){
        if(p.name!=BoneMatsName&&p.name!=LastBoneMatsName)continue;
        if((p.encoded&~1023u)!=0xdf287c00u)return false;
        auto& found=p.name==BoneMatsName?current:previous;
        if(found)return false;
        found=true;(p.name==BoneMatsName?v.current:v.previous)=p.encoded&1023u;
    }
    if(!current||!previous||!ValidBoneArrayLayout(v))return false;
    for(const auto& p:fields){
        const unsigned s=p.encoded&1023u;
        if(s>=slots)return false;
        if(p.name!=BoneMatsName&&p.name!=LastBoneMatsName&&s>=v.current&&s<v.previous+BoneArraySlots)return false;
    }
    out=v;return true;
}
// Same contiguous row copy as the original CPU setter. The caller supplies
// independently proven palette-ordered matrices for the selected array;
// this function does not infer a transform or previous frame. Unwritten
// slots and their validity are preserved, never synthesized.
inline bool WriteEorBoneMatrices(const BoneArrayLayout& layout,bool previous,unsigned first,
    std::span<const EorBoneMatrix> matrices,std::span<BoneSlot> slots,std::span<uint8_t> valid)noexcept {
    if(!ValidBoneArrayLayout(layout)||slots.size()!=layout.slots||valid.size()!=slots.size()||
       first>BoneMatrixCapacity||matrices.size()>BoneMatrixCapacity-first)return false;
    for(auto v:valid)if(v>1)return false;
    // Snapshot all inputs first: no partial mutation if a late matrix fails.
    std::array<EorBoneMatrix,BoneMatrixCapacity> input{};
    for(size_t i=0;i<matrices.size();++i){
        input[i]=matrices[i];
        for(const auto& row:input[i])for(auto v:row)
            if(!std::isfinite(std::bit_cast<float>(v)))return false;
    }
    const auto start=(previous?layout.previous:layout.current)+4*first;
    for(size_t i=0;i<matrices.size();++i)for(unsigned j=0;j<4;++j){
        slots[start+i*4+j]=input[i][j];valid[start+i*4+j]=1;
    }
    return true;
}
// Every original USA BoneMats run is a 124-vector VS group-1 float run.
// Logical slot and physical register may vary by effect/pass.
template<class Run>
bool MatchesSourceBoneRun(const BoneArrayLayout& layout,const Run& r)noexcept {
    return ValidBoneArrayLayout(layout)&&r.nameCrc==BoneMatsName&&r.stage==1&&r.registerSet==2&&
        r.group==1&&r.slot==layout.current&&r.count==BoneArraySlots&&r.reg<=256-BoneArraySlots;
}
}
