#pragma once
#include <array>
#include <cstddef>
#include <cstdint>

namespace hulkpc::sm3 {
// Retail factory 005979FD -> 00597982 sets instance vtable and +2C.
// 005C6CD8 sets factory +0C type, +10 mode, +18 case-sensitive class CRC.
// The registered classes below use factory vtable 007FBA68.
// 0059708E..005970A5 registers ELastGenRigidPunchOutShader / LowPunchOut
// using EBX=0x81 (00596D41), mode 7 and the same 005C5EAE constructor.
struct OriginalFactorySpec {uint32_t classId,type,mode;};
inline constexpr std::array<OriginalFactorySpec,7> OriginalFactorySpecs{{
    {0xbb1a407du,0x81,7},{0x80b5ae7bu,0x8a,7},{0x54893704u,0x201,3},
    {0x1e91b48au,0x202,3},{0x61d217b2u,0x81,7},{0xa9d2b907u,0x201,3},
    {0x9849a260u,0x81,7}
}};
inline constexpr std::array<uint8_t,14> OriginalTaggedGetterCode{{
    0x8b,0x41,0x34,0xa8,0x01,0x74,0x04,0x83,0xe0,0xfe,0xc3,0x8b,0x00,0xc3
}};
template<class Reader>
bool OriginalReadWord(Reader& read,uint32_t base,uint32_t offset,uint32_t& out){
    return base>=0x10000u&&base<=0xfffffffcu&&offset<=0xfffffffcu-base&&
        read(base+offset,&out,4);
}
struct OriginalFactoryWitness {
    uint32_t material{},factory{},classId{},type{},mode{},effect{};
    bool operator==(const OriginalFactoryWitness&)const noexcept=default;
};
// This verifies object/factory identity, not the serialized material CRC
// or equivalence of the PC effect and the Xbox effect.
template<class Reader>
bool ReadOriginalFactoryWitness(Reader& read,uint32_t material,uint32_t shader,
                                uint32_t expectedClass,OriginalFactoryWitness& out){
    const OriginalFactorySpec* spec=nullptr;
    for(const auto& s:OriginalFactorySpecs)if(s.classId==expectedClass){spec=&s;break;}
    if(!spec)return false;
    auto capture=[&](OriginalFactoryWitness& w){
        uint32_t vt=0,fvt=0,create=0,load=0;
        if(!OriginalReadWord(read,material,0,vt)||vt!=0x007fc2c0u||
           !OriginalReadWord(read,material,0x2c,w.factory)||w.factory!=shader||
           !OriginalReadWord(read,w.factory,0,fvt)||fvt!=0x007fba68u||
           !OriginalReadWord(read,fvt,0x14,create)||create!=0x005979fdu||
           !OriginalReadWord(read,fvt,0x18,load)||load!=0x005c5fdfu||
           !OriginalReadWord(read,w.factory,0xc,w.type)||w.type!=spec->type||
           !OriginalReadWord(read,w.factory,0x10,w.mode)||w.mode!=spec->mode||
           !OriginalReadWord(read,w.factory,0x18,w.classId)||w.classId!=expectedClass||
           !OriginalReadWord(read,w.factory,0x30,w.effect)||w.effect<0x10000u)return false;
        w.material=material;return true;
    };
    OriginalFactoryWitness a{},b{};
    if(!capture(a)||!capture(b)||a!=b)return false;
    out=a;return true;
}
// 0058D52B: MOV EAX,[ECX+34h]; TEST AL,1; JZ indirect;
// AND EAX,~1; RET; indirect: MOV EAX,[EAX]; RET.
// Read both tagged storage forms without invoking the original virtual call.
// No other getter with a similar prefix may take this path.
template<class Reader>
bool ReadOriginalTaggedMaterialWrapper(Reader& read,uint32_t item,uint32_t& out){
    auto capture=[&](uint32_t& encoded,uint32_t& wrapper){
        uint32_t vt=0,fn=0;
        std::array<uint8_t,OriginalTaggedGetterCode.size()> code{};
        if(!OriginalReadWord(read,item,0,vt)||vt!=0x007fc2c0u||
           !OriginalReadWord(read,vt,0x30,fn)||fn!=0x0058d52bu||
           !read(fn,code.data(),code.size())||code!=OriginalTaggedGetterCode||
           !OriginalReadWord(read,item,0x34,encoded))return false;
        if(encoded&1u)wrapper=encoded&~1u;
        else if(!OriginalReadWord(read,encoded,0,wrapper))return false;
        return wrapper>=0x10000u&&wrapper<=0xfffffff4u&&(wrapper&3u)==0;
    };
    uint32_t a=0,b=0,x=0,y=0;
    if(!capture(a,x)||!capture(b,y)||a!=b||x!=y)return false;
    out=x;return true;
}
}
