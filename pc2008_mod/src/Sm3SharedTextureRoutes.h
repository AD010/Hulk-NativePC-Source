#pragma once
#include <array>
#include <cstdint>
#include <span>
#include <vector>
#include <utility>

namespace hulkpc::sm3 {
struct SharedTextureRoute {
    uint32_t stage{},slot{},pcSampler{},xboxSampler{};
    bool operator==(const SharedTextureRoute&) const noexcept=default;
};
// Caller must authenticate equal serialized group-1 schemas, active pass,
// and both binding tables. A slot is not a texture solely by its ordinal.
// This is route equivalence, not texture-content or gamma equivalence.
template<class PcRun,class SourceRun>
bool BuildSharedTextureRoutes(std::span<const PcRun> pc,std::span<const SourceRun> source,
    std::span<const uint8_t> textureValid,std::vector<SharedTextureRoute>& out){
    if(textureValid.size()>512)return false;
    for(auto v:textureValid)if(v>1)return false;
    std::array<std::array<bool,16>,2> pcUsed{},xbUsed{};
    std::vector<SharedTextureRoute> result;
    for(const auto& r:pc){
        if(r.kind!=1)continue;
        if(r.stage<1||r.stage>2||r.group>=3||!r.count)return false;
        const unsigned limit=r.stage==1?4:16;
        if(r.reg>=limit||r.count>limit-r.reg)return false;
        if(r.group==1&&(r.slot>=textureValid.size()||r.count>textureValid.size()-r.slot))return false;
        for(unsigned j=0;j<r.count;++j){
            auto& used=pcUsed[r.stage-1][r.reg+j];
            if(used||(r.group==1&&textureValid[r.slot+j]!=1))return false;
            used=true;
        }
    }
    for(const auto& r:source){
        if(r.registerSet!=3)continue;
        if(r.stage<1||r.stage>2||r.group!=1||!r.count||r.slot>=textureValid.size()||r.count>textureValid.size()-r.slot)return false;
        const unsigned limit=r.stage==1?4:16;
        if(r.reg>=limit||r.count>limit-r.reg)return false;
        for(unsigned j=0;j<r.count;++j){
            const unsigned slot=r.slot+j;
            auto& used=xbUsed[r.stage-1][r.reg+j];
            if(used||textureValid[slot]!=1)return false;
            unsigned matches=0,pcSampler=0;
            for(const auto& p:pc){
                if(p.kind!=1||p.group!=1||p.stage!=r.stage||slot<p.slot||slot-p.slot>=p.count)continue;
                ++matches;pcSampler=p.reg+slot-p.slot;
            }
            if(matches!=1)return false;
            used=true;result.push_back({r.stage,slot,pcSampler,r.reg+j});
        }
    }
    out=std::move(result);return true;
}
}
