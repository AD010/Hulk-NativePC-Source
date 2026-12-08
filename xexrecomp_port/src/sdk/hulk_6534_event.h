#pragma once
#include <atomic>
#include <cstdint>
#include <memory>
#include <unordered_map>

namespace hulk::xex6534 {
// CPU publication is separate from host GPU completion. A job owns only
// its generation, never guest memory or the current table entry.
enum class EventStatus : uint8_t { Pending, Complete, Failed };
class EventTicket {
    std::atomic<EventStatus> status_{EventStatus::Pending};
public:
    void Finish(bool completed) noexcept {
        auto expected = EventStatus::Pending;
        status_.compare_exchange_strong(expected,
            completed ? EventStatus::Complete : EventStatus::Failed,
            std::memory_order_release, std::memory_order_relaxed);
    }
    EventStatus Status() const noexcept { return status_.load(std::memory_order_acquire); }
};
class EventTable {
    // The caller serializes accesses with the original SDK g_lock.
    std::unordered_map<uint32_t, std::shared_ptr<EventTicket>> entries_;
public:
    using Ticket = std::shared_ptr<EventTicket>;
    Ticket Issue(uint32_t query) {
        auto ticket = std::make_shared<EventTicket>();
        entries_.insert_or_assign(query, ticket);
        return ticket;
    }
    Ticket Find(uint32_t query) const {
        const auto it = entries_.find(query);
        return it == entries_.end() ? Ticket{} : it->second;
    }
    void Release(uint32_t query, const Ticket& ticket) {
        const auto it = entries_.find(query);
        if (it != entries_.end() && it->second == ticket) entries_.erase(it);
    }
};
struct EventRead { uint32_t result; bool write; uint32_t value; };
// USA 82882994..828829C0 always writes BE32(1) for type 8,
// including while pending. Invalid output is rejected before writing.
// A host failure is deliberately distinct from a completed marker.
constexpr EventRead ReadEvent(EventStatus status, uint32_t data, uint32_t size) noexcept {
    if (size < 4 || !data || (data & 3u) || uint64_t(data) + 4 > 0x100000000ull)
        return {0x8876086Cu, false, 0}; // D3DERR_INVALIDCALL
    if (status == EventStatus::Failed) return {0x88760868u, false, 0}; // D3DERR_DEVICELOST
    return {status == EventStatus::Complete ? 0u : 1u, true, 1u};
}
}
