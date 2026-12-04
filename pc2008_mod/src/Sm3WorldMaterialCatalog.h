#pragma once
#include "Sm3WorldMaterialWire.h"
#include <vector>
#include <utility>
#include <algorithm>
#include <cstring>
#include <map>
namespace hulkpc::sm3 {
struct WorldMaterialRecord {
    uint32_t model{},ordinal{},key{},size{};
    std::array<uint8_t,52> bytes{};
    WorldMaterialWire material{};
    std::span<const uint8_t> Wire()const noexcept{return std::span<const uint8_t>(bytes).first(size);}
};
class WorldMaterialCatalog {
    std::vector<WorldMaterialRecord> rows_;
public:
    bool Parse(std::span<const uint8_t> b) {
        auto u=[](const uint8_t* p){return uint32_t(p[0])|uint32_t(p[1])<<8|uint32_t(p[2])<<16|uint32_t(p[3])<<24;};
        if(b.size()!=238892||std::memcmp(b.data(),"HSM3WIR1",8)||u(b.data()+8)!=1||u(b.data()+12)!=3662)return false;
        std::vector<WorldMaterialRecord> rows;rows.reserve(3662);
        std::map<uint32_t,std::array<uint8_t,52>> keys;
        unsigned metal=0,plastic=0;
        for(size_t at=16;at<b.size();){
            if(b.size()-at<16)return false;
            auto p=b.data()+at;
            WorldMaterialRecord r{};r.model=u(p);r.ordinal=u(p+4);r.key=u(p+8);r.size=u(p+12);at+=16;
            if(!r.model||r.ordinal>=1024||(r.size!=40&&r.size!=52)||r.size>b.size()-at||
               (!rows.empty()&&std::pair{r.model,r.ordinal}<=std::pair{rows.back().model,rows.back().ordinal}))return false;
            std::copy_n(b.data()+at,r.size,r.bytes.begin());at+=r.size;
            if(!DecodeWorldMaterial(r.Wire(),r.key,r.material))return false;
            auto [i,inserted]=keys.emplace(r.key,r.bytes);
            if(!inserted&&i->second!=r.bytes)return false;
            if(r.material.classId==0x4d82b383u)++metal;else ++plastic;
            rows.push_back(r);
        }
        if(rows.size()!=3662||keys.size()!=978||metal!=2817||plastic!=845)return false;
        rows_=std::move(rows);return true;
    }
    const WorldMaterialRecord* Find(uint32_t model,uint32_t ordinal)const noexcept {
        auto id=std::pair{model,ordinal};
        const auto it=std::lower_bound(rows_.begin(),rows_.end(),id,[](const auto& r,auto key){
            return std::pair{r.model,r.ordinal}<key;
        });
        return it!=rows_.end()&&it->model==model&&it->ordinal==ordinal?&*it:nullptr;
    }
    const auto& Rows()const noexcept{return rows_;}
};
}
