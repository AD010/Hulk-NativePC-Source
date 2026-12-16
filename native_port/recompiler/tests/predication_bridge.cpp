#include "../src/sdk/hulk_6534_predication.h"
#include <cstdlib>
extern "C" int run(const uint32_t* x, uint32_t* out) {
    unsigned n=0;
    auto r8=[&](uint32_t a)->uint8_t{if(a==0x2abc)return x[0];if(a==0x2f9b)return x[1];std::abort();};
    auto r32=[&](uint32_t a)->uint32_t{if(a>=0x3098&&a<=0x30a8)return x[3+(a-0x3098)/4];if(a>=0x31b8&&a<=0x31c8)return x[8+(a-0x31b8)/4];std::abort();};
    auto store=[&](uint32_t a,uint32_t v){out[n++]=a;out[n++]=v;};
    hulk::xex6534::SetPredication(0,x[2],r8,r32,store,store);
    return n/2;
}
