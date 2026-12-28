#include "eor_original_blend.h"
#include <array>
#include <cassert>
#include <cstdint>
#include <iostream>
struct Key {std::array<uint32_t,4> blend{};};
static uint32_t ReadBlend(const Key& k,uint32_t i){
#include "assignment.inc"
    return b;
}
int main(){
    constexpr std::array<uint32_t,32> expected{
        0,1,2,3,6,7,6,7,10,11,10,11,12,13,14,15,
        1,17,18,19,20,21,22,23,24,25,26,27,28,29,30,31};
    constexpr uint32_t mask=(31u<<16u)|(31u<<24u);
    uint64_t cases=0;
    for(uint32_t src=0;src<32;++src)
        for(uint32_t dst=0;dst<32;++dst)
            for(uint32_t op=0;op<8;++op){
                Key k{{0u,1u,0x0106u,0xffffu}};
                for(auto& word:k.blend)word|=(src<<16u)|(op<<21u)|(dst<<24u)|0xe0000000u;
                for(uint32_t i=0;i<k.blend.size();++i){
                    const auto b=ReadBlend(k,i);
                    assert((b&~mask)==(k.blend[i]&~mask));
                    assert(((b>>16u)&31u)==expected[src]);
                    assert(((b>>24u)&31u)==expected[dst]);
                    assert(::hulk::eor::xdk::CanonicalOriginalAlphaBlend(b)==b);
                    ++cases;
                }
            }
    std::cout<<cases<<" direct SDK alpha blend register cases passed\n";
}
