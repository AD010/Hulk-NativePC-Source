#include "../src/sdk/hulk_6534_event.h"
#include <cassert>
#include <iostream>
#include <thread>
using namespace hulk::xex6534;
int main() {
    unsigned cases = 0;
    for (auto status : {EventStatus::Pending, EventStatus::Complete, EventStatus::Failed})
        for (uint32_t size : {0u, 1u, 3u, 4u, 8u, 16u, UINT32_MAX})
            for (uint32_t address : {0u, 1u, 4u, 0x1000u, 0xfffffffcu, 0xfffffffeu}) {
                const auto r = ReadEvent(status, address, size);
                const bool valid = size >= 4 && address && !(address % 4);
                assert(r.write == (valid && status != EventStatus::Failed));
                const auto expected = !valid ? 0x8876086cu : status == EventStatus::Failed ? 0x88760868u : status == EventStatus::Complete ? 0u : 1u;
                assert(r.result == expected);
                if (r.write) assert(r.value == 1u);
                ++cases;
            }
    EventTable table;
    for (uint32_t i = 0; i < 100000; ++i) {
        const uint32_t address = 4u * (1u + i % 128u);
        assert(!table.Find(address));
        auto old = table.Issue(address);
        auto fresh = table.Issue(address);
        old->Finish(true);
        table.Release(address, old);
        assert(table.Find(address) == fresh && fresh->Status() == EventStatus::Pending);
        fresh->Finish((i & 1u) != 0);
        fresh->Finish((i & 1u) == 0);
        assert(fresh->Status() == ((i & 1u) ? EventStatus::Complete : EventStatus::Failed));
        table.Release(address, fresh);
        assert(!table.Find(address));
        ++cases;
    }
    for (unsigned i = 0; i < 128; ++i) {
        auto ticket = table.Issue(4u);
        std::thread worker([ticket] { ticket->Finish(true); });
        while (ticket->Status() == EventStatus::Pending) std::this_thread::yield();
        assert(ticket->Status() == EventStatus::Complete);
        worker.join();
        table.Release(4u, ticket);
        ++cases;
    }
    std::cout << cases << " event-query ABI, generation and publication scenarios passed\n";
}
