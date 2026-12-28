#include "../src/sdk/hulk_6534_indexed_up.h"
#include <cassert>
#include <iostream>
#include <random>
using namespace hulk::xex6534;
int main() {
    std::mt19937 rnd(6534);
    for (unsigned j=0;j<100000;j++) {
        const uint32_t min=rnd()%1024u, n=1+rnd()%2048u, stride=4*(1+rnd()%64u),
            count=1+rnd()%10000u, format=rnd()%8u;
        const auto p=PlanIndexedUp(min,n,stride,count,format,0x100000u,0x2000000u);
        assert(p);
        assert(p->vertex_address==0x100000u+min*stride);
        assert(p->base_vertex==-int32_t(min));
        assert(p->room.vertex_bytes==n*stride);
        assert(p->room.index_bytes==count*((format&4u)?4u:2u));
        assert(p->room.index_offset%16==0 && p->room.index_offset>=p->room.vertex_bytes && p->room.index_offset-p->room.vertex_bytes<16);
        assert(p->room.total_bytes-p->room.index_offset==(p->room.index_bytes+3u)/4u*4u);
        assert(p->room.index_endian==(format%4u));
        assert(p->room.index32==bool(format&4u));
        // The vertex address observed by the shader remains identical:
        // original input address + index*stride, versus sliced stream and base=-min.
        for (uint32_t index:{min,min+n-1u}) {
            const uint64_t original=0x100000ull+uint64_t(index)*stride;
            const uint64_t native=uint64_t(p->vertex_address)+uint64_t(int64_t(index)+p->base_vertex)*stride;
            assert(original==native);
        }
    }
    assert(!PlanIndexedRoom(0,4,1,1));
    assert(!PlanIndexedRoom(1,3,1,1));
    assert(!PlanIndexedRoom(0xffffffffu,4,1,1));
    assert(!PlanIndexedRoom(1,4,0xffffffffu,6));
    assert(!PlanIndexedRoom(0x3fffffffu,4,1,1));
    assert(!PlanIndexedUp(1,1,4,1,1,0xfffffffcu,1));
    assert(!PlanIndexedUp(0,1,4,2,6,1,0xfffffffcu));
    assert(!PlanIndexedUp(0,1,4,1,1,0,1));
    assert(!PlanIndexedUp(0,1,4,1,1,1,0));
    std::cout<<"100000 indexed UP plans, 200000 address identities, 9 rejected invalid plans passed\n";
}
