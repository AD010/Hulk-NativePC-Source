#pragma once
#include "Sm3OriginalModelOwner.h"
#include "Sm3AuthoredMaterialCatalog.h"
#include "Sm3MeshOwnerTable.h"
#include <tuple>
namespace hulkpc::sm3 {
class OriginalMeshCrosswalk {
    std::vector<OriginalMeshPair> rows_;
public:
    template<class SourceCheck>
    bool Parse(std::span<const uint8_t> b,SourceCheck&& sourceCheck,unsigned version=2){
        return DecodeMeshOwnerTable(b,version,std::forward<SourceCheck>(sourceCheck),rows_);
    }
    bool ParseBank(std::span<const uint8_t> b,const AuthoredMaterialCatalog& source,unsigned version=2){
        return Parse(b,[&](const OriginalMeshPair& r){
            const auto* m=source.Find(r.model,r.xboxOrdinal);
            return m&&m->key==r.xboxKey&&m->classId==r.xboxClass;
        },version);
    }
    const OriginalMeshPair* Find(const OriginalModelMeshOwner& owner,uint32_t item)const noexcept{
        if(!item||item!=owner.materialObject)return nullptr;
        const auto key=std::tuple{owner.modelId,owner.group,owner.meshOrdinal};
        const auto i=std::lower_bound(rows_.begin(),rows_.end(),key,[](const auto& r,auto k){return r.Key()<k;});
        if(i==rows_.end()||i->Key()!=key||i->pcOrdinal!=owner.surfaceOrdinal||
           i->nameHash!=owner.surfaceNameHash||i->vertices!=owner.vertices||i->triangles!=owner.triangles)return nullptr;
        return &*i;
    }
    const auto& Rows()const noexcept{return rows_;}
};
}
