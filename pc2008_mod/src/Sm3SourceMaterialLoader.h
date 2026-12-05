#pragma once
#include "Sm3WorldMaterialWire.h"
#include <algorithm>
#include <bitset>
#include <vector>
#include <utility>

namespace hulkpc::sm3 {
// USA 825f7620: descriptor wire order differs from its in-memory layout.
// USA 825f81a0 and 82738ba0: zero the complete slot block before loading.
// USA 82642708: texture IDs first, then numeric widths 4/3/2/1,
// type 0x2e followed by type 0x2c. Texture IDs are NOT pointer values.
enum class SourceMaterialSlotKind : uint8_t { Unwritten, Numeric, Texture, Extra2e, Extra2c };
struct SourceMaterialFieldLayout {
    uint32_t slot{},nameCrc{},encoded{};
    SourceMaterialSlotKind kind{};
    uint8_t width{};
    bool operator==(const SourceMaterialFieldLayout&)const noexcept=default;
};
struct SourceMaterialLoadPlan {
    uint32_t slots{};
    // Catalog order: numerics, textures, 0x2e, 0x2c. Wire order has textures first.
    std::vector<SourceMaterialFieldLayout> fields;
};
inline constexpr uint32_t SourceMaterialBE32(const uint8_t* p)noexcept {
    return uint32_t(p[0])<<24|uint32_t(p[1])<<16|uint32_t(p[2])<<8|p[3];
}
inline constexpr uint16_t SourceMaterialBE16(const uint8_t* p)noexcept {
    return uint16_t(uint16_t(p[0])<<8|p[1]);
}
inline constexpr unsigned SourceMaterialRank(const SourceMaterialFieldLayout& f)noexcept {
    const auto t=f.encoded>>16;
    if(f.kind==SourceMaterialSlotKind::Numeric&&f.width>=1&&f.width<=4){
        constexpr std::array<uint32_t,4> types{0x22,0x124,0x226,0x328};
        if(t==types[f.width-1])return 4-f.width;
    }
    if(f.width!=1)return 7;
    if(f.kind==SourceMaterialSlotKind::Texture&&t==0x2a)return 4;
    if(f.kind==SourceMaterialSlotKind::Extra2e&&t==0x2e)return 5;
    if(f.kind==SourceMaterialSlotKind::Extra2c&&t==0x2c)return 6;
    return 7;
}
// Also applies to the already-authenticated WIR2 catalog representation.
inline bool ValidateSourceMaterialSchedule(const SourceMaterialLoadPlan& p)noexcept {
    if(p.slots>512||p.fields.size()>p.slots)return false;
    std::bitset<512> occupied;
    unsigned previous=0,prevSlot=0,tex=0;
    bool first=true;
    for(const auto& f:p.fields){
        const unsigned rank=SourceMaterialRank(f);
        if(rank>=7||f.slot>=p.slots||f.slot!=(f.encoded&511u)||occupied.test(f.slot)||
           (!first&&(rank<previous||(rank==previous&&f.slot!=prevSlot+1)))||
           (!first&&rank<4&&previous<4&&f.slot!=prevSlot+1))return false;
        if(rank==4&&++tex>7)return false;
        occupied.set(f.slot);first=false;previous=rank;prevSlot=f.slot;
    }
    return true;
}
// Parse the original big-endian group-1 descriptor (28 bytes + names + encoded types).
// Dynamic/unserialized entries are deliberately not treated as authored values.
inline bool DecodeSourceMaterialPlan(std::span<const uint8_t> wire,SourceMaterialLoadPlan& out){
    if(wire.size()<28||SourceMaterialBE32(wire.data())!=1)return false;
    const unsigned n=SourceMaterialBE16(wire.data()+4),bytes=SourceMaterialBE16(wire.data()+6);
    if(bytes%16||bytes/16>512||n>bytes/16||wire.size()!=28+8u*n)return false;
    SourceMaterialLoadPlan p;p.slots=bytes/16;
    std::vector<SourceMaterialFieldLayout> schema(p.slots);
    std::bitset<512> occupied;
    for(unsigned i=0;i<n;++i){
        const auto h=SourceMaterialBE32(wire.data()+28+4*i),e=SourceMaterialBE32(wire.data()+28+4*n+4*i);
        const unsigned slot=e&511u;
        if(slot>=p.slots||occupied.test(slot))return false;
        for(unsigned j=0;j<i;++j)if(SourceMaterialBE32(wire.data()+28+4*j)==h)return false;
        occupied.set(slot);schema[slot]={slot,h,e,SourceMaterialSlotKind::Unwritten,0};
    }
    auto range=[&](unsigned first,unsigned count,SourceMaterialSlotKind kind,unsigned width,unsigned rank){
        if(first>p.slots||count>p.slots-first)return false;
        for(unsigned i=0;i<count;++i){
            const unsigned slot=first+i;
            if(!occupied.test(slot))return false;
            auto f=schema[slot];f.kind=kind;f.width=static_cast<uint8_t>(width);
            if(SourceMaterialRank(f)!=rank)return false;
            p.fields.push_back(f);
        }
        return true;
    };
    unsigned first=SourceMaterialBE16(wire.data()+20);
    for(unsigned i=0;i<4;++i){const unsigned count=wire[8+i];
        if(!range(first,count,SourceMaterialSlotKind::Numeric,4-i,i))return false;
        first+=count;
    }
    if(!range(SourceMaterialBE16(wire.data()+22),wire[12],SourceMaterialSlotKind::Texture,1,4)||
       !range(SourceMaterialBE16(wire.data()+26),wire[14],SourceMaterialSlotKind::Extra2e,1,5)||
       !range(SourceMaterialBE16(wire.data()+24),wire[13],SourceMaterialSlotKind::Extra2c,1,6)||
       !ValidateSourceMaterialSchedule(p))return false;
    out=std::move(p);return true;
}
struct SourceMaterialInitialSlot {
    std::array<uint32_t,4> words{}; // numeric/extra bits only, never a texture pointer
    uint32_t textureId{};
    SourceMaterialSlotKind kind{};
    uint8_t authoredWidth{};
    bool operator==(const SourceMaterialInitialSlot&)const noexcept=default;
};
struct SourceMaterialInitial {
    uint32_t classId{},key{},header0{},header1{};
    std::vector<SourceMaterialInitialSlot> slots;
    bool operator==(const SourceMaterialInitial&)const noexcept=default;
};
// Initial load state, NOT a live Draw snapshot. All unwritten lanes are initially
// zero according to the source allocator, but are NOT proven unchanged at Draw.
inline bool DecodeSourceMaterialInitial(const SourceMaterialLoadPlan& plan,std::span<const uint8_t> wire,
                                         uint32_t expectedClass,uint32_t expectedKey,SourceMaterialInitial& out){
    if(!ValidateSourceMaterialSchedule(plan)||wire.size()<16||wire.size()%4||
       !expectedClass||SourceMaterialBE32(wire.data())!=expectedClass||WorldMaterialCrc(wire)!=expectedKey)return false;
    const unsigned nt=SourceMaterialBE32(wire.data()+12);
    const auto textures=std::count_if(plan.fields.begin(),plan.fields.end(),[](const auto& f){return f.kind==SourceMaterialSlotKind::Texture;});
    // The original reader discards header0/1; the exact corpus has header1 == field count.
    if(nt!=textures||SourceMaterialBE32(wire.data()+8)!=plan.fields.size())return false;
    SourceMaterialInitial v;v.classId=expectedClass;v.key=expectedKey;
    v.header0=SourceMaterialBE32(wire.data()+4);v.header1=SourceMaterialBE32(wire.data()+8);
    v.slots.resize(plan.slots);
    size_t at=16;
    for(bool texture:{true,false})for(const auto& f:plan.fields){
        if((f.kind==SourceMaterialSlotKind::Texture)!=texture)continue;
        if(size_t(f.width)*4>wire.size()-at)return false;
        auto& s=v.slots[f.slot];s.kind=f.kind;s.authoredWidth=f.width;
        if(texture){s.textureId=SourceMaterialBE32(wire.data()+at);if(!s.textureId)return false;at+=4;}
        else for(unsigned i=0;i<f.width;++i,at+=4){
            s.words[i]=SourceMaterialBE32(wire.data()+at);
            if(f.kind==SourceMaterialSlotKind::Numeric&&!std::isfinite(std::bit_cast<float>(s.words[i])))return false;
        }
    }
    if(at!=wire.size())return false;
    out=std::move(v);return true;
}
}
