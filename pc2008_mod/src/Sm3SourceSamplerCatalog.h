#pragma once
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <span>
#include <string_view>
#include <utility>
#include <vector>

namespace hulkpc::sm3 {
// Original USA ShaderEffect pass+50h indexes four-byte rows; +57h counts them.
// 825f84c0/825f8608 set the preset then U/V and W=0 (source enum).
// 825f9d48 applies a per-slot preset override only if word2 bit31 is set.
// Values below are SOURCE enums, never D3D9 sampler enum values.
inline constexpr size_t SourceSamplerPassCount=2597,SourceSamplerRowCount=4419;
inline constexpr size_t SourceSamplerBankBytes=20+16*SourceSamplerPassCount+4*SourceSamplerRowCount;
inline constexpr wchar_t SourceSamplerBankSha[]=L"b369a622b617e155c74f32fba6ff7892db0fe8cfa33fe81c04f3a086a12faabf";
struct SourceSamplerPreset {uint32_t min{},mag{},mip{},anisotropy{};bool operator==(const SourceSamplerPreset&)const=default;};
// Original USA table at 82e30120, raw four words in call order.
// The labels describe the calls, not the hardware's effective filter when
// an individual texture-fetch instruction overrides the fetch constant.
inline constexpr std::array<SourceSamplerPreset,7> SourceSamplerPresets{{
    {0,0,0,1},{1,1,0,1},{1,1,1,1},{1,1,1,1},{4,1,1,2},{4,1,1,4},{4,1,1,8}
}};
struct SourceSamplerDefault {uint8_t reg{},preset{},u{},v{};bool operator==(const SourceSamplerDefault&)const=default;};
struct SourceSamplerState {
    uint8_t preset{},u{},v{},w{};
    SourceSamplerPreset filter{};
    bool overrideApplied{};
    bool operator==(const SourceSamplerState&)const=default;
};
struct SourcePixelSamplerPlan {
    uint16_t occupied{};
    std::array<SourceSamplerState,16> states{};
    bool operator==(const SourcePixelSamplerPlan&)const=default;
};
// Word2 is taken from the actual typed source texture slot. Known=1 is an
// explicit draw-time witness; initial zero memory is NOT a live witness.
struct SourceSamplerOverrideBlock {
    std::span<const uint32_t> words;
    std::span<const uint8_t> known;
};
class SourceSamplerCatalog {
    struct Pass {uint32_t effect{},ordinal{},first{},count{};};
    std::vector<Pass> passes_;
    std::vector<SourceSamplerDefault> rows_;
    static uint32_t U32(const uint8_t* p)noexcept{
        return uint32_t(p[0])|(uint32_t(p[1])<<8)|(uint32_t(p[2])<<16)|(uint32_t(p[3])<<24);
    }
    static auto Key(const Pass& p)noexcept{return std::pair{p.effect,p.ordinal};}
    template<class Table> static bool RouteMask(const Table& table,uint32_t effect,uint32_t ordinal,uint16_t& out){
        const auto* pass=table.Find(effect,ordinal);if(!pass)return false;
        uint16_t mask=0;
        for(const auto& run:table.Runs(*pass)){
            if(run.stage!=2||run.registerSet!=3)continue;
            if(run.group>=3||!run.count||run.reg>=16||run.count>16-run.reg||
               run.slot>=pass->slots[run.group]||run.count>pass->slots[run.group]-run.slot)return false;
            for(unsigned j=0;j<run.count;++j){const auto bit=uint16_t(1u<<(run.reg+j));if(mask&bit)return false;mask|=bit;}
        }
        out=mask;return true;
    }
    const Pass* FindPass(uint32_t effect,uint32_t ordinal)const noexcept{
        const auto k=std::pair{effect,ordinal};
        const auto it=std::lower_bound(passes_.begin(),passes_.end(),k,[](const auto& p,const auto& key){return Key(p)<key;});
        return it!=passes_.end()&&Key(*it)==k?&*it:nullptr;
    }
public:
    // Caller authenticates the private bank SHA before admission. Cross-check
    // every pixel sampler register with the already authenticated MAT1 routes.
    template<class Table> bool Parse(std::span<const uint8_t> b,const Table& table){
        if(b.size()!=SourceSamplerBankBytes||std::memcmp(b.data(),"HSM3SSP1",8)||
           U32(b.data()+8)!=1||U32(b.data()+12)!=SourceSamplerPassCount||U32(b.data()+16)!=SourceSamplerRowCount||
           table.PassCount()!=SourceSamplerPassCount)return false;
        SourceSamplerCatalog next;next.passes_.reserve(SourceSamplerPassCount);next.rows_.reserve(SourceSamplerRowCount);
        size_t pos=20+16*SourceSamplerPassCount;
        for(size_t i=0;i<SourceSamplerRowCount;++i,pos+=4){
            const auto* p=b.data()+pos;SourceSamplerDefault r{p[0],p[1],p[2],p[3]};
            if(r.reg>=16||(r.preset!=0&&r.preset!=1&&r.preset!=3)||r.u>1||r.v>1)return false;
            next.rows_.push_back(r);
        }
        unsigned first=0;pos=20;
        for(size_t i=0;i<SourceSamplerPassCount;++i,pos+=16){
            const auto* p=b.data()+pos;Pass r{U32(p),U32(p+4),U32(p+8),U32(p+12)};
            if(!r.effect||r.first!=first||r.count>16||r.count>SourceSamplerRowCount-first||
               (!next.passes_.empty()&&Key(r)<=Key(next.passes_.back())))return false;
            uint16_t mask=0,expected=0;
            for(unsigned j=0;j<r.count;++j){const auto bit=uint16_t(1u<<next.rows_[first+j].reg);if(mask&bit)return false;mask|=bit;}
            if(!RouteMask(table,r.effect,r.ordinal,expected)||mask!=expected)return false;
            first+=r.count;next.passes_.push_back(r);
        }
        if(first!=SourceSamplerRowCount)return false;
        *this=std::move(next);return true;
    }
    size_t PassCount()const noexcept{return passes_.size();}
    bool Defaults(uint32_t effect,uint32_t ordinal,std::span<const SourceSamplerDefault>& out)const noexcept{
        const auto* p=FindPass(effect,ordinal);if(!p)return false;
        out=std::span<const SourceSamplerDefault>(rows_).subspan(p->first,p->count);return true;
    }
    // Reproduce the final source preset/address values after the original
    // group binding operations. No COM access, no invented D3D9 state.
    // Missing/wrong type slot evidence rejects transactionally.
    template<class Table> bool Resolve(const Table& table,uint32_t effect,uint32_t ordinal,
        const std::array<SourceSamplerOverrideBlock,3>& blocks,SourcePixelSamplerPlan& out)const{
        std::span<const SourceSamplerDefault> defaults;
        if(!Defaults(effect,ordinal,defaults))return false;
        const auto* pass=table.Find(effect,ordinal);if(!pass)return false;
        SourcePixelSamplerPlan next;
        for(const auto& r:defaults){const auto bit=uint16_t(1u<<r.reg);next.occupied|=bit;
            next.states[r.reg]={r.preset,r.u,r.v,0,SourceSamplerPresets[r.preset],false};}
        for(unsigned g=0;g<3;++g){const auto& b=blocks[g];
            if(b.words.empty()&&b.known.empty())continue;
            if(b.words.size()!=pass->slots[g]||b.known.size()!=b.words.size()||
               std::any_of(b.known.begin(),b.known.end(),[](uint8_t v){return v>1;}))return false;}
        uint16_t seen=0;
        for(const auto& r:table.Runs(*pass)){
            if(r.stage!=2||r.registerSet!=3)continue;
            if(r.group>=3||!r.count||r.reg>=16||r.count>16-r.reg)return false;
            const auto& b=blocks[r.group];
            if(r.slot>=b.words.size()||r.count>b.words.size()-r.slot)return false;
            for(unsigned j=0;j<r.count;++j){const unsigned reg=r.reg+j,slot=r.slot+j;const auto bit=uint16_t(1u<<reg);
                if(!(next.occupied&bit)||(seen&bit)||b.known[slot]!=1)return false;
                seen|=bit;const uint32_t word=b.words[slot];
                if(!(word&0x80000000u))continue;
                const auto preset=word&0x7fffffffu;if(preset>=SourceSamplerPresets.size())return false;
                auto& s=next.states[reg];s.preset=static_cast<uint8_t>(preset);s.filter=SourceSamplerPresets[preset];s.overrideApplied=true;
            }
        }
        if(seen!=next.occupied)return false;
        out=next;return true;
    }
};
}
