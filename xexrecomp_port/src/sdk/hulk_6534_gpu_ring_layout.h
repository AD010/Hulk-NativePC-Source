#pragma once
#include <array>
#include <cstddef>
#include <cstdint>

namespace hulk::xex6534 {

// Offset-only view of the guest XDK 6534 command-ring fields.
// The guest device is big-endian: production code must use the SDK's
// guest-memory accessors, not reinterpret_cast this view and read host values.
// Gaps are intentionally unnamed until their independent semantics are proven.
struct DeviceCommandRingView {
    std::array<std::byte, 0x30> reserved_0000{};
    std::uint32_t write;                 // device + 0x30
    std::uint32_t segment_end;           // device + 0x34
    std::uint32_t limit;                 // device + 0x38
    std::array<std::byte, 0x3A38 - 0x3C> reserved_003c{};
    std::uint32_t backing_base;          // device + 0x3A38
    std::array<std::byte, 4> reserved_3a3c{};
    std::uint32_t segment_size;          // device + 0x3A40, bytes
    std::array<std::byte, 0x0C> reserved_3a44{};
    std::uint32_t segment_start;         // device + 0x3A50
    std::uint32_t segment_cursor;        // device + 0x3A54, DWORD units
    std::uint32_t segment_cursor_limit;  // device + 0x3A58, DWORD units
};
static_assert(offsetof(DeviceCommandRingView, write) == 0x30);
static_assert(offsetof(DeviceCommandRingView, segment_end) == 0x34);
static_assert(offsetof(DeviceCommandRingView, limit) == 0x38);
static_assert(offsetof(DeviceCommandRingView, backing_base) == 0x3A38);
static_assert(offsetof(DeviceCommandRingView, segment_size) == 0x3A40);
static_assert(offsetof(DeviceCommandRingView, segment_start) == 0x3A50);
static_assert(offsetof(DeviceCommandRingView, segment_cursor) == 0x3A54);
static_assert(offsetof(DeviceCommandRingView, segment_cursor_limit) == 0x3A58);
static_assert(sizeof(DeviceCommandRingView) == 0x3A5C);
} // namespace hulk::xex6534
