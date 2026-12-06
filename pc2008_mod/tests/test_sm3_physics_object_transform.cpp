#include "Sm3PhysicsObjectTransform.h"
#include <cassert>
#include <cfenv>
#include <iostream>
#include <limits>
#include <random>

using namespace hulkpc::sm3;
static uint32_t Bits(float x){return std::bit_cast<uint32_t>(x);}
int main(){
    assert(std::fesetround(FE_TONEAREST)==0);
    PhysicsObjectMatrix source{},out{};
    for(unsigned i=0;i<16;++i)source[i]=Bits(float(i+1));
    source[15]=Bits(-0.0f);
    assert(BuildPhysicsObjectTransform(source,Bits(1.0f),out)&&out==source);
    assert(BuildPhysicsObjectTransform(source,Bits(2.0f),out));
    for(unsigned i=0;i<16;++i)assert(out[i]==(i<12&&i%4!=3?Bits(float(i+1)*2):source[i]));
    auto copy=source;
    assert(BuildPhysicsObjectTransform(copy,Bits(-2.0f),copy));
    for(unsigned i=0;i<16;++i)assert(copy[i]==(i<12&&i%4!=3?Bits(-float(i+1)*2):source[i]));
    const auto saved=out;
    assert(!BuildPhysicsObjectTransform(source,0x7fc00000u,out)&&out==saved);
    auto malformed=source;malformed[15]=0x7f800000u;
    assert(!BuildPhysicsObjectTransform(malformed,Bits(1),out)&&out==saved);
    malformed=source;malformed[10]=Bits(std::numeric_limits<float>::max());
    assert(!BuildPhysicsObjectTransform(malformed,Bits(2),out)&&out==saved);
    std::mt19937 rng(0x602400u);
    unsigned accepted=0,rejected=0;
    for(unsigned k=0;k<100000;++k){
        // Finite arbitrary IEEE bit patterns (including subnormals).
        auto word=[&](){uint32_t w=static_cast<uint32_t>(rng());return (w&0x7f800000u)==0x7f800000u?w^0x00800000u:w;};
        for(auto& v:source)v=word();
        const auto scale=word();auto expected=source;bool finite=true;
        // Binary64 product of two binary32 operands is exact, including
        // their subnormal range. Round once back to binary32.
        for(unsigned i:{0u,1u,2u,4u,5u,6u,8u,9u,10u}){
            const float v=static_cast<float>(double(std::bit_cast<float>(source[i]))*double(std::bit_cast<float>(scale)));
            finite&=std::isfinite(v);expected[i]=Bits(v);
        }
        const auto prior=out;
        assert(BuildPhysicsObjectTransform(source,scale,out)==finite);
        if(finite){assert(out==expected);++accepted;}else{assert(out==prior);++rejected;}
    }
    std::cout<<accepted<<" accepted, "<<rejected<<" overflow rejected\n";
}
