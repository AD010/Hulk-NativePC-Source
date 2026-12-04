#pragma once
#include "Sm3OriginalModelOwner.h"
#include "Sm3WorldMaterialCatalog.h"
#include <span>
#include <algorithm>
#include <cstring>

namespace hulkpc::sm3 {
struct OriginalSurfacePair {
    uint32_t model{},pcOrdinal{},xboxOrdinal{},nameHash{},pcKey{},xboxKey{},diffuse{},pcClass{},xboxClass{};
};
class OriginalSurfaceCrosswalk {
    std::vector<OriginalSurfacePair> rows_;
public:
    bool Parse(std::span<const uint8_t> bytes,const WorldMaterialCatalog& materials){
        auto u=[](const uint8_t* p){return uint32_t(p[0])|uint32_t(p[1])<<8|uint32_t(p[2])<<16|uint32_t(p[3])<<24;};
        if(bytes.size()!=1420||std::memcmp(bytes.data(),"HSM3OWN1",8)||u(bytes.data()+8)!=1||u(bytes.data()+12)!=39)return false;
        std::vector<OriginalSurfacePair> rows;rows.reserve(39);
        for(size_t i=16;i<bytes.size();i+=36){
            const auto p=bytes.data()+i;
            OriginalSurfacePair r{u(p),u(p+4),u(p+8),u(p+12),u(p+16),u(p+20),u(p+24),u(p+28),u(p+32)};
            if(!r.model||r.pcOrdinal>=1024||r.xboxOrdinal>=1024||!r.nameHash||!r.pcKey||!r.pcClass||!r.diffuse||
               (!rows.empty()&&std::pair{r.model,r.pcOrdinal}<=std::pair{rows.back().model,rows.back().pcOrdinal}))return false;
            const auto* x=materials.Find(r.model,r.xboxOrdinal);
            if(!x||x->key!=r.xboxKey||x->material.classId!=r.xboxClass||x->material.textures[0]!=r.diffuse)return false;
            rows.push_back(r);
        }
        rows_=std::move(rows);return true;
    }
    const OriginalSurfacePair* Find(const OriginalModelMeshOwner& owner,uint32_t item)const noexcept {
        // Do not infer that a render item is the model's material object.
        // Require equality with the actual object returned by the native loader.
        if(!item||item!=owner.materialObject)return nullptr;
        const auto key=std::pair{owner.modelId,owner.surfaceOrdinal};
        const auto it=std::lower_bound(rows_.begin(),rows_.end(),key,[](const auto& r,auto k){return std::pair{r.model,r.pcOrdinal}<k;});
        return it!=rows_.end()&&std::pair{it->model,it->pcOrdinal}==key&&it->nameHash==owner.surfaceNameHash?&*it:nullptr;
    }
    const auto& Rows()const noexcept{return rows_;}
};
} // namespace hulkpc::sm3
