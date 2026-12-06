#pragma once
#include <cstdint>
#include <cstddef>
#include <array>
#include <limits>
#include "Sm3PcDescriptorLayout.h"
#include "Sm3RetailPacketEntry.h"
#include "Sm3OriginalFactoryWitness.h"

namespace hulkpc::sm3 {
struct OriginalDrawContext {
    uint32_t mesh,renderer,shader,item,lightBlock{};
    // By value, not a pointer into another shim's lifetime.
    bool retailPacketChecked{};
    RetailPacketEntry retailPacket{};
};
// Only live for the original geometry consumer; nested scopes restore the
// enclosing context. A draw may consume a context at most once.
class OriginalDrawScope {
    inline static thread_local OriginalDrawScope* current_=nullptr;
    OriginalDrawScope* previous_;
    OriginalDrawContext context_;
    bool consumed_=false;
public:
    explicit OriginalDrawScope(OriginalDrawContext c) noexcept:previous_(current_),context_(c){current_=this;}
    ~OriginalDrawScope(){current_=previous_;}
    OriginalDrawScope(const OriginalDrawScope&)=delete;
    OriginalDrawScope& operator=(const OriginalDrawScope&)=delete;
    static bool Take(uint32_t caller,OriginalDrawContext& out) noexcept {
        if(caller!=0x005def78u||!current_||current_->consumed_)return false;
        current_->consumed_=true;out=current_->context_;return true;
    }
};
// Retail 005da7a5 calls the three setters 005deef8/005deeda/005def1c.
// Their retained descriptors must be precisely mesh+50h/+24h/+3ch.
// 005def4f computes NumVertices from stream byte size / declaration stride.
// COM addresses are identities only; do not dereference them here.
struct OriginalDrawGeometry {
    uint32_t declaration{},indexBuffer{},vertexBuffer{},stride{},vertexBytes{},vertices{},indices{};
    bool operator==(const OriginalDrawGeometry&) const noexcept=default;
};
template<class Reader>
bool ReadOriginalDrawGeometry(Reader&& read,const OriginalDrawContext& c,uint32_t device,
                              uint32_t vertices,uint32_t triangles,OriginalDrawGeometry& out) noexcept {
    auto word=[&](uint32_t base,uint32_t off,uint32_t& value){
        return base>=0x10000u&&base<=0xfffffffcu&&off<=0xfffffffcu-base&&read(base+off,&value,4);
    };
    if(device<0x10000u||!vertices||!triangles||c.mesh>0xffffffa3u)return false;
    auto capture=[&](OriginalDrawGeometry& g){
        uint32_t d=0,decl=0,ib=0,vb=0,rendererStride=0;
        if(!word(c.renderer,0,d)||d!=device||
           !word(c.renderer,0xc,decl)||decl!=c.mesh+0x50||
           !word(c.renderer,0x14,ib)||ib!=c.mesh+0x24||
           !word(c.renderer,0x10,vb)||vb!=c.mesh+0x3c||
           !word(c.renderer,0x18,rendererStride)||
           !word(decl,4,g.declaration)||g.declaration<0x10000u||
           !word(decl,8,g.stride)||!g.stride||g.stride!=rendererStride||
           !word(ib,0xc,g.indexBuffer)||g.indexBuffer<0x10000u||
           !word(vb,4,g.vertexBuffer)||g.vertexBuffer<0x10000u||
           !word(vb,0xc,g.vertexBytes)||!g.vertexBytes||
           !word(c.mesh,0x10,g.indices)||!g.indices||g.indices%3||g.indices/3!=triangles||
           g.vertexBytes%g.stride)return false;
        g.vertices=g.vertexBytes/g.stride;
        return g.vertices==vertices;
    };
    OriginalDrawGeometry first{},second{};
    if(!capture(first)||!capture(second)||first!=second)return false;
    out=first;return true;
}
// PC group 2 is NOT the Xbox 34-slot light block. All 36 PC effects
// have this exact 7-slot/112-byte layout; none of its names match the
// 12 parameter names of the Xbox group 2. Retain bits without conversion.
// Serialized descriptor; normalize the live layout before comparing.
inline constexpr std::array<uint8_t,28> OriginalPcLightDescriptor{{
    2,0,0,0,7,0,0x70,0,0,7,0,0,0,0,0,0,0,0,0,0,0,0,7,0,7,0,7,0}};
inline constexpr std::array<uint32_t,7> OriginalPcLightNames{{
    0x887f3356,0x40d953bf,0x22956925,0x414bc943,0x51f3ff23,0x364cf9d5,0x26f4cfb5}};
inline constexpr std::array<uint32_t,7> OriginalPcLightSlots{{
    0x02460400,0x02460401,0x02460402,0x02460403,0x02460404,0x02460405,0x02460406}};
struct OriginalPcLightSnapshot {
    uint32_t effect{},descriptor{},block{};
    std::array<std::array<uint32_t,4>,7> slots{};
    bool operator==(const OriginalPcLightSnapshot&) const noexcept=default;
};
// 005c6412 passes group 2 data explicitly, via descriptor lookup 005c60b0.
// A null block denotes no upload at this draw, never reuse a previous one.
// Only read the live original PC schema; do not mark any Xbox light slots valid.
template<class Reader>
bool ReadOriginalPcLighting(Reader&& read,const OriginalDrawContext& c,OriginalPcLightSnapshot& out) noexcept {
    auto at=[&](uint32_t base,uint32_t off,void* dest,size_t bytes){
        return base>=0x10000u&&off<=0xffffffffu-base&&bytes&&
               bytes-1<=0xffffffffu-base-off&&read(base+off,dest,bytes);
    };
    if(c.lightBlock<0x10000u)return false;
    auto capture=[&](OriginalPcLightSnapshot& x){
        uint8_t count=0;uint32_t table=0;
        if(!at(c.shader,0x30,&x.effect,4)||!at(x.effect,0x243,&count,1)||count!=3||
           !at(x.effect,0x274,&table,4)||table<0x10000u)return false;
        for(unsigned i=0;i<count;++i){
            uint32_t id=0;
            if(!at(table,i*0x24,&id,4)||id!=i)return false;
        }
        if(table>0xffffffb7u)return false;
        x.descriptor=table+0x48;
        std::array<uint8_t,28> d{};uint32_t names=0,slots=0;
        std::array<uint32_t,7> h{},v{};
        if(!at(x.descriptor,0,d.data(),d.size())||PcDescriptorToWire(d)!=OriginalPcLightDescriptor||
           !at(x.descriptor,28,&names,4)||!at(x.descriptor,32,&slots,4)||
           !at(names,0,h.data(),sizeof(h))||h!=OriginalPcLightNames||
           !at(slots,0,v.data(),sizeof(v))||v!=OriginalPcLightSlots)return false;
        x.block=c.lightBlock;
        return at(x.block,0,x.slots.data(),sizeof(x.slots));
    };
    OriginalPcLightSnapshot first{},second{};
    if(!capture(first)||!capture(second)||first!=second)return false;
    out=first;return true;
}
// Recover the exact original tagged getter or the existing simple getters
// without invoking the native virtual method. Other implementations fail.
template<class Reader>
bool OriginalDrawMaterial(Reader&& read,const OriginalDrawContext& c,uint32_t device,uint32_t triangles,
                          uint32_t& effect,uint32_t& wrapper) noexcept {
    auto word=[&](uint32_t base,uint32_t off,uint32_t& value){
        return base>=0x10000u&&base<=0xfffffffcu&&off<=0xfffffffcu-base&&read(base+off,&value,4);
    };
    uint32_t d=0,n=0,e=0,vt=0,fn=0,w=0;
    if(!word(c.renderer,0,d)||d!=device||!word(c.mesh,0x10,n)||!n||n%3||n/3!=triangles||
       !word(c.shader,0x30,e)||e<0x10000u||!word(c.item,0,vt)||vt<0x007cc000u||vt>0x0084bfcbu||
       !word(vt,0x30,fn)||fn<0x00401000u||fn>0x007cbff9u)return false;
    if(fn==0x0058d52bu){
        uint32_t cls=0,e2=0,w2=0;
        OriginalFactoryWitness witness;
        // Material +2C must point at the shader factory actually used for
        // this Draw. Validate its class/type/mode, not only its vtable.
        if(!word(c.shader,0x18,cls)||!ReadOriginalFactoryWitness(read,c.item,c.shader,cls,witness)||
           witness.effect!=e||!ReadOriginalTaggedMaterialWrapper(read,c.item,w)||
           !word(c.shader,0x30,e2)||e2!=e||!ReadOriginalTaggedMaterialWrapper(read,c.item,w2)||w2!=w)return false;
        effect=e;wrapper=w;return true;
    }
    std::array<uint8_t,7> code{};if(!read(fn,code.data(),code.size()))return false;
    uint32_t off=0;
    if(code[0]!=0x8b)return false;
    if(code[1]==0x01&&code[2]==0xc3)off=0;
    else if(code[1]==0x41&&code[2]<128&&code[3]==0xc3)off=code[2];
    else if(code[1]==0x81&&code[6]==0xc3)off=uint32_t(code[2])|(uint32_t(code[3])<<8)|(uint32_t(code[4])<<16)|(uint32_t(code[5])<<24);
    else return false;
    if(off>0x1000||!word(c.item,off,w)||w<0x10000u)return false;
    uint32_t e2=0,w2=0,vt2=0,fn2=0;
    if(!word(c.shader,0x30,e2)||e2!=e||!word(c.item,off,w2)||w2!=w||
       !word(c.item,0,vt2)||vt2!=vt||!word(vt,0x30,fn2)||fn2!=fn)return false;
    effect=e;wrapper=w;return true;
}
}
