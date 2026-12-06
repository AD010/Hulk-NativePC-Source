#pragma once
#include "Sm3BoneMatrixArray.h"
#include "Sm3SkeletonRig.h"
#include <algorithm>

namespace hulkpc::sm3 {
// Consume only a previously authenticated current-frame PC bone upload and
// an independently authenticated source descriptor/pass. Equal bone IDs are
// not proof of equal skeleton bind poses: caller must first establish exact
// model/rig correspondence and keep the original draw snapshot alive.
// No previous-frame or inactive-tail matrix is inferred.
inline bool OriginalCurrentBoneEffect(uint32_t effect)noexcept {
    switch(effect){
    case 0x3a13f827u: case 0x770ec6fcu: case 0x8e7f65a3u:
    case 0xa33fdd65u: case 0xd84dc811u: return true;
    default:return false;
    }
}
// Run is the authenticated MaterialRun schema. Require one exact current
// array upload; reject any other use of either bone array or overlap of its
// physical VS register interval. The rest of the pass remains subject to
// the existing float/sampler/global/lighting and native shader gates.
template<class Run>
bool CurrentSourceBonePass(const BoneArrayLayout& layout,std::span<const Run> runs)noexcept {
    if(!ValidBoneArrayLayout(layout))return false;
    const Run* bone=nullptr;
    for(const auto& r:runs){
        if(r.nameCrc==LastBoneMatsName)return false;
        if(r.nameCrc==BoneMatsName){
            if(bone||!MatchesSourceBoneRun(layout,r))return false;
            bone=&r;continue;
        }
        if(r.group!=1)continue;
        if(!r.count||r.slot>=layout.slots||r.count>layout.slots-r.slot)return false;
        if(r.slot<layout.previous+BoneArraySlots&&layout.current<r.slot+r.count)return false;
    }
    if(!bone)return false;
    for(const auto& r:runs){
        if(&r==bone||r.stage!=1||r.registerSet!=2)continue;
        if(!r.count||r.reg>=256||r.count>256-r.reg)return false;
        if(r.reg<bone->reg+BoneArraySlots&&bone->reg<r.reg+r.count)return false;
    }
    return true;
}
// Palette and Witness use OriginalMeshPalette and OriginalBoneDrawWitness.
// Do not call from a different mesh or reuse a witness across draw epochs.
// On success, invalidates both arrays, then publishes only the exact active
// current prefix. Other material slots are untouched. Failure is atomic.
template<class Palette,class Witness,class Run>
bool TransferSourceCurrentBones(uint32_t mesh,const Palette& pc,const Witness& witness,
    std::span<const uint16_t> source,const BoneArrayLayout& layout,std::span<const Run> runs,
    std::span<BoneSlot> slots,std::span<uint8_t> valid)noexcept {
    if(mesh<0x10000u||pc.mesh!=mesh||!pc.count||pc.count>BoneMatrixCapacity||
       pc.count>pc.bones.size()||pc.count!=source.size()||pc.count!=witness.count||
       pc.count>witness.matrices.size()||witness.ordinal!=2||!OriginalCurrentBoneEffect(witness.effect)||
       !CurrentSourceBonePass(layout,runs)||slots.size()!=layout.slots||valid.size()!=layout.slots)return false;
    std::bitset<122> seen;
    for(unsigned i=0;i<pc.count;++i){
        const auto id=source[i];
        if(id>=seen.size()||seen.test(id)||pc.bones[i]!=id)return false;
        seen.set(id);
    }
    std::array<BoneSlot,512> nextSlots{};
    std::array<uint8_t,512> nextValid{};
    std::copy(slots.begin(),slots.end(),nextSlots.begin());
    std::copy(valid.begin(),valid.end(),nextValid.begin());
    for(auto v:valid)if(v>1)return false;
    std::fill(nextValid.begin()+layout.current,nextValid.begin()+layout.previous+BoneArraySlots,0);
    if(!WriteEorBoneMatrices(layout,false,0,std::span<const EorBoneMatrix>(witness.matrices).first(pc.count),
        std::span(nextSlots).first(layout.slots),std::span(nextValid).first(layout.slots)))return false;
    std::copy_n(nextSlots.begin()+layout.current,BoneArraySlots,slots.begin()+layout.current);
    std::copy_n(nextValid.begin()+layout.current,2*BoneArraySlots,valid.begin()+layout.current);
    return true;
}
// Use this gate when the caller has authenticated the actual PC and source
// skeleton resources. The skeleton keys come from the owner, not the model ID.
template<class Palette,class Witness,class Run>
bool TransferSourceCurrentBonesForRig(const ExactSkeletonRig& rig,uint32_t pcSkeleton,uint32_t sourceSkeleton,
    uint32_t mesh,const Palette& pc,const Witness& witness,std::span<const uint16_t> source,
    const BoneArrayLayout& layout,std::span<const Run> runs,std::span<BoneSlot> slots,std::span<uint8_t> valid)noexcept {
    return rig.Matches(pcSkeleton,sourceSkeleton,source)&&
        TransferSourceCurrentBones(mesh,pc,witness,source,layout,runs,slots,valid);
}

}
