#pragma once
#include "Sm3AuthoredMaterialCatalog.h"
#include "Sm3MaterialRuns.h"
#include "Sm3WorldGammaPlan.h"

namespace hulkpc::sm3 {
// Generic source-side route for HSM3WIR2, independent of Metal/Plastic.
// Logical slots and source sampler registers are not FXC register numbers.
struct AuthoredPassNeeds {
    std::bitset<512> floats, textures;
    std::array<uint16_t,2> external{}, occupied{};
    std::array<std::array<uint16_t,512>,2> materialSamplers{};
};
inline bool GetAuthoredPassNeeds(const AuthoredMaterialRecord& m,const MaterialPass& pass,
                                std::span<const MaterialRun> runs,AuthoredPassNeeds& out) noexcept {
    if(m.slots>512||m.slots!=pass.slots[1])return false;
    AuthoredPassNeeds n;
    for(const auto& r:runs){
        if(r.stage<1||r.stage>2||r.group>3||!r.count)return false;
        const unsigned bound=r.group==3?1:pass.slots[r.group];
        if(r.slot>=bound||r.count>bound-r.slot)return false;
        if(r.registerSet==3){
            const unsigned stage=r.stage-1,limit=stage?16u:4u;
            if(r.group>=3||r.reg>=limit||r.count>limit-r.reg)return false;
            for(unsigned j=0;j<r.count;++j){
                const auto bit=uint16_t(1u<<(r.reg+j));
                if(n.occupied[stage]&bit)return false;
                n.occupied[stage]|=bit;
                if(r.group==1){
                    const unsigned slot=r.slot+j;
                    const auto* f=m.Find(slot);
                    if(!f||f->kind!=1||f->width!=1||!f->words[0]||
                       (j==0&&f->nameCrc!=r.nameCrc))return false;
                    n.textures.set(slot);n.materialSamplers[stage][slot]|=bit;
                }else n.external[stage]|=bit;
            }
        }else if(r.group==1){
            // Extra typed fields and material boolean routes still need
            // independent runtime semantics; do not treat them as floats.
            if(r.registerSet!=2)return false;
            for(unsigned j=0;j<r.count;++j){
                const unsigned slot=r.slot+j;
                const auto* f=m.Find(slot);
                if(f&&(f->kind!=0||!f->width||f->width>4||
                       (j==0&&f->nameCrc!=r.nameCrc)))return false;
                n.floats.set(slot);
            }
        }
    }
    if((n.floats&n.textures).any())return false;
    out=n;return true;
}
struct AuthoredFloatBlock {
    std::vector<RawMaterialSlot> slots;
    std::vector<uint8_t> valid, partialWidth;
    MaterialBlock Block()const noexcept{return {slots,valid};}
};
// The caller has to establish exact model/surface and unmodified authored
// values for the selected draw. Full authored vectors can be used as-is.
// Scalar/vec2/vec3 preserve only their authored lanes and stay invalid
// as full vectors. The actual native bytecode gate may separately prove
// that the absent components are unread. Missing dynamic fields remain absent.
inline bool PrepareAuthoredFloats(const AuthoredMaterialRecord& m,const AuthoredPassNeeds& needs,
                                 const MaterialBlock& live,AuthoredFloatBlock& out){
    if(m.slots>512)return false;
    const bool absent=live.slots.empty()&&live.valid.empty();
    if(!absent&&(live.slots.size()!=m.slots||live.valid.size()!=m.slots))return false;
    for(auto v:live.valid)if(v>1)return false;
    AuthoredFloatBlock candidate;
    candidate.slots.resize(m.slots);candidate.valid.resize(m.slots);candidate.partialWidth.resize(m.slots);
    for(unsigned s=0;s<512;++s){
        if(!needs.floats.test(s))continue;
        if(s>=m.slots)return false;
        const auto* f=m.Find(s);
        if(f&&(f->kind!=0||!f->width||f->width>4))return false;
        if(!absent&&live.valid[s]){
            if(f)for(unsigned lane=0;lane<f->width;++lane)
                if(live.slots[s][lane]!=f->words[lane])return false;
            candidate.slots[s]=live.slots[s];candidate.valid[s]=1;
        }else if(f&&f->width==4){
            candidate.slots[s]=f->words;candidate.valid[s]=1;
        }else if(f){
            for(unsigned lane=0;lane<f->width;++lane)candidate.slots[s][lane]=f->words[lane];
            candidate.partialWidth[s]=static_cast<uint8_t>(f->width);
        }
    }
    out=std::move(candidate);return true;
}
// Resolve signs from authenticated source texture IDs, not native sampler
// flags. The caller supplies exact external signs. Unsupported VS gamma
// and external signed routes remain rejected. The signed predicate must
// verify the native FP16 DDS identity before admission.
template<class SignReader,class SignedCheck>
bool ResolveAuthoredSigns(const AuthoredMaterialRecord& m,const AuthoredPassNeeds& n,
                         const WorldExternalSigns& external,SignReader&& sign,SignedCheck&& signedCheck,
                         WorldResolvedSigns& out){
    WorldResolvedSigns v;
    for(unsigned stage=0;stage<2;++stage){
        if(external.known[stage]!=n.external[stage]||external.signedSource[stage]||
           (external.gamma[stage]&~external.known[stage])||(stage==0&&external.gamma[stage]))return false;
        v.gamma[stage]=external.gamma[stage];v.occupied[stage]=external.known[stage];
    }
    for(unsigned slot=0;slot<512;++slot){
        if(!n.textures.test(slot))continue;
        if(slot>=m.slots)return false;
        const auto* f=m.Find(slot);
        if(!f||f->kind!=1||f->width!=1||!f->words[0])return false;
        WorldSourceSign mode;
        if(!sign(f->words[0],mode))return false;
        if(mode!=WorldSourceSign::Linear&&mode!=WorldSourceSign::Pwl&&mode!=WorldSourceSign::Signed)return false;
        if(mode==WorldSourceSign::Signed&&!signedCheck(f->words[0]))return false;
        if(!n.materialSamplers[0][slot]&&!n.materialSamplers[1][slot])return false;
        for(unsigned stage=0;stage<2;++stage){
            const auto mask=n.materialSamplers[stage][slot];
            if((v.occupied[stage]&mask)||(stage==0&&(mask&~15u))||
               (stage==0&&mask&&mode!=WorldSourceSign::Linear))return false;
            v.occupied[stage]|=mask;
            if(mode==WorldSourceSign::Pwl)v.gamma[stage]|=mask;
            if(mode==WorldSourceSign::Signed)v.signedSource[stage]|=mask;
        }
    }
    if(v.occupied!=n.occupied)return false;
    out=v;return true;
}
}
