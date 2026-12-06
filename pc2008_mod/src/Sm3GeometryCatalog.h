#pragma once
#include "Sm3GeometryView.h"
#include "Sm3SkinningContract.h"
#include <algorithm>
#include <tuple>
#include <utility>
#include <vector>

namespace hulkpc::sm3 {
inline constexpr size_t GeometryCatalogCount=17143;
inline constexpr size_t GeometryCatalogRowBytes=184;
inline constexpr size_t GeometryCatalogBytes=24+GeometryCatalogCount*GeometryCatalogRowBytes;
inline constexpr uint64_t GeometryBankBytes=198593434;
inline constexpr wchar_t GeometryCatalogSha[]=L"ea23cbad5b91f9c687db793d91beabb5cbb252cd3f79ea97f090f358fff55b92";
struct GeometryCatalogRecord {
    uint32_t model{},group{},mesh{},surface{},classId{},sourceOffset{},vertices{},indices{},stride{},attributes{},bytes{},paletteCount{};
    uint64_t offset{};
    std::array<uint8_t,32> source{},payload{};
    std::array<uint16_t,32> palette{};
    auto Key()const noexcept{return std::tuple{model,group,mesh};}
};
class GeometryCatalog {
    std::vector<GeometryCatalogRecord> rows_;
public:
    bool Parse(std::span<const uint8_t> b,uint64_t bankSize){
        if(bankSize!=GeometryBankBytes||b.size()!=GeometryCatalogBytes||std::memcmp(b.data(),"HSM3GIX1",8)||
           GeoU32(b.data()+8)!=1||GeoU32(b.data()+12)!=GeometryCatalogCount||
           (uint64_t(GeoU32(b.data()+20))<<32|GeoU32(b.data()+16))!=bankSize)return false;
        std::vector<GeometryCatalogRecord> rows;rows.reserve(GeometryCatalogCount);
        uint64_t end=0,vertices=0,indices=0;unsigned skinned=0;
        for(size_t at=24;at<b.size();at+=GeometryCatalogRowBytes){
            const auto* p=b.data()+at;
            GeometryCatalogRecord r{GeoU32(p),GeoU32(p+4),GeoU32(p+8),GeoU32(p+12),GeoU32(p+16),GeoU32(p+20),
                GeoU32(p+24),GeoU32(p+28),GeoU32(p+32),GeoU32(p+36),GeoU32(p+40),GeoU32(p+44),
                uint64_t(GeoU32(p+52))<<32|GeoU32(p+48),{},{},{}};
            std::copy_n(p+56,32,r.source.begin());std::copy_n(p+88,32,r.payload.begin());
            for(unsigned j=0;j<32;++j)r.palette[j]=GeoU16(p+120+2*j);
            if(!r.model||!r.classId||!r.sourceOffset||r.group>=10000||r.mesh>=10000||r.surface>=1024||
               r.vertices<3||r.vertices>65535||r.indices<3||r.indices>65535||r.indices%3||
               r.indices<r.vertices/2||r.indices>64u*r.vertices||r.attributes<2||r.attributes>16||
               r.stride!=16u*(r.attributes-1)||r.paletteCount>31||r.offset!=end||
               r.bytes!=64+4u*r.attributes+uint64_t(r.vertices)*r.stride+2u*r.indices||
               r.bytes>bankSize-end||(!rows.empty()&&r.Key()<=rows.back().Key())||
               std::all_of(r.source.begin(),r.source.end(),[](auto x){return !x;})||
               std::all_of(r.payload.begin(),r.payload.end(),[](auto x){return !x;}))return false;
            std::array<bool,122> used{};
            for(unsigned j=0;j<32;++j){const auto v=r.palette[j];
                if(j<r.paletteCount){if(v>=used.size()||used[v])return false;used[v]=true;}
                else if(v)return false;
            }
            if(!rows.empty()&&r.model==rows.back().model&&
               (r.source!=rows.back().source||r.sourceOffset<=rows.back().sourceOffset))return false;
            end+=r.bytes;vertices+=r.vertices;indices+=r.indices;skinned+=r.paletteCount!=0;rows.push_back(r);
        }
        if(end!=bankSize||vertices!=2523469||indices!=5816121||skinned!=733)return false;
        rows_=std::move(rows);return true;
    }
    const GeometryCatalogRecord* Find(uint32_t model,uint32_t group,uint32_t mesh)const noexcept{
        const auto key=std::tuple{model,group,mesh};
        const auto i=std::lower_bound(rows_.begin(),rows_.end(),key,[](const auto& r,auto k){return r.Key()<k;});
        return i!=rows_.end()&&i->Key()==key?&*i:nullptr;
    }
    const auto& Rows()const noexcept{return rows_;}
};
// Identity check is in addition to the per-record digest, not a substitute.
inline bool MatchesGeometryRecord(const GeometryCatalogRecord& r,std::span<const uint8_t> bytes,GeometryView& out)noexcept{
    GeometryView g;
    if(bytes.size()!=r.bytes||!ParseGeometry(bytes,g)||g.model!=r.model||g.sourceOffset!=r.sourceOffset||
       g.source!=r.source||g.vertexCount!=r.vertices||g.indexCount!=r.indices||g.stride!=r.stride||
       g.attributeCount!=r.attributes)return false;
    unsigned weight=NoSkinLane,index=NoSkinLane;
    for(unsigned i=0;i<g.attributeCount;++i){
        const auto& a=g.attributes[i];
        if(a.usage==1)weight=a.offset;
        if(a.usage==2)index=a.offset;
    }
    if(CheckSourceSkinning(g.vertices,g.vertexCount,g.stride,r.paletteCount,weight,index)==SourceSkinning::Invalid)return false;
    out=g;return true;
}
}
