#pragma once
#include "Sm3PhysicsSelectedGroupRoute.h"
#include <span>

namespace hulkpc::sm3 {
inline constexpr uint32_t OutlineColorName=0xde03c53cu,OutlineScaleName=0x5413a851u;
struct SourceOutlineLayout {
    uint32_t slots{},color{},scale{};
    bool operator==(const SourceOutlineLayout&)const noexcept=default;
};
using OutlineSlot=std::array<uint32_t,4>;
struct OriginalOutlineValues {
    OutlineSlot color{};
    uint32_t scale{};
    bool operator==(const OriginalOutlineValues&)const noexcept=default;
};
// 588aeb submits color pointer record+b0 and scalar record+a0. Only
// the exact outline call, not a main-pass or stale pool snapshot, is a
// candidate producer. Caller must establish synchronized live ownership.
template<class Reader>
bool ReadOriginalOutlineValues(Reader&& read,const PhysicsSelectedGroupCall& call,
                               uint32_t colorPointer,uint32_t scaleBits,OriginalOutlineValues& out){
    if(call.caller!=0x588af0u||call.record>0xffffff40u||colorPointer!=call.record+0xb0u)return false;
    auto capture=[&](OriginalOutlineValues& v,PhysicsSelectedGroupWitness& w){
        if(!ReadPhysicsSelectedGroupRoute(read,call,w)||!w.outline||
           !read(colorPointer,v.color.data(),sizeof(v.color))||!read(call.record+0xa0u,&v.scale,4)||v.scale!=scaleBits)return false;
        for(auto x:v.color)if(!std::isfinite(std::bit_cast<float>(x)))return false;
        return std::isfinite(std::bit_cast<float>(v.scale));
    };
    OriginalOutlineValues a{},b{};PhysicsSelectedGroupWitness x{},y{};
    if(!capture(a,x)||!capture(b,y)||a!=b||x!=y)return false;
    out=a;return true;
}
// Normalized little-endian descriptor wire, NOT native runtime permutation.
// Source descriptor types are witnessed in all 152 original outline effects.
inline bool DecodeSourceOutlineLayout(std::span<const uint8_t> wire,SourceOutlineLayout& out)noexcept{
    if(wire.size()<28)return false;
    auto u=[&](size_t p){return uint32_t(wire[p])|uint32_t(wire[p+1])<<8|uint32_t(wire[p+2])<<16|uint32_t(wire[p+3])<<24;};
    const unsigned n=unsigned(wire[4])|unsigned(wire[5])<<8,bytes=unsigned(wire[6])|unsigned(wire[7])<<8;
    if(u(0)!=1||bytes%16||!bytes||bytes/16>512||n>bytes/16||wire.size()!=28+8u*n)return false;
    SourceOutlineLayout v{bytes/16,0xffffffffu,0xffffffffu};
    std::bitset<512> occupied;
    for(unsigned i=0;i<n;++i){
        const auto name=u(28+4*i),enc=u(28+4*n+4*i),slot=enc&1023u;
        if(slot>=v.slots||occupied.test(slot))return false;
        occupied.set(slot);
        for(unsigned j=0;j<i;++j)if(u(28+4*j)==name)return false;
        if(name==OutlineColorName){if((enc&~1023u)!=0x13280400u)return false;v.color=slot;}
        if(name==OutlineScaleName){if((enc&~1023u)!=0x10220400u)return false;v.scale=slot;}
    }
    if(v.color>=v.slots||v.scale>=v.slots||v.color==v.scale)return false;
    out=v;return true;
}
// Accept only the original two named group-1 float runs in a validated
// MaterialRuns pass. Reject aliasing of their logical slots or physical
// registers. Additional non-outline runs are not populated here.
template<class Run>
bool PrepareSourceOutline(const SourceOutlineLayout& l,std::span<const Run> runs,const OriginalOutlineValues& v,
                          std::span<OutlineSlot> slots,std::span<uint8_t> valid,std::span<uint8_t> widths)noexcept{
    if(!l.slots||l.slots>512||l.color>=l.slots||l.scale>=l.slots||l.color==l.scale||
       slots.size()!=l.slots||valid.size()!=l.slots||widths.size()!=l.slots)return false;
    for(unsigned i=0;i<l.slots;++i)if(valid[i]>1||widths[i]>3||(widths[i]&&valid[i]))return false;
    for(auto x:v.color)if(!std::isfinite(std::bit_cast<float>(x)))return false;
    if(!std::isfinite(std::bit_cast<float>(v.scale)))return false;
    unsigned color=0,scale=0,scaleReg=0;
    for(const auto& r:runs){
        if(r.nameCrc==OutlineColorName){
            if(++color!=1||r.stage!=2||r.registerSet!=2||r.group!=1||r.slot!=l.color||r.reg!=23||r.count!=1)return false;
        }else if(r.nameCrc==OutlineScaleName){
            if(++scale!=1||r.stage!=1||r.registerSet!=2||r.group!=1||r.slot!=l.scale||(r.reg!=21&&r.reg!=145)||r.count!=1)return false;
            scaleReg=r.reg;
        }
    }
    if(color!=1||scale!=1)return false;
    auto overlaps=[](unsigned start,unsigned count,unsigned lane){return start<=lane&&lane-start<count;};
    for(const auto& r:runs){
        if(r.nameCrc==OutlineColorName||r.nameCrc==OutlineScaleName)continue;
        if(r.group==1&&(overlaps(r.slot,r.count,l.color)||overlaps(r.slot,r.count,l.scale)))return false;
        if(r.registerSet==2&&((r.stage==2&&overlaps(r.reg,r.count,23))||(r.stage==1&&overlaps(r.reg,r.count,scaleReg))))return false;
    }
    // Existing NativeShaderBank::ExecuteFromMaterialBlocks consumes
    // partial-prefix widths; the actual compiled shader read mask must
    // prove it uses only x before any SetVertexShaderConstantF call.
    slots[l.color]=v.color;valid[l.color]=1;widths[l.color]=0;
    slots[l.scale][0]=v.scale;valid[l.scale]=0;widths[l.scale]=1;
    return true;
}
}
