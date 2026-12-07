#pragma once
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <map>
#include <span>
#include <vector>
#include <utility>
#include "Sm3PreparedBreakableAnimations.h"

namespace hulkpc::sm3 {
// Exact, private, audited generation. Canonical records are ordered by QD
// ID as in HSM3BST1; HQDPHY1 adds typed physical resource aliases only.
inline constexpr size_t PreparedPhysicsRecords=818, PreparedPhysicsStages=1709;
inline constexpr size_t PreparedPhysicsCanonicalBytes=505220,PreparedPhysicsBankBytes=511780;
inline constexpr std::array<uint8_t,32> PreparedPhysicsCanonicalDigest{
    0x9a,0x82,0xe6,0x69,0xa4,0x73,0x5b,0xc5,0xb7,0x69,0x6d,0x05,0xe5,0x92,0xc8,0xb8,
    0x88,0xb3,0xf8,0xb1,0xac,0x2e,0xbe,0xb8,0x0f,0x56,0x4b,0x7c,0x53,0xfa,0x80,0x15};
inline constexpr std::array<uint8_t,32> PreparedPhysicsDigest{
    0xb3,0x08,0x31,0xfd,0x4f,0x42,0x65,0x53,0xca,0x4a,0xd4,0x94,0x99,0x49,0x6d,0x26,
    0x13,0xdd,0x8a,0xd8,0x07,0x6c,0x94,0x8b,0xc4,0x1f,0x33,0x6d,0xe4,0xe2,0x8f,0xed};
inline uint32_t PhysicsBankWord(const uint8_t* p) noexcept {
    return uint32_t(p[0])|uint32_t(p[1])<<8|uint32_t(p[2])<<16|uint32_t(p[3])<<24;
}
inline void PhysicsBankPut(std::span<uint8_t> b,size_t at,uint32_t v) noexcept {
    for(unsigned i=0;i<4;++i)b[at+i]=uint8_t(v>>(8*i));
}
struct PreparedPhysicsStage {
    uint32_t offset{},sourceModel{},sourceHavok{},targetHavok{};
    bool operator==(const PreparedPhysicsStage&)const noexcept=default;
};
struct PreparedPhysicsRoot {
    uint32_t sourceSkeleton{},targetSkeleton{},sourceMopp{},targetMopp{};
    bool operator==(const PreparedPhysicsRoot&)const noexcept=default;
};
class PreparedBreakablePhysicsBank {
    struct Entry {uint32_t qd;size_t original,prepared,bytes,first,count;PreparedPhysicsRoot root;};
    std::vector<uint8_t> canonical_,prepared_;
    std::vector<Entry> entries_;
    std::vector<PreparedPhysicsStage> stages_;
    const Entry* Lookup(uint32_t qd)const noexcept {
        auto i=std::lower_bound(entries_.begin(),entries_.end(),qd,[](const Entry& e,uint32_t k){return e.qd<k;});
        return i!=entries_.end()&&i->qd==qd?&*i:nullptr;
    }
public:
    // Hash must be a trusted SHA-256 implementation. Verify both full banks
    // before using any offsets. Parse transactionally: a failed reload leaves
    // the previous authenticated generation untouched.
    template<class Hash>
    bool Load(std::span<const uint8_t> canonical,std::span<const uint8_t> prepared,Hash&& hash){
        if(canonical.size()!=PreparedPhysicsCanonicalBytes||prepared.size()!=PreparedPhysicsBankBytes||
           std::memcmp(prepared.data(),"HQDPHY1\0",8)||PhysicsBankWord(prepared.data()+8)!=1||
           PhysicsBankWord(prepared.data()+12)!=PreparedPhysicsRecords)return false;
        std::array<uint8_t,32> digest{};
        if(!hash(canonical,digest)||digest!=PreparedPhysicsCanonicalDigest||
           !hash(prepared,digest)||digest!=PreparedPhysicsDigest)return false;
        PreparedBreakablePhysicsBank next;
        next.entries_.reserve(PreparedPhysicsRecords);next.stages_.reserve(PreparedPhysicsStages);
        // A given original ID must always map to the same target, and two
        // distinct originals must never acquire the same target in one group.
        // These are independent namespaces, not one universal ID dictionary.
        std::array<std::map<uint32_t,uint32_t>,3> forward,reverse;
        std::array<size_t,3> references{},remaps{};
        size_t c=0,p=16;uint32_t last=0;
        for(size_t i=0;i<PreparedPhysicsRecords;++i){
            if(prepared.size()-p<8)return false;
            const uint32_t id=PhysicsBankWord(prepared.data()+p),n=PhysicsBankWord(prepared.data()+p+4);p+=8;
            if(!id||id<=last||n<136||n>canonical.size()-c||n>prepared.size()-p)return false;
            const auto a=canonical.subspan(c,n),b=prepared.subspan(p,n);
            if(PhysicsBankWord(a.data())!=72||PhysicsBankWord(a.data()+4)!=72)return false;
            const uint32_t extent=PhysicsBankWord(a.data()+8),table=PhysicsBankWord(a.data()+24);
            const uint32_t first=PhysicsBankWord(a.data()+72+56);
            if(extent>n-72||table>extent||first<64||first%4||first>table)return false;
            const uint32_t count=PhysicsBankWord(a.data()+72+first-4);
            if(!count||count>(table-first)/92||count>PreparedPhysicsStages-next.stages_.size())return false;
            std::vector<uint8_t> restored(b.begin(),b.end());
            auto field=[&](size_t pos,unsigned group,uint32_t& source,uint32_t& target){
                if(pos>n-4)return false;
                source=PhysicsBankWord(a.data()+pos);target=PhysicsBankWord(b.data()+pos);
                if(bool(source)!=bool(target))return false;
                if(!source)return true;
                auto [f,fi]=forward[group].emplace(source,target);auto [r,ri]=reverse[group].emplace(target,source);
                if((!fi&&f->second!=target)||(!ri&&r->second!=source))return false;
                ++references[group];remaps[group]+=source!=target;
                PhysicsBankPut(restored,pos,source);return true;
            };
            PreparedPhysicsRoot root{};
            if(!field(72+44,0,root.sourceSkeleton,root.targetSkeleton)||
               !field(72+48,1,root.sourceMopp,root.targetMopp))return false;
            const size_t firstStage=next.stages_.size();
            for(uint32_t j=0;j<count;++j){
                const uint32_t off=first+92*j;
                if(PhysicsBankWord(a.data()+72+off)!=0)return false;
                PreparedPhysicsStage stage{off,PhysicsBankWord(a.data()+72+off+44),0,0};
                if(!field(72+off+48,2,stage.sourceHavok,stage.targetHavok))return false;
                next.stages_.push_back(stage);
            }
            if(!std::equal(restored.begin(),restored.end(),a.begin(),a.end()))return false;
            next.entries_.push_back({id,c,p,n,firstStage,count,root});c+=n;p+=n;last=id;
        }
        if(c!=canonical.size()||p!=prepared.size()||next.stages_.size()!=PreparedPhysicsStages||
           references!=std::array<size_t,3>{13,1,1621}||remaps!=std::array<size_t,3>{6,0,312})return false;
        next.canonical_.assign(canonical.begin(),canonical.end());next.prepared_.assign(prepared.begin(),prepared.end());
        *this=std::move(next);return true;
    }
    size_t Size()const noexcept{return entries_.size();}
    std::span<const uint8_t> Canonical(uint32_t qd)const noexcept {
        const auto* e=Lookup(qd);return e?std::span<const uint8_t>(canonical_).subspan(e->original,e->bytes):std::span<const uint8_t>{};
    }
    std::span<const uint8_t> Physical(uint32_t qd)const noexcept {
        const auto* e=Lookup(qd);return e?std::span<const uint8_t>(prepared_).subspan(e->prepared,e->bytes):std::span<const uint8_t>{};
    }
    std::span<const PreparedPhysicsStage> Stages(uint32_t qd)const noexcept {
        const auto* e=Lookup(qd);return e?std::span<const PreparedPhysicsStage>(stages_).subspan(e->first,e->count):std::span<const PreparedPhysicsStage>{};
    }
    bool Root(uint32_t qd,PreparedPhysicsRoot& output)const noexcept {
        const auto* e=Lookup(qd);if(!e)return false;output=e->root;return true;
    }
    // Model authority must prove the precise original source model and the
    // corresponding actual native model payload (including source digest).
    // A same-ID model is NOT automatically accepted. Every non-null stage
    // needs that proof, even stages not currently rendered. This method
    // only composes bytes; it does not publish an archive or mutate a game.
    template<class ModelAuthority>
    bool Compose(uint32_t qd,ModelAuthority&& authorize,std::vector<uint8_t>& output)const {
        auto physical=Physical(qd);auto stages=Stages(qd);if(physical.empty()||stages.empty())return false;
        std::vector<uint8_t> result(physical.begin(),physical.end());
        std::map<uint32_t,uint32_t> forward,reverse;
        for(size_t i=0;i<stages.size();++i){
            const auto& s=stages[i];if(!s.sourceModel)continue;
            uint32_t native=0;if(!authorize(qd,uint32_t(i),s.sourceModel,native)||!native)return false;
            auto [f,fi]=forward.emplace(s.sourceModel,native);auto [r,ri]=reverse.emplace(native,s.sourceModel);
            if((!fi&&f->second!=native)||(!ri&&r->second!=s.sourceModel))return false;
            PhysicsBankPut(result,72+size_t(s.offset)+44,native);
        }
        output.swap(result);return true;
    }
    // Full model, physical and animation composition. The resource provider
    // must return the exact native animation bytes, not just resolve an ID.
    // The legacy Compose remains useful for physical-only offline proofs.
    template<class ModelAuthority,class AnimationProvider,class Hash>
    bool ComposeWithAnimations(uint32_t qd,ModelAuthority&& authorize,
        AnimationProvider&& animations,Hash&& hash,std::vector<uint8_t>& output)const {
        std::vector<uint8_t> result;
        if(!Compose(qd,std::forward<ModelAuthority>(authorize),result)||
           !ApplyPreparedBreakableAnimations(qd,Canonical(qd),result,
               std::forward<AnimationProvider>(animations),std::forward<Hash>(hash)))return false;
        output.swap(result);return true;
    }
};
}
