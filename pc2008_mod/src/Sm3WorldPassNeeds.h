#pragma once
#include "Sm3WorldMaterialWire.h"

namespace hulkpc::sm3 {
struct WorldPassNeeds {
    uint16_t materialFloats{};
    uint8_t materialTextures{};
    bool anyTextures{};
};
// Derive requirements from authenticated source runs, not technique names.
template<class Table>
bool GetWorldPassNeeds(const Table& table,const WorldMaterialWire& m,
                       uint32_t ordinal,WorldPassNeeds& out) noexcept {
    const auto* pass=table.Find(m.effect,ordinal);
    if(!pass||pass->slots[1]!=m.materialSlots||
       !((m.classId==0x4d82b383u&&m.effect==0x37363679u&&m.materialSlots==10&&m.firstTextureSlot==6)||
         (m.classId==0x2d7fc44cu&&m.effect==0xdfd34f61u&&m.materialSlots==9&&m.firstTextureSlot==5)))return false;
    WorldPassNeeds v;
    for(const auto& run:table.Runs(*pass)){
        if(run.registerSet==3)v.anyTextures=true;
        if(run.group!=1)continue;
        if(!run.count||run.slot>=m.materialSlots||run.count>m.materialSlots-run.slot)return false;
        for(unsigned j=0;j<run.count;++j){
            const auto slot=run.slot+j;
            if(run.registerSet==2&&slot<m.firstTextureSlot)
                v.materialFloats|=uint16_t(1u<<slot);
            else if(run.registerSet==3&&slot>=m.firstTextureSlot&&slot<m.firstTextureSlot+4)
                v.materialTextures|=uint8_t(1u<<(slot-m.firstTextureSlot));
            else return false;
        }
    }
    out=v;return true;
}
template<class Block>
bool ValidateWorldPassFloats(const WorldMaterialWire& m,const WorldPassNeeds& needs,
                                   const Block& b) noexcept {
    if(!needs.materialFloats)return true;
    if(b.slots.size()!=m.materialSlots||b.valid.size()!=b.slots.size())return false;
    const bool metal=m.classId==0x4d82b383u;
    const unsigned scalar=metal?1u:0u;
    for(unsigned i=0;i<m.firstTextureSlot;++i){
        if(!(needs.materialFloats&(1u<<i)))continue;
        if(b.valid[i]!=1)return false;
        if(metal&&i==0){
            for(unsigned j=0;j<3;++j)if(b.slots[0][j]!=m.authoredBits[j])return false;
        }else if(i==scalar||i==scalar+1){
            if(b.slots[i][0]!=m.authoredBits[(metal?3u:0u)+i-scalar])return false;
        }
        // Dynamic lanes are supplied by the actual caller, never invented.
    }
    return true;
}
template<class T>
bool BuildRequiredWorldTextures(const WorldMaterialWire& m,const WorldPassNeeds& needs,
                    const std::array<WorldTextureWitness<T>,4>& witnesses,
                    std::array<T,10>& output) noexcept {
    if(m.firstTextureSlot+4!=m.materialSlots||m.materialSlots>10||
       (needs.materialTextures&~15u))return false;
    std::array<T,10> v{};
    for(unsigned i=0;i<4;++i){
        if(!(needs.materialTextures&(1u<<i)))continue;
        const auto& w=witnesses[i];
        if(!w.id||w.id!=m.textures[i]||!w.input.valid||!w.input.texture)return false;
        v[m.firstTextureSlot+i]=w.input;
    }
    output=v;return true;
}
} // namespace hulkpc::sm3
