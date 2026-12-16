#include "../src/sdk/hulk_6534_indexed_up.h"
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <random>
using namespace hulk::xex6534;
static void Check(bool ok){if(!ok)std::abort();}
int main(){
    constexpr uint32_t edges[]={0,1,2,3,4,65535,65536,0x7fffffffu,0x80000000u,0xfffffffeu,0xffffffffu};
    unsigned cases=0;
    auto test=[&](uint32_t count,uint32_t stride,uint32_t addr){
        // Independent division oracle; no overflowing multiplication.
        const bool expected=count && stride && count<=UINT32_MAX/stride;
        const auto bytes=PlanVertexBytes(count,stride);
        Check(bool(bytes)==expected);
        if(bytes){Check(*bytes/stride==count && *bytes%stride==0);}
        const uint32_t length=bytes.value_or(0);
        const bool range=addr && length && length-1u<=UINT32_MAX-addr;
        Check(ValidVertexRange(addr,length)==range);
        ++cases;
    };
    for(auto c:edges)for(auto s:edges)for(auto a:edges)test(c,s,a);
    std::mt19937 rnd(6534);
    for(unsigned i=0;i<200000;++i){
        const uint32_t c=uint32_t(rnd()),s=uint32_t(rnd()),a=uint32_t(rnd());
        test(c,s,a);test(c&0xffffu,s&0xffffu,a);
        test(1,s,a);test(c,1,a);
    }
    std::cout<<cases<<" vertex UP size and guest range cases passed\n";
}
