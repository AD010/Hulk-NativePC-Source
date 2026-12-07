#pragma once
#include "Sm3PhysicsCommandQueue.h"
#include <map>
#include <limits>

namespace hulkpc::sm3 {
// Local observation ledger, not an original Havok generation field.
// Caller must establish initially empty pools, then capture every applied
// relevant callback in consumer order, without gaps or manager resets.
// No current hook establishes that precondition. Never use this alone to
// authorize a draw, model pointer dereference or cross-thread lifetime.
struct PhysicsLifetimeObservation {
    uint32_t handle{},model{}; // model only for type 2 (record+38)
    uint64_t birth{},revision{};
    PhysicsObjectMatrix matrix{};
    bool operator==(const PhysicsLifetimeObservation&) const noexcept=default;
};
class PhysicsLifetimeLedger {
    std::map<uint32_t,PhysicsLifetimeObservation> live_;
    uint64_t last_{};
    bool valid_{};
    bool started_{};
public:
    PhysicsLifetimeLedger()=default;
    PhysicsLifetimeLedger(const PhysicsLifetimeLedger&)=delete;
    PhysicsLifetimeLedger& operator=(const PhysicsLifetimeLedger&)=delete;
    // Only once per ledger. No reset that can recycle observation IDs.
    bool BeginKnownEmpty() noexcept {
        if(started_)return false;
        started_=valid_=true;return true;
    }
    void Invalidate() noexcept {started_=true;valid_=false;live_.clear();}
    bool Valid()const noexcept{return valid_;}
    size_t LiveCount()const noexcept{return live_.size();}
    // Called after the original consumer actually succeeds, not on enqueue.
    // A missed/unknown callback or pool teardown invalidates the ledger.
    bool ObserveApplied(uint64_t sequence,std::span<const uint8_t> packet){
        PhysicsCommand c;
        if(!valid_||last_==std::numeric_limits<uint64_t>::max()||
           sequence!=last_+1||!DecodePhysicsCommandPacket(packet,c)){
            Invalidate();return false;
        }
        auto it=live_.find(c.handle);
        const bool type2=(c.handle&0xff00u)==0x200u;
        if(c.kind==PhysicsCommandKind::Create){
            if(it!=live_.end()){Invalidate();return false;}
            const uint32_t model=type2?c.recordWords[0]:0u;
            if(type2&&model<0x10000u){Invalidate();return false;}
            try{live_.emplace(c.handle,PhysicsLifetimeObservation{c.handle,model,sequence,sequence,c.matrix});}
            catch(...){Invalidate();return false;}
        }else{
            if(it==live_.end()){Invalidate();return false;}
            auto& w=it->second;
            if(c.kind==PhysicsCommandKind::Release){live_.erase(it);}
            else{
                if(c.kind==PhysicsCommandKind::Replace){
                    if(type2&&c.recordWords[0]<0x10000u){Invalidate();return false;}
                    // Replacement changes resource state, not pool allocation.
                    w.model=type2?c.recordWords[0]:0u;w.matrix=c.matrix;
                }else if(c.kind==PhysicsCommandKind::Matrix){w.matrix=c.matrix;}
                // Every mutation invalidates older snapshots, even opaque ones.
                w.revision=sequence;
            }
        }
        last_=sequence;return true;
    }
    bool Observe(uint32_t handle,PhysicsLifetimeObservation& out)const noexcept{
        if(!valid_)return false;
        const auto it=live_.find(handle);if(it==live_.end())return false;
        out=it->second;return true;
    }
    // Compare only observations from THIS ledger, inside the same externally
    // synchronized capture scope. Not an authorization token across ledgers.
    bool StillCurrent(const PhysicsLifetimeObservation& old)const noexcept{
        PhysicsLifetimeObservation now{};
        return Observe(old.handle,now)&&now==old;
    }
};
}
