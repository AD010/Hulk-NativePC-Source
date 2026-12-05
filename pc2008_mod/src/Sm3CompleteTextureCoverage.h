#pragma once
#include <cstdint>
#include <cstddef>
#include <set>

namespace hulkpc::sm3 {
struct CompleteTextureCoverage {
    size_t base{},supplemental{},sourceIds{},materialReferences{},materialIds{};
    bool operator==(const CompleteTextureCoverage&)const noexcept=default;
};
// Catalogs have already passed their independent format and digest gates.
// The two DDS directories must partition the exact source sign table.
// Every counted texture reference in the authenticated material corpus
// must resolve; this does not prove sampler, gamma or shader behavior.
template<class Base,class Extra,class Materials,class HasSign>
bool VerifyCompleteTextureSources(const Base& base,const Extra& extra,
    const Materials& materials,HasSign&& hasSign,CompleteTextureCoverage& out){
    CompleteTextureCoverage c{};
    c.base=base.size();c.supplemental=extra.size();
    if(c.base!=1328||c.supplemental!=5341||materials.size()!=11622)return false;
    std::set<uint32_t> ids,used;
    for(const auto& r:base)if(!r.id||!ids.insert(r.id).second||!hasSign(r.id))return false;
    for(const auto& r:extra)if(!r.texture.id||!ids.insert(r.texture.id).second||!hasSign(r.texture.id))return false;
    c.sourceIds=ids.size();
    for(const auto& r:materials)for(const auto& f:r.fields){
        if(f.kind!=1)continue;
        if(f.width!=1||!ids.contains(f.words[0]))return false;
        used.insert(f.words[0]);++c.materialReferences;
    }
    c.materialIds=used.size();
    if(c.sourceIds!=6669||c.materialReferences!=42357||c.materialIds!=5996)return false;
    out=c;return true;
}
}
