#pragma once
#include <atomic>
#include <bitset>
#include <cstddef>
#include <optional>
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
// Title-thread ledger: the SDK backends index their physical query slots
// modulo Capacity. Never assign two live guest queries to the same slot.
// The caller holds g_lock around allocation, native Begin/End and Release.
template<size_t Capacity>
class OcclusionSlots {
    static_assert(Capacity > 0 && Capacity <= UINT32_MAX);
public:
    struct Lease { uint32_t slot; uint64_t generation; bool open; };
    std::optional<Lease> Find(uint32_t query) const {
        const auto it = entries_.find(query);
        return it == entries_.end() ? std::nullopt : std::optional<Lease>{it->second};
    }
    std::optional<Lease> Begin(uint32_t query) {
        if (!query || generation_ == UINT64_MAX) return {};
        auto it = entries_.find(query);
        if (it != entries_.end()) {
            it->second.generation = ++generation_;
            it->second.open = true;
            return it->second;
        }
        if (used_.all()) return {};
        size_t slot = 0;
        while (used_.test(slot)) ++slot;
        const Lease lease{uint32_t(slot), generation_ + 1u, true};
        entries_.emplace(query, lease);
        used_.set(slot);
        generation_ = lease.generation;
        return lease;
    }
    std::optional<Lease> End(uint32_t query) {
        const auto it = entries_.find(query);
        if (it == entries_.end()) return {};
        it->second.open = false;
        return it->second;
    }
    std::optional<Lease> Release(uint32_t query, const Lease& observed) {
        const auto it = entries_.find(query);
        if (it == entries_.end() || it->second.slot != observed.slot ||
            it->second.generation != observed.generation) return {};
        const auto lease = it->second;
        used_.reset(lease.slot);
        entries_.erase(it);
        return lease;
    }
private:
    std::unordered_map<uint32_t, Lease> entries_;
    std::bitset<Capacity> used_;
    uint64_t generation_ = 0;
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
