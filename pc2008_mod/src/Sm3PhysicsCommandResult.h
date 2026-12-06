#pragma once
#include "Sm3PhysicsCommandQueue.h"
#include "Sm3PhysicsHandleWitness.h"

namespace hulkpc::sm3 {
// The type-2 consumer copies a 72-byte record to +38h, whose first
// word 586f46 dereferences as the resource for bounds and scale. The
// type-3 record begins at +40h and has no uniform model pointer slot.
// Only compare the packet to an immediately associated, synchronized
// observation after its original consumer. The caller establishes that
// association and the live model/mesh owner; equal data after handle
// reuse does NOT prove lifetime. No pointer is retained as a token.
template<class Reader>
bool ReadAppliedPhysicsCommand(Reader&& read,std::span<const uint8_t> packet,
                               uint32_t expectedModel,PhysicsHandleWitness& out){
    PhysicsCommand command;
    if(!DecodePhysicsCommandPacket(packet,command)||(command.kind!=PhysicsCommandKind::Create&&command.kind!=PhysicsCommandKind::Replace&&command.kind!=PhysicsCommandKind::Matrix))return false;
    const bool model=(command.handle&0xff00u)==0x200u;
    if(model?expectedModel<0x10000u:expectedModel!=0)return false;
    auto capture=[&](PhysicsHandleWitness& w){
        if(!ReadPhysicsHandleWitness(read,command.handle,w)||w.matrix!=command.matrix)return false;
        const unsigned offset=model?0x38u:0x40u;
        if(command.recordWordCount){
            std::array<uint32_t,48> copied{};
            const auto size=command.recordWordCount*sizeof(uint32_t);
            if(offset+size>w.stride||!read(w.record+offset,copied.data(),size)||copied!=command.recordWords)return false;
        }
        if(model){
            uint32_t owner=0,vt=0;
            if(!read(w.record+0x38,&owner,4)||owner!=expectedModel||
               owner>0xfffffffcu||!read(owner,&vt,4)||vt!=0x007fd078u)return false;
        }
        return true;
    };
    PhysicsHandleWitness a{},b{};
    if(!capture(a)||!capture(b)||a!=b)return false;
    out=a;return true;
}
}
