#pragma once
#include "Sm3BoneMatrixArray.h"
#include <algorithm>
#include <utility>

namespace hulkpc::sm3 {
struct OriginalMeshPalette {
    uint32_t mesh{},encoded{},data{},count{},capacity{};
    std::array<uint16_t,BoneMatrixCapacity> bones{};
    bool operator==(const OriginalMeshPalette&)const noexcept=default;
};
// Retail mesh reader 005da992 reads u16 count and count*u16 bytes into
// the tagged array at mesh+18h. 005c01c9 allocates count*2 bytes.
// Both pointer forms are observed in the original accessor; no writes.
template<class Reader>
bool ReadOriginalMeshPalette(Reader&& read,uint32_t mesh,OriginalMeshPalette& out){
    auto at=[&](uint32_t base,uint32_t off,void* dst,size_t n){
        return base>=0x10000u&&off<=0xffffffffu-base&&n&&n-1<=0xffffffffu-base-off&&read(base+off,dst,n);
    };
    auto capture=[&](OriginalMeshPalette& p){
        uint32_t vt=0;std::array<uint32_t,3> a{};
        if(!at(mesh,0,&vt,4)||vt!=0x008021a8u||!at(mesh,0x18,a.data(),sizeof(a))||
           !a[1]||a[1]>BoneMatrixCapacity||a[1]>a[2]||a[2]>65535u)return false;
        p.mesh=mesh;p.encoded=a[0];p.count=a[1];p.capacity=a[2];
        if(p.encoded&1u)p.data=p.encoded&~1u;
        else if(!at(p.encoded,0,&p.data,4))return false;
        if((p.data&1u)||!at(p.data,0,p.bones.data(),p.count*2))return false;
        std::bitset<122> used;
        for(unsigned i=0;i<p.count;++i){const auto b=p.bones[i];if(b>=used.size()||used.test(b))return false;used.set(b);}
        return true;
    };
    OriginalMeshPalette a{},b{};
    if(!capture(a)||!capture(b)||a!=b)return false;
    out=a;return true;
}
// The active PC palette reader accepts at most BoneMatrixCapacity entries and
// resolves this array's tag exactly as ReadOriginalMeshPalette does. For the
// rigid-only case require count==0, a capacity within the witnessed PC bound,
// and readable backing bytes for the full reserved allocation. This is
// deliberately fail-closed: an unusual empty array stays on the PC Draw path.
template<class Reader>
bool HasEmptyOriginalMeshPalette(Reader&& read,uint32_t mesh){
    auto capture=[&](std::array<uint32_t,4>& state){
        uint32_t vtable=0;
        std::array<uint32_t,3> header{};
        if(mesh<0x10000u||mesh>0xffffffe7u||!read(mesh,&vtable,4)||
           vtable!=0x008021a8u||!read(mesh+0x18,header.data(),sizeof(header)))return false;
        const uint32_t encoded=header[0],count=header[1],capacity=header[2];
        if(count||capacity>BoneMatrixCapacity||count>capacity)return false;
        uint32_t data=0;
        if(!capacity){
            if(encoded)return false;
        }else{
            if(encoded&1u)data=encoded&~1u;
            else if(encoded>=0x10000u&&encoded<=0xfffffffbu&&read(encoded,&data,4)){}
            else return false;
            if(data<0x10000u||(data&1u)||capacity>(0xffffffffu-data)/2u)return false;
            std::array<uint8_t,BoneMatrixCapacity*2> backing{};
            if(!read(data,backing.data(),size_t(capacity)*2u))return false;
        }
        state={encoded,count,capacity,data};
        return true;
    };
    std::array<uint32_t,4> first{},second{};
    return capture(first)&&capture(second)&&first==second;
}
inline bool MatchesOriginalPalette(const OriginalMeshPalette& pc,std::span<const uint16_t> source)noexcept {
    return pc.count&&pc.count<=pc.bones.size()&&source.size()==pc.count&&
        std::equal(source.begin(),source.end(),pc.bones.begin());
}
struct OriginalBoneDrawWitness {
    uint32_t effect{},ordinal{},count{};
    std::array<EorBoneMatrix,BoneMatrixCapacity> matrices{};
    bool operator==(const OriginalBoneDrawWitness&)const noexcept=default;
};
// In the pinned retail PC effects there are exactly five uploaded BoneMats
// runs: pass 2 of five Low*Skinned effects, VS c21..c144, slot 0..123.
// LastBoneMats is declared but has no active float upload in the 98 passes.
// Read all 124 physical registers and compare the original material block.
// Return only the active palette prefix, NOT the unused/stale array tail.
// Caller must recheck the original owner, palette and material/route snapshots.
template<class Material,class Routes,class ReadRegisters>
bool WitnessOriginalBoneDraw(const Material& material,const Routes& routes,unsigned paletteCount,
                            ReadRegisters&& read,OriginalBoneDrawWitness& out){
    if(!paletteCount||paletteCount>BoneMatrixCapacity||!material.effect||material.effect!=routes.effect||
       material.ordinal!=routes.ordinal||routes.ordinal!=2||routes.passes!=3||material.slots.size()>512)return false;
    BoneArrayLayout layout;
    if(!FindBoneArrayLayout(static_cast<unsigned>(material.slots.size()),material.parameters,layout)||
       layout.current!=0||layout.previous!=BoneArraySlots)return false;
    std::array<std::bitset<256>,2> occupied{};bool found=false;
    for(const auto& r:routes.rows){
        if(r.kind!=0)continue;
        if(r.stage<1||r.stage>2||r.group>2||!r.count)return false;
        const unsigned limit=r.stage==1?256u:224u;
        if(r.reg>=limit||r.count>limit-r.reg)return false;
        for(unsigned j=0;j<r.count;++j){auto& bits=occupied[r.stage-1];if(bits.test(r.reg+j))return false;bits.set(r.reg+j);}
        if(r.group!=1)continue;
        if(r.slot>=material.slots.size()||r.count>material.slots.size()-r.slot)return false;
        if(r.slot>=layout.previous+BoneArraySlots)continue;
        if(found||r.stage!=1||r.slot!=layout.current||r.reg!=21||r.count!=BoneArraySlots)return false;
        found=true;
    }
    if(!found)return false;
    std::array<BoneSlot,BoneArraySlots> gpu{};
    if(!read(21u,std::span<BoneSlot>(gpu))||!std::equal(gpu.begin(),gpu.end(),material.slots.begin()+layout.current))return false;
    OriginalBoneDrawWitness v;v.effect=material.effect;v.ordinal=material.ordinal;v.count=paletteCount;
    for(unsigned i=0;i<paletteCount;++i)for(unsigned j=0;j<4;++j){
        const auto& slot=gpu[i*4+j];for(auto w:slot)if(!std::isfinite(std::bit_cast<float>(w)))return false;
        v.matrices[i][j]=slot;
    }
    out=v;return true;
}
}
