#pragma once
#include "Sm3AliasOwnerCrosswalk.h"
#include "Sm3OriginalFactoryWitness.h"
#include "Sm3OriginalTechniqueCatalog.h"
#include <map>
#include <iterator>
#include <set>

namespace hulkpc::sm3 {
// Original 00583C94 publishes manager/key at 00583DC3/00583DCB.
// These fields are necessary; the original 005FCC80 tree lookup must also
// find the exact same object at node+18. The snapshots below do not acquire
// the native manager lock; this is capture-only, not an ownership lease.
struct ModelTreeNode {
    uint32_t address{},left{},right{},key{},value{};
    bool operator==(const ModelTreeNode&)const noexcept=default;
};
inline constexpr size_t ModelTreeMaxDepth=128;
struct ModelTreePath {
    std::array<ModelTreeNode,ModelTreeMaxDepth> nodes{};
    size_t depth{};
    bool operator==(const ModelTreePath&)const noexcept=default;
};
// Manager+1c is the original tree object; its +4 field is the root.
// The original lookup compares unsigned keys and selects child +0/+4.
// Bound malformed trees, reject cycles, and verify exact value identity.
template<class Read>
bool ReadModelTreePath(Read& read,uint32_t model,uint32_t id,ModelTreePath& output){
    if(!id||model<0x10000u)return false;
    ModelTreePath path{};uint32_t node=0;
    if(!OriginalReadWord(read,0x00877860u,0x20,node))return false;
    uint64_t low=0,high=uint64_t(1)<<32;
    while(node){
        if((node&3u)||path.depth>=ModelTreeMaxDepth)return false;
        ModelTreeNode r{node};
        if(!OriginalReadWord(read,node,0,r.left)||!OriginalReadWord(read,node,4,r.right)||
           !OriginalReadWord(read,node,0x14,r.key)||!OriginalReadWord(read,node,0x18,r.value)||
           uint64_t(r.key)<low||uint64_t(r.key)>=high)return false;
        path.nodes[path.depth++]=r;
        if(r.key==id){if(r.value!=model)return false;output=path;return true;}
        if(r.key<id){low=uint64_t(r.key)+1;node=r.right;}
        else{high=r.key;node=r.left;}
    }
    return false;
}
template<class Read>
bool ModelPublicationMatches(Read& read,uint32_t model,uint32_t id){
    auto fields=[&]{uint32_t vt=0,manager=0,key=0;
        return id&&OriginalReadWord(read,model,0,vt)&&vt==0x007fd078u&&
            OriginalReadWord(read,model,8,manager)&&manager==0x00877860u&&
            OriginalReadWord(read,model,12,key)&&key==id;};
    ModelTreePath first{},second{};
    return fields()&&ReadModelTreePath(read,model,id,first)&&
        ReadModelTreePath(read,model,id,second)&&first==second&&fields();
}
// External caller serializes every operation with the same mutex used by
// reload/cleanup invalidation. Never invoke this across a native draw or
// retain game pointers outside that guard. Stores only authenticated bytes.
struct OriginalTechniqueObservation {
    AliasOwnerMesh source{};
    uint32_t pcEffect{},pcOrdinal{},nameCrc{},sourceOrdinal{0xffffffffu};
    bool operator==(const OriginalTechniqueObservation&)const noexcept=default;
};
// Nonblocking acquisition: no native call runs with only a guessed owner.
// Release even if the bounded observation throws. Never enclose D3D9 calls.
template<class TryLock,class Unlock,class Inspect>
bool WithModelManagerSnapshot(TryLock&& tryLock,Unlock&& unlock,Inspect&& inspect){
    if(!tryLock())return false;
    struct Guard {decltype(unlock)& release;~Guard(){release();}} guard{unlock};
    return inspect();
}
class OriginalModelLifetime {
    struct Entry {
        std::vector<uint8_t> record;
        std::vector<OriginalModelMeshOwner> rows;
        std::vector<uint8_t> reported;
    };
    struct Link {uint32_t model;size_t ordinal;};
    std::map<uint32_t,Entry> entries_;
    std::multimap<uint32_t,Link> mesh_;
    size_t bytes_{};
public:
    static constexpr size_t MaxBytes=64u<<20,MaxMeshes=20000,MaxModels=4096,MaxRecord=1u<<20;
    size_t Bytes()const noexcept{return bytes_;}
    size_t Models()const noexcept{return entries_.size();}
    size_t Meshes()const noexcept{return mesh_.size();}
    void Forget(uint32_t model) noexcept {
        const auto p=entries_.find(model);
        if(p==entries_.end())return;
        for(const auto& row:p->second.rows){
            auto range=mesh_.equal_range(row.mesh);
            for(auto it=range.first;it!=range.second;){
                if(it->second.model==model)it=mesh_.erase(it);else ++it;
            }
        }
        bytes_-=p->second.record.size();entries_.erase(p);
    }
    void Clear()noexcept{mesh_.clear();entries_.clear();bytes_=0;}
    template<class Digest>
    bool Register(const AliasOwnerCrosswalk& bank,std::span<const uint8_t> record,
        std::span<const OriginalModelMeshOwner> rows,Digest&& digest){
        if(rows.empty())return false;
        const uint32_t model=rows.front().model,id=rows.front().modelId;
        // A new load at the same address must supersede the previous proof,
        // including if it fails authentication or exhausts a bound.
        Forget(model);
        const auto* expected=bank.Model(id);
        if(!expected||model<0x10000u||rows.size()!=expected->count||record.empty()||
           record.size()>MaxRecord||record.size()>MaxBytes-bytes_||
           rows.size()>MaxMeshes-mesh_.size()||entries_.size()>=MaxModels)return false;
        std::array<uint8_t,32> hash{};
        if(!digest(record,hash)||hash!=expected->nativeDigest)return false;
        std::set<std::tuple<uint32_t,uint32_t>> seen;
        for(const auto& row:rows)
            if(row.model!=model||row.modelId!=id||!bank.Find(row,row.materialObject)||
               !seen.emplace(row.group,row.meshOrdinal).second)return false;
        Entry value;value.record.assign(record.begin(),record.end());
        value.rows.assign(rows.begin(),rows.end());value.reported.resize(rows.size());
        auto result=entries_.emplace(model,std::move(value));
        if(!result.second)return false;
        bytes_+=record.size();
        try{
            for(size_t j=0;j<rows.size();++j)mesh_.emplace(rows[j].mesh,Link{model,j});
        }catch(...){Forget(model);throw;}
        return true;
    }
    // Capture-only: one successful observation per mesh per load. Ambiguous
    // shared mesh pointers are rejected even if their material pointers differ.
    // Return a value copy, never an address into the registry or a game object.
    template<class Read,class Digest,class FactoryCheck>
    bool Observe(const AliasOwnerCrosswalk& bank,Read& read,Digest&& digest,FactoryCheck&& factory,
        uint32_t mesh,uint32_t item,uint32_t shader,uint32_t triangles,uint32_t vertices,AliasOwnerMesh& output){
        const auto range=mesh_.equal_range(mesh);
        if(range.first==range.second||std::next(range.first)!=range.second)return false;
        const auto link=range.first->second;
        auto p=entries_.find(link.model);
        if(p==entries_.end()||link.ordinal>=p->second.rows.size()||(p->second.reported[link.ordinal]&1u))return false;
        auto& e=p->second;const auto& row=e.rows[link.ordinal];
        if(row.mesh!=mesh||row.triangles!=triangles||row.vertices!=vertices||
           !ModelPublicationMatches(read,row.model,row.modelId))return false;
        const auto* source=bank.Resolve(read,digest,factory,row,item,shader,e.record);
        if(!source||!ModelPublicationMatches(read,row.model,row.modelId))return false;
        output=*source;e.reported[link.ordinal]|=1;return true;
    }
    // Caller holds the registry mutex and native manager critical section.
    // Return only value identities. A matching label is not render proof.
    template<class Read,class Digest>
    bool ObserveTechnique(const AliasOwnerCrosswalk& bank,const OriginalTechniqueCatalog& techniques,
        Read& read,Digest&& digest,uint32_t mesh,uint32_t item,uint32_t shader,uint32_t triangles,
        uint32_t vertices,OriginalTechniqueObservation& output){
        const auto range=mesh_.equal_range(mesh);
        if(range.first==range.second||std::next(range.first)!=range.second)return false;
        const auto link=range.first->second;
        auto p=entries_.find(link.model);
        if(p==entries_.end()||link.ordinal>=p->second.rows.size())return false;
        auto& e=p->second;const auto& row=e.rows[link.ordinal];
        uint32_t refs=0;
        auto published=[&]{return ModelPublicationMatches(read,row.model,row.modelId)&&
            OriginalReadWord(read,row.model,0x10,refs)&&refs&&refs<0x80000000u;};
        if(row.mesh!=mesh||row.triangles!=triangles||row.vertices!=vertices||!published())return false;
        const auto* identity=bank.Find(row,item);if(!identity)return false;
        const auto* native=techniques.NativeClass(identity->pcClass);
        if(!native||native->rows.size()!=3)return false;
        OriginalFactoryWitness before{},after{};OriginalTechniqueSnapshot a{},b{};
        if(!ReadOriginalFactoryWitness(read,item,shader,identity->pcClass,before)||
           !ReadOriginalTechnique(read,*native,before.effect,a)||a.ordinal>=3)return false;
        const uint8_t bit=static_cast<uint8_t>(2u<<a.ordinal);
        if(e.reported[link.ordinal]&bit)return false;
        const auto* source=bank.Resolve(read,digest,[](auto& r,uint32_t i,uint32_t s,uint32_t cls){
            OriginalFactoryWitness w{};return ReadOriginalFactoryWitness(r,i,s,cls,w);},row,item,shader,e.record);
        if(!source||!ReadOriginalFactoryWitness(read,item,shader,source->pcClass,after)||before!=after||
           !ReadOriginalTechnique(read,*native,after.effect,b)||a!=b||!published())return false;
        OriginalTechniqueObservation result{*source,a.id,a.ordinal,a.nameCrc,0xffffffffu};
        techniques.SameLabel(a.id,a.ordinal,source->effect,result.sourceOrdinal);
        output=result;e.reported[link.ordinal]|=bit;return true;
    }
};
// Original aligned block [005B33F0,005B33F8) contains the last three
// bytes of the secondary vtable store, then CALL 005B3317. Only change
// the rel32 displacement, leave the preceding instruction byte-exact.
inline constexpr uint32_t ModelCleanupBlock=0x005b33f0u,ModelCleanupCall=0x005b33f3u;
inline constexpr std::array<uint8_t,8> ModelCleanupOriginal{{0xd0,0x7f,0x00,0xe8,0x1f,0xff,0xff,0xff}};
inline bool ModelCleanupPatch(uint32_t target,std::array<uint8_t,8>& output)noexcept{
    if(target<0x10000u)return false;
    auto result=ModelCleanupOriginal;
    // x86 rel32 addition wraps in the 32-bit address space.
    const uint32_t delta=target-(ModelCleanupCall+5u);
    for(unsigned j=0;j<4;++j)result[4+j]=static_cast<uint8_t>(delta>>(j*8));
    output=result;return true;
}
}
