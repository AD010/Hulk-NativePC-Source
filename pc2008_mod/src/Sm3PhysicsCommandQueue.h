#pragma once
#include "Sm3PhysicsObjectTransform.h"
#include <span>
#include <vector>
#include <utility>

namespace hulkpc::sm3 {
// Retail 5974b0 reserves [callback,size,payload]. 596562 appends the
// [0,flag] terminator and queues the segment through 5c44a2 -> 5c35ea;
// 5c2ea2 executes callbacks in byte-size order until callback==0. A rollover
// flag signals the producer/consumer event; 5c2e97 is the corresponding wait.
// 5c4b6f separately schedules manager maintenance callback 5c4677. It is
// not the segment fence, and this decoder does not model it.
// The stream can contain many unrelated callbacks. This decoder accepts
// only eleven witnessed type-2/3 lifetime and update commands. It is
// not an executor and does not authorize waiting or invoking pointers.
enum class PhysicsCommandKind : uint8_t { Create, Release, Matrix, Replace, SetResource9c, SetPair, SetScalar };
struct PhysicsCommand {
    PhysicsCommandKind kind{};
    uint32_t callback{},handle{};
    // Exact copied record payload, not the unused command header word.
    // Type 2 copies 18 words to record+38; type 3 copies 48 to +40.
    std::array<uint32_t,48> recordWords{};
    unsigned recordWordCount{};
    PhysicsObjectMatrix matrix{};
    std::array<uint32_t,3> auxiliary{};
    unsigned auxiliaryCount{};
    bool operator==(const PhysicsCommand&)const noexcept=default;
};
struct PhysicsCommandSegment {
    std::vector<PhysicsCommand> commands;
    bool rotatesBuffer{};
};
inline uint32_t PhysicsQueueWord(std::span<const uint8_t> b,size_t at)noexcept {
    return uint32_t(b[at])|uint32_t(b[at+1])<<8|uint32_t(b[at+2])<<16|uint32_t(b[at+3])<<24;
}
// Decode one callback packet at its consumer. Unrelated callbacks need not
// be parsed in order to observe a known packet, but only a complete ordered
// capture of all relevant callbacks can establish a lifetime history.
inline bool DecodePhysicsCommandPacket(std::span<const uint8_t> bytes,PhysicsCommand& out){
    if(bytes.size()<12||bytes.size()>0xd0||bytes.size()%4)return false;
    const auto callback=PhysicsQueueWord(bytes,0),size=PhysicsQueueWord(bytes,4);
    uint32_t expected=0,type=0;
    PhysicsCommand c;c.callback=callback;
    switch(callback){
    case 0x58774eu:expected=0x54;type=2;c.kind=PhysicsCommandKind::Create;break;
    case 0x5890c5u:expected=0xd0;type=3;c.kind=PhysicsCommandKind::Create;break;
    case 0x589059u:expected=0x54;type=2;c.kind=PhysicsCommandKind::Replace;break;
    case 0x58b9d0u:expected=0xd0;type=3;c.kind=PhysicsCommandKind::Replace;break;
    case 0x586f0du:expected=0x0c;type=2;c.kind=PhysicsCommandKind::Release;break;
    case 0x589215u:expected=0x0c;type=3;c.kind=PhysicsCommandKind::Release;break;
    case 0x58908fu:expected=0x4c;type=2;c.kind=PhysicsCommandKind::Matrix;break;
    case 0x58ba03u:expected=0x4c;type=3;c.kind=PhysicsCommandKind::Matrix;break;
    case 0x586fadu:expected=0x10;type=3;c.kind=PhysicsCommandKind::SetResource9c;c.auxiliaryCount=1;break;
    case 0x58ba36u:expected=0x18;type=3;c.kind=PhysicsCommandKind::SetPair;c.auxiliaryCount=3;break;
    case 0x58ba7cu:expected=0x10;type=3;c.kind=PhysicsCommandKind::SetScalar;c.auxiliaryCount=1;break;
    default:return false;
    }
    if(size!=expected||size!=bytes.size())return false;
    c.handle=PhysicsQueueWord(bytes,8);
    if((c.handle&255u)>=10||((c.handle>>8)&255u)!=type||(c.handle>>16)==0xffffu)return false;
    if(c.kind==PhysicsCommandKind::Create||c.kind==PhysicsCommandKind::Replace){
        const unsigned start=type==2?12u:16u;
        c.recordWordCount=type==2?18u:48u;
        for(unsigned i=0;i<c.recordWordCount;++i)c.recordWords[i]=PhysicsQueueWord(bytes,start+4*i);
    }
    if(c.auxiliaryCount){
        for(unsigned i=0;i<c.auxiliaryCount;++i)c.auxiliary[i]=PhysicsQueueWord(bytes,12+4*i);
        // Resource word and pair index are not floats.
        if(c.kind==PhysicsCommandKind::SetPair&&
           (!std::isfinite(std::bit_cast<float>(c.auxiliary[1]))||!std::isfinite(std::bit_cast<float>(c.auxiliary[2]))))return false;
        if(c.kind==PhysicsCommandKind::SetScalar&&!std::isfinite(std::bit_cast<float>(c.auxiliary[0])))return false;
    }else if(c.kind!=PhysicsCommandKind::Release){
        // In type 2 the first copied word is the model resource pointer.
        // Type 3 begins with the matrix, remaining fields are opaque.
        const unsigned start=c.kind==PhysicsCommandKind::Matrix?12u:16u;
        for(unsigned i=0;i<16;++i){
            c.matrix[i]=PhysicsQueueWord(bytes,start+4*i);
            if(!std::isfinite(std::bit_cast<float>(c.matrix[i])))return false;
        }
    }
    out=c;return true;
}
inline bool DecodePhysicsCommandSegment(std::span<const uint8_t> bytes,PhysicsCommandSegment& out){
    if(bytes.size()<8||bytes.size()>65536||bytes.size()%4)return false;
    PhysicsCommandSegment next;
    size_t at=0;
    while(bytes.size()-at>=8){
        const auto callback=PhysicsQueueWord(bytes,at),size=PhysicsQueueWord(bytes,at+4);
        if(!callback){
            if(size>1||bytes.size()-at!=8)return false;
            next.rotatesBuffer=size==1;out=std::move(next);return true;
        }
        if(size<12||size>bytes.size()-at-8)return false;
        PhysicsCommand c;
        if(!DecodePhysicsCommandPacket(bytes.subspan(at,size),c))return false;
        next.commands.push_back(c);at+=size;
    }
    return false;
}
}
