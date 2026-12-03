#pragma once
#include "Sm3MaterialRuns.h"
#include <limits>

namespace hulkpc::sm3 {
// Original PC HULK.EXE, fixed image base 0x400000. Witnesses:
// 0x5c6412 loads [0x85b1a0], pushes renderer+0x384 wrapper;
// 0x5a403a passes wrapper+0 and wrapper+8 to 0x5a3e05;
// 0x5a369c establishes the 0x24-byte parameter descriptor layout.
struct OriginalGlobalSnapshot {
    std::array<RawMaterialSlot,83> slots{};
    std::array<uint8_t,83> valid{};
    MaterialBlock Block()const noexcept{return {slots,valid};}
};
inline constexpr uint32_t OriginalRendererPointer=0x85b1a0;
inline constexpr std::array<uint8_t,22> OriginalGlobalCall{{
    0xa1,0xa0,0xb1,0x85,0x00,0x56,0xff,0xb0,0x84,0x03,0x00,0x00,
    0x8b,0xf1,0x8b,0x4e,0x30,0xe8,0x12,0xdc,0xfd,0xff}};
inline constexpr std::array<uint8_t,17> OriginalParameterWrapper{{
    0x8b,0x44,0x24,0x04,0xff,0x70,0x08,0xff,0x30,0xe8,0xbd,0xfd,0xff,0xff,0xc2,0x04,0x00}};
inline constexpr char OriginalGlobalSchemaSha[]="c338f01348e89dbceb569f47382e3442d98579043c730e3234455e185dc06b2d";
// Read callback must read only the current process (or isolated test data).
// Schema callback verifies the exact 364-byte native descriptor and arrays.
// Invoke on the render thread while the original renderer owns the block.
// No game memory is changed. Failed or unstable reads leave output unchanged.
template<class Reader,class SchemaCheck>
bool ReadOriginalGlobal(Reader&& read,SchemaCheck&& schema,OriginalGlobalSnapshot& output){
    auto checked=[&](uint32_t addr,void* dst,size_t size){
        return addr>=0x10000&&size&&size-1<=(std::numeric_limits<uint32_t>::max)()-addr&&read(addr,dst,size);
    };
    auto at=[&](uint32_t base,uint32_t offset,void* dst,size_t size){
        return base>=0x10000&&offset<=(std::numeric_limits<uint32_t>::max)()-base&&checked(base+offset,dst,size);
    };
    auto le=[](const uint8_t* p){return uint32_t(p[0])|(uint32_t(p[1])<<8)|(uint32_t(p[2])<<16)|(uint32_t(p[3])<<24);};
    std::array<uint8_t,22> call{};std::array<uint8_t,17> wrapperCode{};
    if(!checked(0x5c6412,call.data(),call.size())||call!=OriginalGlobalCall||
       !checked(0x5a403a,wrapperCode.data(),wrapperCode.size())||wrapperCode!=OriginalParameterWrapper)return false;
    uint32_t renderer=0,wrapper=0;
    std::array<uint8_t,12> w{};std::array<uint8_t,36> desc{};
    if(!checked(OriginalRendererPointer,&renderer,4)||!at(renderer,0x384,&wrapper,4)||
       !checked(wrapper,w.data(),w.size())||!checked(le(w.data()),desc.data(),desc.size()))return false;
    if(le(desc.data())!=0||le(desc.data()+4)!=0x0530002a)return false;
    std::array<uint8_t,364> bytes{};std::memcpy(bytes.data(),desc.data(),28);
    if(!checked(le(desc.data()+28),bytes.data()+28,168)||
       !checked(le(desc.data()+32),bytes.data()+196,168)||!schema(bytes))return false;
    OriginalGlobalSnapshot candidate;
    if(!checked(le(w.data()+8),candidate.slots.data(),sizeof(candidate.slots)))return false;
    // Recheck all pointers after the copy. The render-thread requirement is
    // still necessary: this does not make concurrent content writes atomic.
    uint32_t renderer2=0,wrapper2=0;std::array<uint8_t,12> w2{};
    if(!checked(OriginalRendererPointer,&renderer2,4)||renderer2!=renderer||
       !at(renderer,0x384,&wrapper2,4)||wrapper2!=wrapper||
       !checked(wrapper,w2.data(),w2.size())||w2!=w)return false;
    // Original common schema: float slots 0..68, texture slots 69..81,
    // boolean slot 82. Only the float slots may enter ApplyMaterialFloats.
    for(unsigned i=0;i<69;++i)candidate.valid[i]=1;
    output=candidate;return true;
}
}
