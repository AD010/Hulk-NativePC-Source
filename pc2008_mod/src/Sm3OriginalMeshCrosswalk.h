#pragma once
#include "Sm3OriginalModelOwner.h"
#include "Sm3AuthoredMaterialCatalog.h"
#include <tuple>
namespace hulkpc::sm3 {
inline constexpr size_t OriginalMeshCrosswalkBytes=16+243*56;
inline constexpr wchar_t OriginalMeshCrosswalkSha[]=L"a139db0617ec7666362677b72cf8cc5e3f94126478f0aa5df14f1044d0e65599";
struct OriginalMeshPair {
    uint32_t model{},pcOrdinal{},xboxOrdinal{},nameHash{},pcKey{},xboxKey{},pcClass{},xboxClass{},
             pcGroup{},pcMesh{},xboxGroup{},xboxMesh{},vertices{},triangles{};
    auto Key()const noexcept{return std::tuple{model,pcGroup,pcMesh};}
};
class OriginalMeshCrosswalk {
    std::vector<OriginalMeshPair> rows_;
public:
    template<class SourceCheck>
    bool Parse(std::span<const uint8_t> b,SourceCheck&& sourceCheck){
        auto u=[](const uint8_t* p){return uint32_t(p[0])|uint32_t(p[1])<<8|uint32_t(p[2])<<16|uint32_t(p[3])<<24;};
        if(b.size()!=OriginalMeshCrosswalkBytes||std::memcmp(b.data(),"HSM3OWN2",8)||u(b.data()+8)!=2||u(b.data()+12)!=243)return false;
        std::vector<OriginalMeshPair> rows;rows.reserve(243);
        for(size_t at=16;at<b.size();at+=56){
            const auto* p=b.data()+at;
            OriginalMeshPair r{u(p),u(p+4),u(p+8),u(p+12),u(p+16),u(p+20),u(p+24),u(p+28),
                u(p+32),u(p+36),u(p+40),u(p+44),u(p+48),u(p+52)};
            if(!r.model||r.pcOrdinal>=1024||r.xboxOrdinal>=1024||!r.nameHash||!r.pcKey||!r.xboxKey||
               !r.pcClass||!r.xboxClass||r.pcGroup>=10000||r.pcMesh>=10000||r.xboxGroup>=10000||
               r.xboxMesh>=10000||r.vertices<3||r.vertices>65535||!r.triangles||r.triangles>65535/3||
               (!rows.empty()&&r.Key()<=rows.back().Key())||!sourceCheck(r))return false;
            rows.push_back(r);
        }
        rows_=std::move(rows);return true;
    }
    bool ParseBank(std::span<const uint8_t> b,const AuthoredMaterialCatalog& source){
        return Parse(b,[&](const OriginalMeshPair& r){
            const auto* m=source.Find(r.model,r.xboxOrdinal);
            return m&&m->key==r.xboxKey&&m->classId==r.xboxClass;
        });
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
