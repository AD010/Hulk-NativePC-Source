#pragma once
#include "Sm3PreparedBreakablePhysics.h"
#include <set>

namespace hulkpc::sm3 {
enum class PreparedPhysicsKind:uint32_t {Skeleton=0,Mopp=1,Havok=2};
inline constexpr size_t PreparedPhysicsResourceCount=2719,PreparedPhysicsResourceBytes=24+84*PreparedPhysicsResourceCount;
inline constexpr std::array<uint8_t,32> PreparedPhysicsResourceDigest{
    0xcc,0x56,0x04,0x81,0x6b,0xfe,0xe0,0x10,0x7c,0x08,0x1d,0x85,0x58,0x3e,0x73,0xdb,
    0x93,0x60,0xd9,0x79,0x28,0xf6,0x21,0x5a,0x5c,0x50,0x72,0x43,0x5a,0x21,0xb8,0x30};
struct PreparedPhysicsResource {
    PreparedPhysicsKind kind{};
    uint32_t source{},target{},sourceBytes{},targetBytes{};
    std::array<uint8_t,32> sourceDigest{},targetDigest{};
    auto Key()const noexcept{return std::pair{kind,source};}
};
class PreparedPhysicsResourceCatalog {
    std::vector<PreparedPhysicsResource> rows_;
public:
    template<class Hash>
    bool Load(std::span<const uint8_t> bytes,Hash&& hash){
        if(bytes.size()!=PreparedPhysicsResourceBytes||std::memcmp(bytes.data(),"HPHYRES1",8)||
           PhysicsBankWord(bytes.data()+8)!=1||PhysicsBankWord(bytes.data()+12)!=PreparedPhysicsResourceCount||
           PhysicsBankWord(bytes.data()+16)!=84||PhysicsBankWord(bytes.data()+20))return false;
        std::array<uint8_t,32> digest{};if(!hash(bytes,digest)||digest!=PreparedPhysicsResourceDigest)return false;
        std::vector<PreparedPhysicsResource> next;next.reserve(PreparedPhysicsResourceCount);
        std::array<std::set<uint32_t>,3> targets;std::array<size_t,3> count{},aliases{};
        for(size_t at=24;at<bytes.size();at+=84){
            const auto* p=bytes.data()+at;const auto group=PhysicsBankWord(p);
            if(group>=targets.size())return false;
            PreparedPhysicsResource row{static_cast<PreparedPhysicsKind>(group),PhysicsBankWord(p+4),PhysicsBankWord(p+8),PhysicsBankWord(p+12),PhysicsBankWord(p+16),{}, {}};
            std::copy_n(p+20,32,row.sourceDigest.begin());std::copy_n(p+52,32,row.targetDigest.begin());
            if(!row.source||!row.target||!row.sourceBytes||!row.targetBytes||
               (!next.empty()&&row.Key()<=next.back().Key())||!targets[group].insert(row.target).second||
               std::all_of(row.sourceDigest.begin(),row.sourceDigest.end(),[](uint8_t v){return v==0;})||
               std::all_of(row.targetDigest.begin(),row.targetDigest.end(),[](uint8_t v){return v==0;}))return false;
            ++count[group];aliases[group]+=row.source!=row.target;next.push_back(row);
        }
        if(count!=std::array<size_t,3>{119,1018,1582}||aliases!=std::array<size_t,3>{71,120,321})return false;
        rows_.swap(next);return true;
    }
    const auto& Rows()const noexcept{return rows_;}
    const PreparedPhysicsResource* Find(PreparedPhysicsKind kind,uint32_t source)const noexcept{
        auto key=std::pair{kind,source};auto i=std::lower_bound(rows_.begin(),rows_.end(),key,[](const auto& r,const auto& k){return r.Key()<k;});
        return i!=rows_.end()&&i->Key()==key?&*i:nullptr;
    }
    template<class Hash>
    bool VerifyTarget(PreparedPhysicsKind kind,uint32_t source,uint32_t target,std::span<const uint8_t> bytes,Hash&& hash)const{
        const auto* row=Find(kind,source);std::array<uint8_t,32> digest{};
        return row&&row->target==target&&bytes.size()==row->targetBytes&&hash(bytes,digest)&&digest==row->targetDigest;
    }
    template<class Hash>
    bool VerifySource(PreparedPhysicsKind kind,uint32_t source,std::span<const uint8_t> bytes,Hash&& hash)const{
        const auto* row=Find(kind,source);std::array<uint8_t,32> digest{};
        return row&&bytes.size()==row->sourceBytes&&hash(bytes,digest)&&digest==row->sourceDigest;
    }
    // Provider returns the precise serialized native resource for this kind
    // and target ID. For live use it must be a retained copy from the actual
    // loader; an arbitrary archive lookup is only offline evidence. This
    // authenticates physical bytes, NOT runtime Havok instances or rig/mesh
    // compatibility. The higher-level caller must still prove those.
    template<class Provider,class Hash>
    bool VerifyReferences(const PreparedBreakablePhysicsBank& bank,uint32_t qd,Provider&& provider,Hash&& hash)const{
        PreparedPhysicsRoot root{};auto stages=bank.Stages(qd);
        if(stages.empty()||!bank.Root(qd,root))return false;
        std::set<std::pair<PreparedPhysicsKind,uint32_t>> verified;
        auto match=[&](PreparedPhysicsKind kind,uint32_t source,uint32_t target){
            if(!source||!target)return !source&&!target;
            const auto* row=Find(kind,source);if(!row||row->target!=target)return false;
            if(verified.contains({kind,source}))return true;
            const auto bytes=provider(kind,target);
            if(!VerifyTarget(kind,source,target,bytes,hash))return false;
            verified.emplace(kind,source);return true;
        };
        if(!match(PreparedPhysicsKind::Skeleton,root.sourceSkeleton,root.targetSkeleton)||
           !match(PreparedPhysicsKind::Mopp,root.sourceMopp,root.targetMopp))return false;
        for(const auto& s:stages)if(!match(PreparedPhysicsKind::Havok,s.sourceHavok,s.targetHavok))return false;
        return true;
    }
};
}
