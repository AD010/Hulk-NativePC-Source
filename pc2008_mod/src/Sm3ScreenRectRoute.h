#pragma once
#include <array>
#include <cstddef>
#include <cstdint>

namespace hulkpc::sm3 {
inline constexpr uint32_t ScreenRectCallBlock=0x005dbb88u;
inline constexpr uint32_t ScreenRectOriginal=0x005dba46u;
inline constexpr uint32_t ScreenRectDrawReturn=0x005df040u;
inline constexpr std::array<uint8_t,8> ScreenRectCallBytes{0x50,0x8b,0xce,0xe8,0xb6,0xfe,0xff,0xff};
inline constexpr std::array<uint8_t,14> ScreenRectGetter{0x8b,0x41,0x34,0xa8,0x01,0x74,0x04,0x83,0xe0,0xfe,0xc3,0x8b,0x00,0xc3};
constexpr bool BuildScreenRectPatch(uint32_t target,std::array<uint8_t,8>& out) noexcept {
    if(!target)return false;
    auto bytes=ScreenRectCallBytes;
    const uint32_t displacement=target-(ScreenRectCallBlock+8u);
    for(unsigned i=0;i<4;++i)bytes[4+i]=uint8_t(displacement>>(8*i));
    out=bytes;return true;
}
struct ScreenRectContext {uint32_t factory{},list{};};
class ScreenRectScope {
    inline static thread_local const ScreenRectScope* current_=nullptr;
    const ScreenRectScope* previous_;
    ScreenRectContext context_;
public:
    explicit ScreenRectScope(ScreenRectContext c)noexcept:previous_(current_),context_(c){current_=this;}
    ~ScreenRectScope(){current_=previous_;}
    ScreenRectScope(const ScreenRectScope&)=delete;
    ScreenRectScope& operator=(const ScreenRectScope&)=delete;
    static bool Get(uint32_t caller,ScreenRectContext& out)noexcept {
        if(caller!=ScreenRectDrawReturn||!current_)return false;
        out=current_->context_;return true;
    }
};
struct ScreenRectWitness {
    uint32_t effect{},item{},wrapper{},renderer{},declaration{},buffer{},offset{},stride{};
    bool operator==(const ScreenRectWitness&)const noexcept=default;
};
// The original 005DBA46 material/list function submits a 4-vertex
// triangle strip through the dynamic stream at 005DF005. Read the
// exact original factory and item ABI, not the generic model factory.
template<class Reader>
bool ReadScreenRectWitness(Reader&& read,const ScreenRectContext& c,uint32_t device,
                           uint32_t type,uint32_t start,uint32_t primitives,ScreenRectWitness& out){
    if(type!=5||start||primitives!=2||device<0x10000u)return false;
    auto word=[&](uint32_t a,uint32_t off,uint32_t& value){
        return a>=0x10000u&&a<=0xfffffffcu&&off<=0xfffffffcu-a&&read(a+off,&value,4);
    };
    auto capture=[&](ScreenRectWitness& w){
        uint32_t factory=0,vt=0,cls=0,mode=0,kind=0,node=0,owner=0,fn=0,tag=0,
            root=0,dev=0,decl=0,buffer=0,pt=0,np=0,declStride=0;
        std::array<uint8_t,14> getter{};
        if(!word(0x0088af34u,0,factory)||factory!=c.factory||
           !word(factory,0,vt)||vt!=0x008024ccu||
           !word(vt,0x10,fn)||fn!=0x005dbb4du||
           !word(factory,0xc,kind)||kind!=0x204u||
           !word(factory,0x10,mode)||mode!=3||
           !word(factory,0x18,cls)||cls!=0xdc906809u||
           !word(factory,0x30,w.effect)||w.effect<0x10000u||
           !word(c.list,0,node)||!word(node,0xc,w.item)||
           !word(w.item,0,vt)||vt!=0x00802490u||
           !word(w.item,0x2c,owner)||owner!=factory||
           !word(vt,0x30,fn)||fn!=0x0058d52bu||
           !read(fn,getter.data(),getter.size())||getter!=ScreenRectGetter||
           !word(w.item,0x34,tag))return false;
        if(tag&1u)w.wrapper=tag&~1u;
        else if(!word(tag,0,w.wrapper))return false;
        if(w.wrapper<0x10000u||w.wrapper>0xfffffff4u||(w.wrapper&3u))return false;
        if(!word(0x0085b1a0u,0,root)||!word(root,0x380,w.renderer)||
           !word(w.renderer,0,dev)||dev!=device||
           !word(w.renderer,0xc,decl)||factory>0xffffff33u||decl!=factory+0xc4u||
           !word(decl,4,w.declaration)||w.declaration<0x10000u||
           !word(decl,8,declStride)||declStride!=12||
           !word(w.renderer,0x18,w.stride)||w.stride!=12||
           !word(w.renderer,0x1c,buffer)||!word(buffer,4,w.buffer)||w.buffer<0x10000u||
           !word(w.renderer,0x20,pt)||pt!=type||!word(w.renderer,0x24,np)||np!=primitives||
           !word(w.renderer,0x28,w.stride)||w.stride!=12||
           !word(w.renderer,0x2c,w.offset)||w.offset>0xffffffcfu)return false;
        return true;
    };
    ScreenRectWitness first{},second{};
    if(!capture(first)||!capture(second)||first!=second)return false;
    out=first;return true;
}
}
