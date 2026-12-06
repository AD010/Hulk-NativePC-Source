#pragma once
#include "Sm3PcBreakableStageWitness.h"
#include "Sm3SourceBreakableFooters.h"

namespace hulkpc::sm3 {
// 005b3706: first counted u32 array following the two footer scalar
// fields is loaded at ERModel+218h (call 005b3940 -> 005de286).
// The original lookup 005b2a62 returns the first matching ordinal or -1.
// Never interpret a source group ID as this ordinal.
inline bool DecodeBreakableSubmodelIds(std::span<const uint8_t> footer,
                                      std::vector<uint32_t>& output){
    if(footer.size()<116)return false;
    const auto floats=GeoU32(footer.data()+52);
    if(floats>1024||uint64_t(68)+uint64_t(floats)*4>footer.size())return false;
    const size_t at=64+size_t(floats)*4;
    if(GeoU32(footer.data()+at-4)!=0)return false; // unsupported pointer graph
    const auto count=GeoU32(footer.data()+at);
    if(count>10000||uint64_t(at)+4+uint64_t(count)*4+4>footer.size())return false;
    std::vector<uint32_t> ids;ids.reserve(count);
    for(uint32_t i=0;i<count;++i)ids.push_back(GeoU32(footer.data()+at+4+size_t(i)*4));
    output=std::move(ids);return true;
}
inline int32_t FindBreakableSubmodel(std::span<const uint32_t> ids,uint32_t key)noexcept{
    const auto it=std::find(ids.begin(),ids.end(),key);
    return it==ids.end()?-1:static_cast<int32_t>(it-ids.begin());
}
struct PcBreakableModelGroups {
    uint32_t model{},key{},encoded{},count{},capacity{},data{},groups{};
    std::vector<uint32_t> ids;
    bool operator==(const PcBreakableModelGroups&)const=default;
};
// The original model manager publishes owner +8 and resource key +0c;
// ERModel's primary vtable is 007fd078. Read only while the caller retains
// the model and its arrays. Double snapshots alone cannot prove lifetime.
template<class Read>
bool ReadPcBreakableModelGroups(Read& read,uint32_t model,PcBreakableModelGroups& output){
    PcBreakableModelGroups v{};v.model=model;
    uint32_t vt=0,manager=0;
    if(!ReadPcBreakableWord(read,model,0,vt)||vt!=0x007fd078||
       !ReadPcBreakableWord(read,model,8,manager)||manager!=0x00877860||
       !ReadPcBreakableWord(read,model,12,v.key)||!v.key||
       !ReadPcBreakableWord(read,model,0x204,v.groups)||v.groups>10000||
       !ReadPcBreakableWord(read,model,0x218,v.encoded)||
       !ReadPcBreakableWord(read,model,0x21c,v.count)||
       !ReadPcBreakableWord(read,model,0x220,v.capacity)||v.count>v.capacity||v.capacity>10000||
       (v.count&&v.count!=v.groups))return false;
    if(v.count){
        if(v.encoded&1u)v.data=v.encoded&~1u;
        else if(!ReadPcBreakableWord(read,v.encoded,0,v.data))return false;
        if(!v.data||v.data%4||uint64_t(v.data)+uint64_t(v.count)*4>uint64_t(UINT32_MAX)+1)return false;
        std::vector<uint8_t> bytes(size_t(v.count)*4);
        if(!read(v.data,std::span<uint8_t>(bytes)))return false;
        v.ids.reserve(v.count);
        for(uint32_t i=0;i<v.count;++i)v.ids.push_back(GeoU32(bytes.data()+size_t(i)*4));
    }
    output=std::move(v);return true;
}
struct SourceBreakableSubmodels {
    uint32_t model{},groupCount{};
    int32_t main{-1},disabled{-1};
};
// Source footer must already be authenticated against the active source
// stage. A missing main hash is a valid original -1 result; it does not
// authorize a substitute. Disabled hash zero is skipped by 00426e27.
// Returned ordinals are lookup results only, not evidence of a live Draw.
template<class Read>
bool ResolvePcBreakableSubmodels(Read&& read,uint32_t nativeModel,const SourceBreakableStage& stage,
    std::span<const uint8_t> footer,std::span<const GeometryCatalogRecord> meshes,
    SourceBreakableSubmodels& output){
    std::vector<uint32_t> ids;
    PcBreakableModelGroups a{},b{};
    if(!stage.model||meshes.size()!=stage.geometryCount||!DecodeBreakableSubmodelIds(footer,ids)||
       !ReadPcBreakableModelGroups(read,nativeModel,a)||a.key!=stage.model||a.ids!=ids||
       !std::all_of(meshes.begin(),meshes.end(),[&](const auto& m){
           return m.model==stage.model&&m.source==stage.sourceModel&&m.group<a.groups;
       })||!ReadPcBreakableModelGroups(read,nativeModel,b)||a!=b)return false;
    output={stage.model,a.groups,FindBreakableSubmodel(ids,stage.mainSubmodel),
            stage.disabledSubmodel?FindBreakableSubmodel(ids,stage.disabledSubmodel):-1};
    return true;
}
}
