#include "Sm3VerifiedProgramCache.h"
#include <cassert>
#include <stdexcept>
using namespace hulkpc::sm3;
int main(){
    VerifiedProgramCache<uint32_t,2> cache;
    unsigned calls=0;
    auto load=[&](uint32_t i,auto& v){++calls;v={0xfffe0300u,i,0xffffu};return true;};
    const auto* first=cache.Get(1,load);assert(first&&(*first)[1]==1&&calls==1);
    assert(cache.Get(1,load)==first&&calls==1);
    assert(cache.Get(2,load)&&cache.Size()==2&&calls==2);
    assert(cache.Get(1,load)==first&&calls==2);
    assert(cache.Get(3,load)&&cache.Size()==2&&calls==3);
    assert(cache.Get(2,load)&&calls==4); // 2 was least recently used.
    auto invalid=[](uint32_t,auto& v){v={1,2,3};return false;};
    assert(!cache.Get(4,invalid)&&cache.Size()==2);
    auto oversized=[](uint32_t,auto& v){v.resize(131073);return true;};
    assert(!cache.Get(4,oversized)&&cache.Size()==2);
    auto small=[](uint32_t,auto& v){v={1,2};return true;};
    assert(!cache.Get(4,small)&&cache.Size()==2);
    try{cache.Get(4,[](uint32_t,auto&)->bool{throw std::runtime_error("load");});assert(false);}catch(const std::runtime_error&){}
    assert(cache.Size()==2);
    cache.Clear();assert(cache.Size()==0);
    assert(cache.Get(1,load)&&calls==5);
    for(unsigned i=0;i<10000;++i){const auto* v=cache.Get(i,load);assert(v&&(*v)[1]==i&&cache.Size()<=2);}
}
