#include "../src/sdk/hulk_6534_query_samples.h"
#include <cassert>
#include <iostream>
#include <random>
using namespace hulk::xex6534;
int main() {
    std::mt19937_64 rng(6534);
    for (unsigned i=0;i<100000;++i) {
        const uint64_t n = (i & 1u) ? rng() : rng() % 1000000u,
                       next = (i & 2u) ? rng() : rng() % 1000000u;
        Sample slot = std::make_shared<QuerySample>(QuerySample{0, 5, {}});
        std::vector<Sample> first{slot}, second{slot};
        unsigned calls=0; bool available=false;
        auto read=[&](uint32_t s)->std::optional<uint64_t>{assert(s==0);++calls;return available?std::optional<uint64_t>{n}:std::nullopt;};
        assert(!Reusable(slot,4,read) && calls==0);
        assert(!Sum(first,4,read) && calls==0);
        assert(!Reusable(slot,5,read) && calls==1);
        available=true;
        assert(Reusable(slot,5,read) && calls==2);
        slot=std::make_shared<QuerySample>(QuerySample{0,6,{}});
        auto newer=[&](uint32_t s)->std::optional<uint64_t>{assert(s==0);++calls;return next;};
        assert(Sum(first,6,newer)==std::min<uint64_t>(n,UINT32_MAX));
        assert(Sum(second,6,newer)==std::min<uint64_t>(n,UINT32_MAX));
        assert(calls==2);
        assert(Reusable(slot,6,newer) && calls==2);
        second.push_back(slot);
        assert(Sum(second,6,newer)==std::min<uint64_t>(UINT32_MAX,std::min<uint64_t>(n,UINT32_MAX)+std::min<uint64_t>(next,UINT32_MAX)));
        assert(calls==3);
    }
    Sample zero=std::make_shared<QuerySample>(QuerySample{2,1,{}});
    unsigned calls=0;
    auto read=[&](uint32_t)->std::optional<uint64_t>{++calls;return 0;};
    assert(Sum({zero},1,read)==0 && Sum({zero},1,read)==0 && calls==1);
    Sample a=std::make_shared<QuerySample>(QuerySample{3,7,{}});
    Sample b=std::make_shared<QuerySample>(QuerySample{4,8,{}});
    auto partial=[](uint32_t s)->std::optional<uint64_t>{return s==3?std::optional<uint64_t>{17}:std::nullopt;};
    assert(!Sum({a,b},8,partial) && a->count==17 && !b->count);
    auto retry=[](uint32_t s)->std::optional<uint64_t>{assert(s==4);return 23;};
    assert(Sum({a,b},8,retry)==40);
    std::cout<<"100000 slot reuse scenarios and two additional sample cases passed\n";
}
