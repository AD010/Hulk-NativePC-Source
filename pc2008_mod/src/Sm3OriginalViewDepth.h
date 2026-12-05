#pragma once
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
namespace hulkpc::sm3 {
struct OriginalViewDepth {
    std::array<uint32_t,4> nearFar{},projDepth{};
    bool operator==(const OriginalViewDepth&)const noexcept=default;
};
// USA 82634ae0..82634b3c: fsubs, fdivs, fmuls.
// The last ProjDepth lane multiplies the already rounded reciprocal,
// NOT an independent division as in the original x86 producer.
// Explicit binary32 storage prevents fusion or excess precision.
inline bool BuildOriginalViewDepth(float n,float f,float a,float b,OriginalViewDepth& out) noexcept {
    if(!std::isnormal(n)||!std::isnormal(f)||!std::isfinite(a)||!std::isnormal(b)||
       !(n>0&&f>n))return false;
    volatile float delta=f-n;
    if(!std::isnormal(delta))return false;
    volatile float invDelta=1.0f/delta,invB=1.0f/b;
    volatile float ratio=invB*a;
    if(!std::isnormal(invDelta)||!std::isnormal(invB)||!std::isfinite(ratio))return false;
    const auto bits=[](float x){return std::bit_cast<uint32_t>(x);};
    out={{bits(n),bits(f),bits(delta),bits(invDelta)},
         {bits(a),bits(b),bits(invB),bits(ratio)}};
    return true;
}
// Retail x86 005c30dc..005c3167 stores the original inputs and uses
// x87 division. Admit the CPU snapshot only if it is consistent with
// either a single-precision or higher-precision x87 subtraction.
// The final projection lane MUST be the direct x86 division.
// This checks the producer's algebra, not independent view identity.
template<class Snapshot>
bool TranslateOriginalViewDepth(const Snapshot& first,const Snapshot& second,
                                Snapshot& witnessed) noexcept {
    if(first.valid[15]!=1||first.valid[16]!=1||second.valid[15]!=1||second.valid[16]!=1||
       first.slots[15]!=second.slots[15]||first.slots[16]!=second.slots[16])return false;
    const auto& nf=first.slots[15];const auto& pd=first.slots[16];
    auto f=[](uint32_t v){return std::bit_cast<float>(v);};
    auto bits=[](float v){return std::bit_cast<uint32_t>(v);};
    const float n=f(nf[0]),far=f(nf[1]),a=f(pd[0]),b=f(pd[1]);
    OriginalViewDepth source;
    if(!BuildOriginalViewDepth(n,far,a,b,source))return false;
    const double delta=double(far)-double(n);
    const float reciprocal=static_cast<float>(1.0/delta);
    const float quotient=static_cast<float>(double(a)/double(b));
    if(nf[2]!=source.nearFar[2]||
       (nf[3]!=bits(reciprocal)&&nf[3]!=source.nearFar[3])||
       pd[2]!=source.projDepth[2]||pd[3]!=bits(quotient))return false;
    // Never silently override a previously witnessed source slot.
    if((witnessed.valid[15]&&witnessed.slots[15]!=source.nearFar)||
       (witnessed.valid[16]&&witnessed.slots[16]!=source.projDepth))return false;
    witnessed.slots[15]=source.nearFar;witnessed.slots[16]=source.projDepth;
    witnessed.valid[15]=witnessed.valid[16]=1;
    return true;
}
}
