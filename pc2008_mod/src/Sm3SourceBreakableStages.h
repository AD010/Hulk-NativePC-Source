#pragma once
#include "Sm3GeometryCatalog.h"
#include <map>

namespace hulkpc::sm3 {
inline constexpr size_t SourceBreakableRecordCount=818,SourceBreakableStageCount=1709;
inline constexpr size_t SourceBreakableRecordBytes=80,SourceBreakableStageBytes=64;
inline constexpr size_t SourceBreakableCatalogBytes=24+SourceBreakableRecordCount*SourceBreakableRecordBytes+
    SourceBreakableStageCount*SourceBreakableStageBytes;
inline constexpr wchar_t SourceBreakableCatalogSha[]=L"8ae4d7b0cde9bb73f949f5c4f85dbca1436ff55152c628e0047211256126d538";
struct SourceBreakableRecord {
    uint32_t qd{},first{},count{},bytes{};
    std::array<uint8_t,32> source{},canonical{};
};
struct SourceBreakableStage {
    uint32_t offset{},model{},havok{},instance{},mainSubmodel{},disabledSubmodel{},firstGeometry{},geometryCount{};
    std::array<uint8_t,32> sourceModel{};
};
inline bool NonzeroSourceDigest(const std::array<uint8_t,32>& digest)noexcept{
    return std::any_of(digest.begin(),digest.end(),[](uint8_t x){return x!=0;});
}
// Only exact, pre-relocation, little-endian serialized source records qualify.
// The stage selector does not infer active groups from main/disabled submodels.
template<class Hash>
bool MatchCanonicalBreakableRecord(const SourceBreakableRecord& r,
    std::span<const SourceBreakableStage> stages,std::span<const uint8_t> bytes,Hash&& hash){
    if(bytes.size()!=r.bytes||bytes.size()<136||stages.empty()||stages.size()!=r.count||
       GeoU32(bytes.data())!=72||GeoU32(bytes.data()+4)!=72)return false;
    const auto extent=GeoU32(bytes.data()+24);
    if(extent>bytes.size()-72||extent<64)return false;
    const auto* data=bytes.data()+72;
    const auto first=GeoU32(data+56);
    if(first<64||first%4||first>extent||stages.size()>(extent-first)/92||
       GeoU32(data+first-4)!=r.count)return false;
    for(size_t i=0;i<stages.size();++i){
        const auto& s=stages[i];const size_t at=first+92*i;
        if(at!=s.offset||GeoU32(data+at)!=0||GeoU32(data+at+44)!=s.model||
           GeoU32(data+at+48)!=s.havok||GeoU32(data+at+52)!=s.instance||
           GeoU32(data+at+56)!=s.mainSubmodel||GeoU32(data+at+60)!=s.disabledSubmodel)return false;
    }
    std::array<uint8_t,32> actual{};
    return hash(bytes,actual)&&actual==r.canonical;
}
inline bool MatchSourceStageGeometry(const SourceBreakableStage& s,const GeometryCatalog& geometry,
                                     std::span<const GeometryCatalogRecord>& output)noexcept{
    const auto& rows=geometry.Rows();
    if(rows.size()!=GeometryCatalogCount)return false;
    if(!s.model){
        if(s.firstGeometry||s.geometryCount||NonzeroSourceDigest(s.sourceModel))return false;
        output={};return true;
    }
    if(!NonzeroSourceDigest(s.sourceModel))return false;
    auto first=std::lower_bound(rows.begin(),rows.end(),s.model,
        [](const auto& r,uint32_t model){return r.model<model;});
    auto last=std::upper_bound(first,rows.end(),s.model,
        [](uint32_t model,const auto& r){return model<r.model;});
    if(first==last){
        if(s.firstGeometry||s.geometryCount)return false;
        output={};return true;
    }
    if(size_t(first-rows.begin())!=s.firstGeometry||size_t(last-first)!=s.geometryCount||
       !std::all_of(first,last,[&](const auto& r){return r.source==s.sourceModel;}))return false;
    output=std::span<const GeometryCatalogRecord>(rows).subspan(s.firstGeometry,s.geometryCount);
    return true;
}
// Parse checks structure and cross-catalog ownership; the archive must also
// authenticate the complete private catalog SHA before making it available.
class SourceBreakableStageCatalog {
    std::vector<SourceBreakableRecord> records_;
    std::vector<SourceBreakableStage> stages_;
public:
    bool Parse(std::span<const uint8_t> bytes,const GeometryCatalog& geometry){
        if(bytes.size()!=SourceBreakableCatalogBytes||std::memcmp(bytes.data(),"HSM3BST1",8)||
           GeoU32(bytes.data()+8)!=1||GeoU32(bytes.data()+12)!=SourceBreakableRecordCount||
           GeoU32(bytes.data()+16)!=SourceBreakableStageCount||GeoU32(bytes.data()+20)!=0||
           geometry.Rows().size()!=GeometryCatalogCount)return false;
        std::vector<SourceBreakableRecord> records;records.reserve(SourceBreakableRecordCount);
        std::vector<SourceBreakableStage> stages;stages.reserve(SourceBreakableStageCount);
        std::map<uint32_t,std::array<uint8_t,32>> models;
        size_t at=24,next=0;unsigned noModel=0,noHavok=0,meshless=0;
        for(size_t i=0;i<SourceBreakableRecordCount;++i,at+=SourceBreakableRecordBytes){
            const auto* p=bytes.data()+at;
            SourceBreakableRecord r{GeoU32(p),GeoU32(p+4),GeoU32(p+8),GeoU32(p+12),{},{}};
            std::copy_n(p+16,32,r.source.begin());std::copy_n(p+48,32,r.canonical.begin());
            if(!r.qd||(!records.empty()&&r.qd<=records.back().qd)||r.first!=next||
               !r.count||r.count>SourceBreakableStageCount-next||r.bytes<136||r.bytes>(4u<<20)||
               !NonzeroSourceDigest(r.source)||!NonzeroSourceDigest(r.canonical))return false;
            records.push_back(r);next+=r.count;
        }
        if(next!=SourceBreakableStageCount)return false;
        for(const auto& r:records){
            uint32_t previous=0;
            for(uint32_t j=0;j<r.count;++j,at+=SourceBreakableStageBytes){
                const auto* p=bytes.data()+at;
                SourceBreakableStage s{GeoU32(p),GeoU32(p+4),GeoU32(p+8),GeoU32(p+12),
                    GeoU32(p+16),GeoU32(p+20),GeoU32(p+24),GeoU32(p+28),{}};
                std::copy_n(p+32,32,s.sourceModel.begin());
                if(s.offset<64||s.offset%4||uint64_t(s.offset)+92+72>r.bytes||
                   (j&&uint64_t(previous)+92!=s.offset))return false;
                std::span<const GeometryCatalogRecord> rows;
                if(!MatchSourceStageGeometry(s,geometry,rows))return false;
                if(s.model){
                    const auto [it,inserted]=models.emplace(s.model,s.sourceModel);
                    if(!inserted&&it->second!=s.sourceModel)return false;
                    if(inserted&&rows.empty())++meshless;
                }else ++noModel;
                if(!s.havok)++noHavok;
                stages.push_back(s);previous=s.offset;
            }
        }
        if(at!=bytes.size()||models.size()!=1564||noModel!=54||noHavok!=88||meshless!=4)return false;
        records_.swap(records);stages_.swap(stages);return true;
    }
    const SourceBreakableRecord* Find(uint32_t qd)const noexcept{
        const auto it=std::lower_bound(records_.begin(),records_.end(),qd,
            [](const auto& r,uint32_t q){return r.qd<q;});
        return it!=records_.end()&&it->qd==qd?&*it:nullptr;
    }
    const auto& Records()const noexcept{return records_;}
    template<class Hash>
    bool Resolve(uint32_t qd,uint32_t ordinal,std::span<const uint8_t> canonical,
                 const GeometryCatalog& geometry,Hash&& hash,SourceBreakableStage& output,
                 std::span<const GeometryCatalogRecord>& meshes)const{
        const auto* r=Find(qd);
        if(!r||ordinal>=r->count)return false;
        const auto all=std::span<const SourceBreakableStage>(stages_).subspan(r->first,r->count);
        if(!MatchCanonicalBreakableRecord(*r,all,canonical,std::forward<Hash>(hash)))return false;
        std::span<const GeometryCatalogRecord> selected;
        if(!MatchSourceStageGeometry(all[ordinal],geometry,selected))return false;
        output=all[ordinal];meshes=selected;return true;
    }
};
}
