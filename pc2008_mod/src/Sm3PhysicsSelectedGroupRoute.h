#pragma once
#include "Sm3PhysicsHandleWitness.h"

namespace hulkpc::sm3 {
// 58c157 dispatches subtype 4 to 587c87 (ordinary submission),
// then additionally to 588a04 with flag 100h (Outline only). Both read
// the model at +c0 and byte-sized group
// selectors at +c4/+c5, takes the default material table when +9c is null,
// and passes record+40 as transform only when +e8 is null. 588aeb calls
// 5c3bbf with the exact surface/mesh pointers and transform. The ordinary
// 587d84 call to 5c3d61 uses a 64-byte arena copy of that transform.
// Caller must observe THAT call on the original render thread with a
// synchronized pool and authenticated retail code. This helper neither
// installs a hook nor establishes a lifetime across observations.
struct PhysicsSelectedGroupCall {
    uint32_t caller{},handle{},record{},group{},meshOrdinal{},surface{},mesh{},transform{};
};
// Retail resize functions 5b34eb (0x38), 5b2fe5 (0xc), 5f61d3 (4)
// establish the three-word header: tagged allocation, count, capacity.
// The matching accessors 5e60ce, 5dd67c, 59aead decode bit 0.
// Keep the raw allocation identity as well as the resolved data address.
struct PhysicsGroupArraySnapshot {
    uint32_t encoded{},count{},capacity{},data{};
    bool operator==(const PhysicsGroupArraySnapshot&)const noexcept=default;
};
struct PhysicsSelectedGroupWitness {
    PhysicsHandleWitness pool{};
    uint32_t model{},group{},meshOrdinal{},surface{},mesh{},material{},table{},ordinal{};
    uint32_t groupAddress{};
    bool outline{};
    std::array<PhysicsGroupArraySnapshot,3> arrays{};
    std::array<uint32_t,3> meshEntry{};
    std::array<uint8_t,35> selectors{};
    uint8_t selectorCount{};
    uint16_t flags{};
    bool operator==(const PhysicsSelectedGroupWitness&)const noexcept=default;
};
template<class Reader>
bool ReadPhysicsSelectedGroupRoute(Reader&& read,const PhysicsSelectedGroupCall& c,
                                   PhysicsSelectedGroupWitness& out){
    const bool outline=c.caller==0x588af0u;
    if((!outline&&c.caller!=0x587d89u)||(c.handle&0xff00u)!=0x300u)return false;
    auto at=[&](uint32_t base,uint64_t off,void* dst,size_t n){
        return base>=0x10000u&&off<=0xffffffffu-base&&n&&n-1<=0xffffffffu-base-off&&
               read(base+static_cast<uint32_t>(off),dst,n);
    };
    auto word=[&](uint32_t b,uint64_t o,uint32_t& v){return at(b,o,&v,4);};
    auto array=[&](uint32_t b,uint64_t o,unsigned max,uint32_t stride,PhysicsGroupArraySnapshot& dst){
        std::array<uint32_t,3> h{};
        if(!at(b,o,h.data(),sizeof(h))||!h[1]||h[1]>h[2]||h[2]>max)return false;
        PhysicsGroupArraySnapshot v{h[0],h[1],h[2],0};
        if(v.encoded&1u)v.data=v.encoded&~1u;
        else if(!word(v.encoded,0,v.data))return false;
        // Count and capacity refer to elements, not byte lengths. Bound the
        // full claimed allocation, not merely the chosen element.
        if(v.data<0x10000u||(v.data&3u)||uint64_t(v.capacity)*stride>0x100000000ull-v.data)return false;
        dst=v;return true;
    };
    auto capture=[&](PhysicsSelectedGroupWitness& w){
        if(!ReadPhysicsHandleWitness(read,c.handle,w.pool)||w.pool.record!=c.record)return false;
        w.outline=outline;
        if(outline){if(c.transform!=w.pool.record+0x40u)return false;}
        else {
            PhysicsObjectMatrix copy{};
            if(c.transform==w.pool.record+0x40u||!at(c.transform,0,copy.data(),sizeof(copy))||copy!=w.pool.matrix)return false;
        }
        uint32_t subtype=0,matOverride=0,transformOverride=0,vt=0;
        uint16_t flags=0;uint8_t count=0;
        if(!at(c.record,0x80,&flags,2)||(outline&&!(flags&0x100u))||
           !word(c.record,0xf0,subtype)||subtype!=4||
           !word(c.record,0x9c,matOverride)||matOverride||
           !word(c.record,0xe8,transformOverride)||transformOverride||
           !word(c.record,0xc0,w.model)||!word(w.model,0,vt)||vt!=0x007fd078u||
           !array(w.model,0x200,10000,0x38,w.arrays[0])||
           !at(c.record,0xc4,&count,1)||!count||count>35)return false;
        // Bound the inline selector list by the next independently used
        // word at e8. Reject repeated selectors as an extra bridge policy.
        std::bitset<256> selected;
        w.flags=flags;w.selectorCount=count;
        if(!at(c.record,0xc5,w.selectors.data(),count))return false;
        for(unsigned i=0;i<count;++i){if(w.selectors[i]>=w.arrays[0].count||selected.test(w.selectors[i]))return false;selected.set(w.selectors[i]);}
        if(c.group>=256||!selected.test(c.group))return false;
        const auto groups=w.arrays[0].data;
        if(!array(groups,uint64_t(c.group)*0x38,10000,0xc,w.arrays[1])||c.meshOrdinal>=w.arrays[1].count||
           !word(w.model,0x2c0,w.table)||!word(w.table,0,vt)||vt!=0x007fadb8u||
           !array(w.table,8,1024,4,w.arrays[2]))return false;
        auto& entry=w.meshEntry;
        if(!at(w.arrays[1].data,uint64_t(c.meshOrdinal)*0xc,entry.data(),sizeof(entry))||entry[0]!=c.mesh||entry[2]>=w.arrays[2].count||
           !word(c.mesh,0,vt)||vt!=0x008021a8u||
           !word(w.arrays[2].data,uint64_t(entry[2])*4,w.surface)||w.surface!=c.surface||
           !word(w.surface,0,vt)||vt!=0x007fccdcu||!word(w.surface,0xc,w.material)||w.material<0x10000u)return false;
        w.groupAddress=groups+c.group*0x38u;
        w.group=c.group;w.meshOrdinal=c.meshOrdinal;w.mesh=c.mesh;w.ordinal=entry[2];return true;
    };
    PhysicsSelectedGroupWitness a{},b{};
    if(!capture(a)||!capture(b)||a!=b)return false;
    out=a;return true;
}
}
