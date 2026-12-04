#pragma once
#include "Sm3WorldMaterialWire.h"
#include "Sm3WorldGammaPlan.h"

namespace hulkpc::sm3 {
struct WorldPassNeeds {
    uint16_t materialFloats{};
    uint8_t materialTextures{};
    bool anyTextures{};
    // Source shader sampler registers, not the FXC physical allocation.
    std::array<std::array<uint16_t,4>,2> materialSamplers{};
    std::array<uint16_t,2> externalSamplers{};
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
    std::array<uint16_t,2> occupied{};
    for(const auto& run:table.Runs(*pass)){
        if(run.registerSet==3){
            if((run.stage!=1&&run.stage!=2)||run.group>=3||!run.count)return false;
            const unsigned stage=run.stage-1,limit=stage?16u:4u;
            if(run.reg>=limit||run.count>limit-run.reg||run.slot>=pass->slots[run.group]||
               run.count>pass->slots[run.group]-run.slot)return false;
            for(unsigned j=0;j<run.count;++j){
                const auto bit=uint16_t(1u<<(run.reg+j));
                if(occupied[stage]&bit)return false;
                occupied[stage]|=bit;
                if(run.group==1){
                    const auto slot=run.slot+j;
                    if(slot<m.firstTextureSlot||slot>=m.firstTextureSlot+4)return false;
                    v.materialSamplers[stage][slot-m.firstTextureSlot]|=bit;
                }else v.externalSamplers[stage]|=bit;
            }
            v.anyTextures=true;
        }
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
// Reconstruct the source masks from independent material runs and texture IDs.
// The staged plan must agree exactly, including which registers are external.
template<class SignReader>
bool MatchesWorldGammaRoute(const WorldMaterialWire& m,const WorldPassNeeds& needs,
                            uint32_t ordinal,const WorldGammaRow& row,SignReader&& sign) {
    if(row.effect!=m.effect||row.ordinal!=ordinal||row.key!=m.materialKey||
       row.external!=needs.externalSamplers)return false;
    std::array<uint16_t,2> known{},gamma{},signedSource{};
    for(unsigned slot=0;slot<4;++slot){
        if(!(needs.materialTextures&(1u<<slot)))continue;
        WorldSourceSign mode;
        if(!sign(m.textures[slot],mode))return false;
        if(mode!=WorldSourceSign::Linear&&mode!=WorldSourceSign::Pwl&&mode!=WorldSourceSign::Signed)return false;
        for(unsigned stage=0;stage<2;++stage){
            const auto mask=needs.materialSamplers[stage][slot];
            known[stage]|=mask;
            if(mode==WorldSourceSign::Pwl)gamma[stage]|=mask;
            if(mode==WorldSourceSign::Signed)signedSource[stage]|=mask;
        }
    }
    return row.known==known&&row.gamma==gamma&&row.signedSource==signedSource;
}
template<class Block>
bool ValidateWorldPassFloats(const WorldMaterialWire& m,const WorldPassNeeds& needs,
                                   const Block& b,bool allowMissing=false) noexcept {
    if(!needs.materialFloats)return true;
    if(b.slots.empty()&&b.valid.empty())return allowMissing;
    if(b.slots.size()!=m.materialSlots||b.valid.size()!=b.slots.size())return false;
    const bool metal=m.classId==0x4d82b383u;
    const unsigned scalar=metal?1u:0u;
    for(unsigned i=0;i<m.firstTextureSlot;++i){
        if(!(needs.materialFloats&(1u<<i)))continue;
        if(b.valid[i]>1)return false;
        if(b.valid[i]==0){if(!allowMissing)return false;continue;}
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
