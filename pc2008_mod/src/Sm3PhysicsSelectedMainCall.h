#pragma once
#include "Sm3PhysicsSelectedGroupRoute.h"

namespace hulkpc::sm3 {
// Entry to 5c3d61 from 587d84 only. ESI is the type-3 record, EBP is
// the caller's frame, and ESP points at the return address. Validate
// both frames and the exact selected-group index before reading owners.
// No pointers from the result may be retained beyond this observation.
template<class Reader>
bool ReadPhysicsSelectedMainCall(Reader&& read,uint32_t stack,uint32_t frame,uint32_t record,
                                 PhysicsSelectedGroupWitness& out){
    auto at=[&](uint32_t base,uint64_t off,void* dest,size_t n){
        return base>=0x10000u&&off<=0xffffffffu-base&&n&&n-1<=0xffffffffu-base-off&&
               read(base+static_cast<uint32_t>(off),dest,n);
    };
    auto word=[&](uint32_t b,uint64_t o,uint32_t& v){return at(b,o,&v,4);};
    struct Snapshot {
        PhysicsSelectedGroupWitness group{};
        std::array<uint32_t,10> args{};
        std::array<uint32_t,9> locals{};
        bool operator==(const Snapshot&)const noexcept=default;
    };
    auto capture=[&](Snapshot& s){
        auto& w=s.group;
        // Native stack has 10 words: return and nine thiscall arguments.
        auto& args=s.args;auto& locals=s.locals;
        uint32_t handle=0,model=0,parent=0,ordinal=0,flags=0,multiplier=0,extra=0;
        uint8_t count=0,group=0;
        if(frame<0x10058u||stack!=frame-0x58u||!at(stack,0,args.data(),sizeof(args))||args[0]!=0x587d89u||
           !at(frame-0x24,0,locals.data(),sizeof(locals))||
           !word(frame,4,parent)||parent!=0x58c1b6u||!word(frame,8,ordinal)||
           !word(frame,0xc,flags)||!word(frame,0x10,multiplier)||!word(frame,0x14,extra)||
           args[3]!=multiplier||args[4]!=args[5]||args[4]!=locals[7]||
           args[6]!=frame-0x24||args[7]!=flags||args[8]||args[9]!=extra||
           !std::isfinite(std::bit_cast<float>(multiplier))||
           !word(record,0xc,handle)||!word(record,0xc0,model)||model!=locals[5]||
           !at(record,0xc4,&count,1)||!count||count>35||count!=locals[3]||locals[8]>=count||
           !at(record,0xc5u+locals[8],&group,1))return false;
        // Local center is copied before the loop; reject changes rather
        // than treating the center as a matrix or substituting values.
        std::array<uint32_t,3> center{};
        if(!at(record,0x28,center.data(),sizeof(center)))return false;
        for(unsigned i=0;i<3;++i)if(center[i]!=locals[i]||!std::isfinite(std::bit_cast<float>(center[i])))return false;
        const PhysicsSelectedGroupCall call{args[0],handle,record,group,ordinal,args[1],args[2],args[4]};
        return ReadPhysicsSelectedGroupRoute(read,call,w)&&!w.outline&&w.model==model&&w.groupAddress==locals[4]&&w.table+8u==locals[6]&&w.selectorCount==count&&w.selectors[locals[8]]==group;
    };
    Snapshot a{},b{};
    if(!capture(a)||!capture(b)||a!=b)return false;
    out=a.group;return true;
}
// The preceding RET ends at 5c3d60. Preserve its immediate high byte;
// atomically replace the seven bytes of 5c3d61's entry through PUSH EBX.
// The shim must execute exactly those seven original bytes and resume at
// 5c3d68. Never patch another executable or a partially modified block.
inline constexpr uint32_t PhysicsMainPatchBlock=0x5c3d60u,PhysicsMainResume=0x5c3d68u;
inline constexpr std::array<uint8_t,8> PhysicsMainOriginal{{0x00,0x55,0x8b,0xec,0x83,0xec,0x14,0x53}};
inline bool BuildPhysicsMainPatch(uint32_t target,std::array<uint8_t,8>& out)noexcept{
    if(target<0x10000u||(target>=PhysicsMainPatchBlock&&target<PhysicsMainResume))return false;
    auto p=PhysicsMainOriginal;p[1]=0xe9;
    const uint32_t displacement=target-(PhysicsMainPatchBlock+6);
    for(unsigned i=0;i<4;++i)p[2+i]=uint8_t(displacement>>(8*i));
    p[6]=p[7]=0x90;out=p;return true;
}
}
