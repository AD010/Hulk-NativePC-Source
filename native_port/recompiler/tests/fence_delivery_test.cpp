#include "../src/sdk/hulk_6534_fence_delivery.h"
#include <cassert>
#include <cstdint>
#include <iostream>
using hulk::xex6534::FenceDelivery;
int main() {
    uint64_t cases=0;
    for (unsigned mask=0;mask<65536;++mask) {
        FenceDelivery delivery;
        unsigned waits=0,publishes=0;
        bool failed=false;
        for (unsigned i=0;i<16;++i) {
            const bool ready=bool(mask & (1u<<i));
            bool waited=false;
            const auto result=delivery.Deliver([&]{assert(!failed);waited=true;++waits;return ready;},
                [&]{assert(waited && ready && !delivery.Failed());++publishes;});
            assert(result==(!failed && ready));
            assert(waited==!failed);
            failed=failed||!ready;
            assert(delivery.Failed()==failed);
            assert(waits==publishes+unsigned(failed));
            ++cases;
        }
    }
    std::cout<<cases<<" ordered fence delivery transitions passed\n";
}
