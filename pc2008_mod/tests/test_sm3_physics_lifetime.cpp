#include "Sm3PhysicsLifetime.h"
#include <cassert>
#include <iostream>
using namespace hulkpc::sm3;
static std::vector<uint8_t> packet(uint32_t cb,uint32_t size,uint32_t handle,uint32_t model=0x123400u){
    std::vector<uint8_t> p(size);
    auto put=[&](size_t at,uint32_t value){for(unsigned i=0;i<4;++i)p[at+i]=uint8_t(value>>(8*i));};
    put(0,cb);put(4,size);put(8,handle);
    if((handle&0xff00u)==0x200u&&size==0x54)put(12,model);
    return p;
}
int main(){
    constexpr uint32_t a=0x00010200,b=0x00010300;
    unsigned cycles=0,rejected=0;
    for(unsigned i=0;i<1024;++i){
        PhysicsLifetimeLedger l;assert(l.BeginKnownEmpty());assert(!l.BeginKnownEmpty());
        const auto create=packet(0x58774e,0x54,a),release=packet(0x586f0d,12,a);
        assert(l.ObserveApplied(1,create));PhysicsLifetimeObservation first{},now{};
        assert(l.Observe(a,first)&&first.birth==1&&first.model==0x123400u);
        assert(l.ObserveApplied(2,packet(0x58908f,0x4c,a))&&!l.StillCurrent(first));
        assert(l.Observe(a,now)&&now.birth==1&&now.revision==2);
        assert(l.ObserveApplied(3,packet(0x589059,0x54,a,0x456700u))&&!l.StillCurrent(now));
        assert(l.Observe(a,now)&&now.model==0x456700u&&now.birth==1);
        assert(l.ObserveApplied(4,release)&&!l.StillCurrent(now));
        assert(l.ObserveApplied(5,create)&&l.Observe(a,now)&&now.birth==5&&!l.StillCurrent(first));
        assert(l.ObserveApplied(6,packet(0x5890c5,0xd0,b))&&l.LiveCount()==2);
        assert(l.Observe(b,now)&&now.model==0&&now.birth==6);
        uint64_t seq=7;
        for(auto [cb,n]:{std::pair{0x586fadu,0x10u},{0x58ba36u,0x18u},{0x58ba7cu,0x10u},{0x58b9d0u,0xd0u},{0x58ba03u,0x4cu}}){
            const auto previous=now;
            assert(l.ObserveApplied(seq,packet(cb,n,b))&&!l.StillCurrent(previous));
            assert(l.Observe(b,now)&&now.revision==seq&&now.birth==6&&now.model==0);++seq;
        }
        assert(l.ObserveApplied(seq,packet(0x589215,12,b))&&l.LiveCount()==1&&!l.StillCurrent(now));
        l.Invalidate();assert(!l.Valid()&&!l.BeginKnownEmpty()&&!l.StillCurrent(first)&&l.LiveCount()==0);++cycles;
    }
    for(unsigned i=0;i<8;++i){
        PhysicsLifetimeLedger l;assert(l.BeginKnownEmpty());
        assert(l.ObserveApplied(1,packet(0x58774e,0x54,a)));
        PhysicsLifetimeObservation old{};assert(l.Observe(a,old));
        auto p=packet(0x58908f,0x4c,a);uint64_t seq=2;
        switch(i){
        case 0:seq=3;break;
        case 1:seq=1;break;
        case 2:p=packet(0x58774e,0x54,a);break;
        case 3:p=packet(0x586f0d,12,b);break;
        case 4:p=packet(0x58908f,0x4c,0x00020200);break;
        case 5:p=packet(0x589059,0x54,a,0);break;
        case 6:p[0]=0;break;
        case 7:p.pop_back();break;
        }
        assert(!l.ObserveApplied(seq,p)&&!l.Valid()&&!l.StillCurrent(old)&&l.LiveCount()==0&&!l.BeginKnownEmpty());
        assert(!l.ObserveApplied(2,packet(0x58908f,0x4c,a)));++rejected;
    }
    std::cout<<"lifecycle cycles="<<cycles<<" invalidated streams="<<rejected<<'\n';
}
