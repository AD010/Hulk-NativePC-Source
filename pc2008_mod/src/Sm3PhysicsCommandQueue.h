#pragma once
#include "Sm3PhysicsObjectTransform.h"
#include <span>
#include <vector>
#include <utility>

namespace hulkpc::sm3 {
// Retail 5974b0 reserves [callback,size,payload]; 596562 appends
// [0,flag] and submits a segment; 5c2ea2 advances by size and stops
// at callback==0. 5c4677 signals the distinct render fence (5c4b6f).
// The stream can contain many unrelated callbacks. This decoder accepts
// only the six witnessed type-2/3 lifetime and matrix commands. It is
// not an executor and does not authorize waiting or invoking pointers.
enum class PhysicsCommandKind : uint8_t { Create, Release, Matrix };
struct PhysicsCommand {
    PhysicsCommandKind kind{};
    uint32_t callback{},handle{};
    PhysicsObjectMatrix matrix{};
    bool operator==(const PhysicsCommand&)const noexcept=default;
};
struct PhysicsCommandSegment {
    std::vector<PhysicsCommand> commands;
    bool rotatesBuffer{};
};
inline uint32_t PhysicsQueueWord(std::span<const uint8_t> b,size_t at)noexcept {
    return uint32_t(b[at])|uint32_t(b[at+1])<<8|uint32_t(b[at+2])<<16|uint32_t(b[at+3])<<24;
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
        uint32_t expected=0,type=0;
        PhysicsCommand c;c.callback=callback;
        switch(callback){
        case 0x58774eu:expected=0x54;type=2;c.kind=PhysicsCommandKind::Create;break;
        case 0x5890c5u:expected=0xd0;type=3;c.kind=PhysicsCommandKind::Create;break;
        case 0x586f0du:expected=0x0c;type=2;c.kind=PhysicsCommandKind::Release;break;
        case 0x589215u:expected=0x0c;type=3;c.kind=PhysicsCommandKind::Release;break;
        case 0x58908fu:expected=0x4c;type=2;c.kind=PhysicsCommandKind::Matrix;break;
        case 0x58ba03u:expected=0x4c;type=3;c.kind=PhysicsCommandKind::Matrix;break;
        default:return false;
        }
        if(size!=expected||size>bytes.size()-at-8)return false;
        c.handle=PhysicsQueueWord(bytes,at+8);
        if((c.handle&255u)>=10||((c.handle>>8)&255u)!=type||(c.handle>>16)==0xffffu)return false;
        if(c.kind==PhysicsCommandKind::Matrix){
            for(unsigned i=0;i<16;++i){
                c.matrix[i]=PhysicsQueueWord(bytes,at+12+4*i);
                if(!std::isfinite(std::bit_cast<float>(c.matrix[i])))return false;
            }
        }
        next.commands.push_back(c);at+=size;
    }
    return false;
}
}
