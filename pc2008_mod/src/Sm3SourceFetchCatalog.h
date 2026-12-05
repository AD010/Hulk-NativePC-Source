#pragma once
#include "Sm3SourceSamplerCatalog.h"
#include <bit>

namespace hulkpc::sm3 {
inline constexpr size_t SourceFetchBankBytes=16+24*SourceSamplerPassCount;
inline constexpr wchar_t SourceFetchBankSha[]=L"683e10a10d0c5120cef3290c79b77d7e0e720490cff70279eb8f722ab6561f04";
struct SourceFetchPass {
    uint32_t effect{},ordinal{};
    uint16_t vsMask{},vsComplex{},psInherited{},psPoint{},psComplex{},psSamples{},psSpecial{},vsSamples{};
};
// A bounded subset of D3D9 sampler state, not a complete state block.
// Values are D3DTEXTUREADDRESS and D3DTEXTUREFILTERTYPE enums. Original
// PC table 85d390 and setter 005dec37 confirm the four filter fields.
struct NativeSourceSamplerFields {
    uint32_t u{},v{},w{},min{},mag{},mip{},maxAnisotropy{};
    bool operator==(const NativeSourceSamplerFields&)const=default;
};
struct NativeSimpleSourceSamplers {
    uint16_t occupied{};
    std::array<NativeSourceSamplerFields,16> states{};
    bool operator==(const NativeSimpleSourceSamplers&)const=default;
};
// Only normalized 2D implicit-LOD samples without instruction offsets or
// special fetch operations qualify here. This is NOT proof that translated
// HLSL faithfully implements the fetch or that runtime texture IDs match.
inline bool ResolveSimpleSourceSamplers(const SourceFetchPass& pass,const SourcePixelSamplerPlan& source,
                                        NativeSimpleSourceSamplers& out)noexcept {
    const uint16_t mask=pass.psInherited|pass.psPoint;
    if(pass.vsMask||pass.vsComplex||pass.psComplex||pass.psSpecial||
       (pass.psInherited&pass.psPoint)||source.occupied!=mask)return false;
    constexpr std::array<std::array<uint32_t,4>,7> native{{
        {{1,1,1,1}},{{2,2,1,1}},{{2,2,2,1}},{{2,2,2,1}},{{3,2,2,2}},{{3,2,2,4}},{{3,2,2,8}}
    }};
    NativeSimpleSourceSamplers candidate;candidate.occupied=mask;
    for(unsigned i=0;i<16;++i){const auto bit=uint16_t(1u<<i);if(!(mask&bit))continue;
        const auto& s=source.states[i];
        // Xenos anisotropic setters consult a format-dependent table. The
        // original PC preset alone cannot establish exact anisotropic behavior.
        if(s.preset>=4||s.filter!=SourceSamplerPresets[s.preset]||s.u>1||s.v>1||s.w!=0)return false;
        auto f=native[s.preset];
        if(pass.psPoint&bit){
            // The instruction forces point min/mag/mip. Anisotropic
            // presets were excluded above, even for this override.
            f=native[0];
        }
        candidate.states[i]={uint32_t(s.u)+1u,uint32_t(s.v)+1u,1u,f[0],f[1],f[2],f[3]};
    }
    out=candidate;return true;
}
// Verify all seven mapped fields in the caller's actual logical sampler
// arrays. Other D3D9 fields (LOD bias, border color, sRGB, etc.) retain
// their existing independent witness requirements; they are not filled here.
template<class Table,class Reader>
bool VerifySimpleSourceSamplerInputs(const Table& table,uint32_t effect,uint32_t ordinal,
    const NativeSimpleSourceSamplers& plan,Reader&& read){
    const auto* pass=table.Find(effect,ordinal);if(!pass)return false;
    uint16_t seen=0;
    for(const auto& r:table.Runs(*pass))if(r.registerSet==3){
        if(r.stage!=2||r.group>=3||!r.count||r.reg>=16||r.count>16-r.reg||
           r.slot>=pass->slots[r.group]||r.count>pass->slots[r.group]-r.slot)return false;
        for(unsigned j=0;j<r.count;++j){const unsigned reg=r.reg+j;const auto bit=uint16_t(1u<<reg);
            if(!(plan.occupied&bit)||(seen&bit))return false;
            const auto* s=read(r.group,r.slot+j);if(!s)return false;
            const auto& x=plan.states[reg];
            if((*s)[0]!=x.u||(*s)[1]!=x.v||(*s)[2]!=x.w||(*s)[5]!=x.min||
               (*s)[4]!=x.mag||(*s)[6]!=x.mip||(*s)[9]!=x.maxAnisotropy)return false;
            seen|=bit;
        }
    }
    return seen==plan.occupied;
}
class SourceFetchCatalog {
    std::vector<SourceFetchPass> rows_;
    static uint32_t U32(const uint8_t* p)noexcept{return uint32_t(p[0])|uint32_t(p[1])<<8|uint32_t(p[2])<<16|uint32_t(p[3])<<24;}
    static uint16_t U16(const uint8_t* p)noexcept{return uint16_t(p[0]|uint16_t(p[1])<<8);}
    static auto Key(const SourceFetchPass& p)noexcept{return std::pair{p.effect,p.ordinal};}
public:
    template<class Table> bool Parse(std::span<const uint8_t> b,const Table& table){
        if(b.size()!=SourceFetchBankBytes||std::memcmp(b.data(),"HSM3SFP1",8)||U32(b.data()+8)!=1||
           U32(b.data()+12)!=SourceSamplerPassCount||table.PassCount()!=SourceSamplerPassCount)return false;
        std::vector<SourceFetchPass> rows;rows.reserve(SourceSamplerPassCount);
        unsigned vsSamples=0,psSamples=0,special=0,pointPasses=0,complexPasses=0;
        for(size_t at=16;at<b.size();at+=24){const auto* p=b.data()+at;
            SourceFetchPass r{U32(p),U32(p+4),U16(p+8),U16(p+10),U16(p+12),U16(p+14),U16(p+16),U16(p+18),U16(p+20),U16(p+22)};
            const uint16_t ps=r.psInherited|r.psPoint;
            if(!r.effect||(!rows.empty()&&Key(r)<=Key(rows.back()))||(r.vsMask&~15u)||
               (r.vsComplex&~r.vsMask)||(r.psInherited&r.psPoint)||(r.psComplex&~ps)||
               r.vsSamples<std::popcount(r.vsMask)||r.psSamples<std::popcount(ps)||
               bool(r.vsSamples)!=bool(r.vsMask)||bool(r.psSamples)!=bool(ps))return false;
            const auto* pass=table.Find(r.effect,r.ordinal);if(!pass)return false;
            std::array<uint16_t,2> masks{};
            for(const auto& run:table.Runs(*pass))if(run.registerSet==3){
                if(run.stage<1||run.stage>2||run.group>=3||!run.count)return false;
                const auto limit=run.stage==1?4u:16u;
                if(run.reg>=limit||run.count>limit-run.reg)return false;
                for(unsigned j=0;j<run.count;++j){const auto bit=uint16_t(1u<<(run.reg+j));
                    if(masks[run.stage-1]&bit)return false;
                    masks[run.stage-1]|=bit;}
            }
            if(masks[0]!=r.vsMask||masks[1]!=ps)return false;
            vsSamples+=r.vsSamples;psSamples+=r.psSamples;special+=r.psSpecial;
            pointPasses+=r.psPoint!=0;complexPasses+=r.psComplex!=0||r.psSpecial!=0;
            rows.push_back(r);
        }
        if(vsSamples!=1||psSamples!=4773||special!=7||pointPasses!=3||complexPasses!=264)return false;
        rows_=std::move(rows);return true;
    }
    const SourceFetchPass* Find(uint32_t effect,uint32_t ordinal)const noexcept{
        const auto key=std::pair{effect,ordinal};auto it=std::lower_bound(rows_.begin(),rows_.end(),key,[](const auto& r,const auto& k){return Key(r)<k;});
        return it!=rows_.end()&&Key(*it)==key?&*it:nullptr;
    }
    size_t PassCount()const noexcept{return rows_.size();}
};
}
