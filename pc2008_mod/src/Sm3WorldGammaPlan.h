#pragma once
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <span>
#include <tuple>
#include <utility>
#include <vector>

namespace hulkpc::sm3 {
// Source fetch signs, not D3D9 sampler states. Signed resources are kept
// distinct from gamma and require a separately witnessed native conversion.
enum class WorldSourceSign:uint32_t {Linear=0,Pwl=1,Signed=2};
struct WorldGammaRow {
    uint32_t effect{},ordinal{},key{};
    std::array<uint16_t,2> gamma{},signedSource{},known{},external{};
};
struct WorldExternalSigns {
    std::array<uint16_t,2> known{},gamma{},signedSource{};
};
struct WorldResolvedSigns {
    std::array<uint16_t,2> gamma{},signedSource{},occupied{};
};
class WorldGammaPlan {
    std::vector<std::pair<uint32_t,WorldSourceSign>> signs_;
    std::vector<WorldGammaRow> rows_;
    static uint32_t U32(const uint8_t* p) noexcept {
        return uint32_t(p[0])|uint32_t(p[1])<<8|uint32_t(p[2])<<16|uint32_t(p[3])<<24;
    }
    static uint16_t U16(const uint8_t* p) noexcept {return uint16_t(p[0]|uint16_t(p[1])<<8);}
    static auto Key(const WorldGammaRow& r) noexcept {return std::tuple{r.effect,r.ordinal,r.key};}
public:
    static constexpr size_t SignBytes=16+8*1328;
    static constexpr size_t PlanBytes=16+28*20312;
    bool Parse(std::span<const uint8_t> signs,std::span<const uint8_t> plan) {
        if(signs.size()!=SignBytes||plan.size()!=PlanBytes||
           std::memcmp(signs.data(),"HSM3SGN1",8)||std::memcmp(plan.data(),"HSM3GAM1",8)||
           U32(signs.data()+8)!=1||U32(plan.data()+8)!=1||
           U32(signs.data()+12)!=1328||U32(plan.data()+12)!=20312)return false;
        WorldGammaPlan v;v.signs_.reserve(1328);v.rows_.reserve(20312);
        std::array<unsigned,3> counts{};
        for(size_t at=16;at<signs.size();at+=8){
            const auto id=U32(signs.data()+at),mode=U32(signs.data()+at+4);
            if(!id||mode>2||(!v.signs_.empty()&&id<=v.signs_.back().first))return false;
            ++counts[mode];v.signs_.emplace_back(id,static_cast<WorldSourceSign>(mode));
        }
        if(counts!=std::array<unsigned,3>{656,657,15})return false;
        unsigned passCount=0;std::pair<uint32_t,uint32_t> previous{};
        for(size_t at=16;at<plan.size();at+=28){
            const auto* p=plan.data()+at;
            WorldGammaRow r{U32(p),U32(p+4),U32(p+8),{U16(p+12),U16(p+14)},
                {U16(p+16),U16(p+18)},{U16(p+20),U16(p+22)},{U16(p+24),U16(p+26)}};
            if(!r.key||!((r.effect==0x37363679u&&r.ordinal<21)||
                        (r.effect==0xdfd34f61u&&r.ordinal<20))||
               (!v.rows_.empty()&&Key(r)<=Key(v.rows_.back())))return false;
            for(unsigned i=0;i<2;++i){
                if((r.known[i]&r.external[i])||(r.gamma[i]&r.signedSource[i])||
                   ((r.gamma[i]|r.signedSource[i])&~r.known[i])||
                   (i==0&&((r.known[i]|r.external[i])&~15u)))return false;
            }
            const auto pass=std::pair{r.effect,r.ordinal};
            if(pass!=previous){++passCount;previous=pass;}
            v.rows_.push_back(r);
        }
        if(passCount!=41)return false;
        *this=std::move(v);return true;
    }
    bool Sign(uint32_t id,WorldSourceSign& out)const noexcept {
        const auto i=std::lower_bound(signs_.begin(),signs_.end(),id,
            [](const auto& r,uint32_t k){return r.first<k;});
        if(i==signs_.end()||i->first!=id)return false;
        out=i->second;return true;
    }
    const WorldGammaRow* Find(uint32_t effect,uint32_t ordinal,uint32_t key)const noexcept {
        const auto k=std::tuple{effect,ordinal,key};
        const auto i=std::lower_bound(rows_.begin(),rows_.end(),k,
            [](const auto& r,const auto& target){return Key(r)<target;});
        return i!=rows_.end()&&Key(*i)==k?&*i:nullptr;
    }
    const auto& Rows()const noexcept{return rows_;}
    // Only exact live external slot witnesses may complete the plan.
    // A gamma-specialized program must match the entire resolved mask;
    // setting D3DSAMP_SRGBTEXTURE alone is not an implementation of PWL.
    bool Resolve(uint32_t effect,uint32_t ordinal,uint32_t key,const WorldExternalSigns& live,
                 WorldResolvedSigns& out)const noexcept {
        const auto* p=Find(effect,ordinal,key);if(!p)return false;
        WorldResolvedSigns r;
        for(unsigned i=0;i<2;++i){
            if(live.known[i]!=p->external[i]||
               ((live.gamma[i]|live.signedSource[i])&~live.known[i])||
               (live.gamma[i]&live.signedSource[i]))return false;
            r.gamma[i]=p->gamma[i]|live.gamma[i];
            r.signedSource[i]=p->signedSource[i]|live.signedSource[i];
            r.occupied[i]=p->known[i]|p->external[i];
        }
        out=r;return true;
    }
};
} // namespace hulkpc::sm3
