#pragma once
#include <cstdint>
#include <optional>

namespace hulk::xex6534 {
// Checked native user-pointer size; do not narrow a product before validating it.
// Keep the original byte stride, including non-dword strides, until the caller
// has an independently proven stricter ABI requirement.
constexpr std::optional<uint32_t> PlanVertexBytes(uint32_t vertices, uint32_t stride) noexcept {
    const uint64_t bytes = uint64_t(vertices) * stride;
    if (!bytes || bytes > UINT32_MAX) return {};
    return uint32_t(bytes);
}
constexpr bool ValidVertexRange(uint32_t address, uint32_t bytes) noexcept {
    return address && bytes && uint64_t(address) + bytes <= 0x100000000ull;
}
// USA 8288D950 allocates count*stride bytes, independently of base vertex.
// The wrapper 8288DE90 copies vertices from source+min*stride, then passes
// -min as the base. The two output pointers are index then vertex in ABI.
struct IndexedRoom {
    uint32_t vertex_bytes, index_offset, index_bytes, total_bytes;
    bool index32;
    uint32_t index_endian;
};
constexpr std::optional<IndexedRoom> PlanIndexedRoom(uint32_t vertices,
        uint32_t stride, uint32_t indices, uint32_t format) noexcept {
    if (!vertices || !stride || !indices || (stride & 3u)) return {};
    const bool index32 = (format & 4u) != 0;
    const uint64_t v = uint64_t(vertices) * stride;
    const uint64_t i = uint64_t(indices) * (index32 ? 4u : 2u);
    if (v > UINT32_MAX || i > UINT32_MAX) return {};
    const uint64_t at = (v + 15u) & ~uint64_t(15u);
    // Source copies padded index dwords; the native draw consumes exactly
    // count indices. The allocation nevertheless has room for that padding.
    const uint64_t total = at + ((i + 3u) & ~uint64_t(3u));
    if (total > UINT32_MAX) return {};
    return IndexedRoom{uint32_t(v), uint32_t(at), uint32_t(i), uint32_t(total), index32, format & 3u};
}
struct IndexedUp {
    IndexedRoom room;
    uint32_t vertex_address;
    int32_t base_vertex;
};
constexpr std::optional<IndexedUp> PlanIndexedUp(uint32_t minimum,
        uint32_t vertices, uint32_t stride, uint32_t indices, uint32_t format,
        uint32_t vertex_address, uint32_t index_address) noexcept {
    const auto room = PlanIndexedRoom(vertices, stride, indices, format);
    if (!room || !vertex_address || !index_address || minimum > 0x80000000u) return {};
    const uint64_t start = uint64_t(vertex_address) + uint64_t(minimum) * stride;
    if (start > UINT32_MAX || start + room->vertex_bytes > 0x100000000ull ||
        uint64_t(index_address) + room->index_bytes > 0x100000000ull) return {};
    return IndexedUp{*room, uint32_t(start), int32_t(-int64_t(minimum))};
}
} // namespace hulk::xex6534
