#pragma once
#include <cstdint>
#include <array>
#include <limits>

namespace hulkpc::sm3 {
struct OriginalDrawContext {uint32_t mesh,renderer,shader,item;};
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
// Recover a simple, side-effect-free native item getter without invoking its
// vtable twice. All other getter implementations are explicitly unsupported.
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
