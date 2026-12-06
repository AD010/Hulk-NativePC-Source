#pragma once
#include "Sm3PhysicsObjectTransform.h"
#include <bitset>
#include <cstddef>
#include <limits>

namespace hulkpc::sm3 {
struct PhysicsHandleWitness {
    uint32_t handle{},front{},manager{},pool{},record{},stride{},capacity{},matrixOffset{};
    PhysicsObjectMatrix matrix{};
    bool operator==(const PhysicsHandleWitness&)const noexcept=default;
};
// 58cceb packs manager/type/index; 58cd78 returns the index to the
// frontend free list. 586da8/586dfe/586e30 maintain the backend list.
// Read only inside a caller-proven synchronized engine observation. Neither
// list has a generation counter; this is NOT a transferable lifetime token.
// Never invoke from an arbitrary draw or dereference the result later.
template<class Reader>
bool ReadPhysicsHandleWitness(Reader&& read,uint32_t handle,PhysicsHandleWitness& out){
    const unsigned managerId=handle&255u,type=(handle>>8)&255u,index=handle>>16;
    if(managerId>=10||(type!=2&&type!=3)||index==0xffffu)return false;
    auto at=[&](uint32_t base,uint64_t off,void* dst,size_t n){
        return base>=0x10000u&&off<=0xffffffffu-base&&n&&n-1<=0xffffffffu-base-off&&
               read(base+static_cast<uint32_t>(off),dst,n);
    };
    auto capture=[&](PhysicsHandleWitness& w){
        w.handle=handle;
        uint32_t id=0,config=0,configured=0,frontList=0,active=0,backHead=0;
        uint16_t cap=0,head=0;uint8_t mode=0,frontMode=0;
        if(!at(0x8777ccu,4u*managerId,&w.manager,4)||!at(0x8777f8u,4u*managerId,&w.front,4)||
           !at(w.manager,0x7b8,&config,4)||config!=w.front||!at(w.front,4,&id,4)||id!=managerId||
           !at(w.front,0x34+4u*type,&configured,4)||!at(w.front,0x10+2u*type,&cap,2)||
           !cap||configured!=cap||index>=cap||!at(w.front,0x18+4u*type,&frontList,4)||
           !at(w.front,0x28+2u*type,&head,2)||!at(w.front,0x4c+4u*type,&active,4)||active>=cap||
           !at(w.manager,0xad0,&mode,1)||!at(w.front,0x48,&frontMode,1)||mode!=frontMode||
           !at(w.manager,0x96c+4u*type,&w.pool,4)||!at(w.manager,0x97c+4u*type,&backHead,4))return false;
        w.capacity=cap;w.stride=type==2?0x80u:mode?0x1d0u:0x110u;w.matrixOffset=type==2?0x3cu:0x40u;
        if(w.pool<0x10000u||(w.pool&15u)||uint64_t(w.pool)+uint64_t(cap)*w.stride>0x100000000ull||
           frontList<0x10000u||(frontList&1u)||uint64_t(frontList)+2u*cap>0x100000000ull)return false;
        std::bitset<65536> frontFree,backFree;
        unsigned freeCount=0;
        while(head!=0xffffu){
            if(head>=cap||frontFree.test(head))return false;
            frontFree.set(head);++freeCount;
            if(!at(frontList,2u*head,&head,2))return false;
        }
        if(!freeCount||freeCount+active!=cap||frontFree.test(index))return false;
        auto tag=[&](uint32_t record,unsigned i){uint32_t v=0;
            return at(record,0xc,&v,4)&&v==(uint32_t(i)<<16|type<<8|managerId);};
        while(backHead){
            if(backHead<w.pool)return false;
            const auto delta=backHead-w.pool;
            if(delta%w.stride)return false;
            const auto i=delta/w.stride;
            if(i>=cap||backFree.test(i)||!tag(backHead,i))return false;
            backFree.set(i);
            if(!at(backHead,4,&backHead,4))return false;
        }
        // 58cceb refuses to pop the terminal free index (next >= capacity).
        // Queued allocations/releases may separate the two lists. Reject
        // divergence rather than reading a slot still awaiting its command.
        if(frontFree!=backFree)return false;
        w.record=w.pool+uint32_t(index)*w.stride;
        if(!tag(w.record,index)||!at(w.record,w.matrixOffset,w.matrix.data(),sizeof(w.matrix)))return false;
        for(auto bits:w.matrix)if(!std::isfinite(std::bit_cast<float>(bits)))return false;
        return true;
    };
    PhysicsHandleWitness a{},b{};
    if(!capture(a)||!capture(b)||a!=b)return false;
    out=a;return true;
}
}
