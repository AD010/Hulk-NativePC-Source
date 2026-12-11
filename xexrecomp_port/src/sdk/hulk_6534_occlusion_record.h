#pragma once

#include <array>
#include <cstdint>
#include <span>

namespace hulk::xex6534 {

// One USA XDK 6534 occlusion-query tile result occupies 0x40 bytes.
// The caller supplies the 16 words after applying the byte-order
// normalization performed by the original PPC lwbrx/byte-swap loads.
struct OcclusionTileRecord {
    std::array<std::uint32_t, 16> words{};
};

// D3DQuery_GetData(type 9) writes one DWORD for the normal result and,
// when the caller supplies at least 16 bytes, three additional DWORDs.
struct ExtendedOcclusionRecord {
    std::array<std::uint32_t, 4> words{};
};

static_assert(sizeof(OcclusionTileRecord) == 0x40);
static_assert(sizeof(ExtendedOcclusionRecord) == 0x10);

constexpr bool HasExtendedOcclusionRecord(std::uint32_t byte_count) noexcept {
    return byte_count >= sizeof(ExtendedOcclusionRecord);
}

// Reproduces the accumulator expressions in USA PPC 0x82882618 onward.
// Each entry in words[] corresponds to one DWORD at tile offset index*4.
// Arithmetic intentionally wraps modulo 2^32, as PPC add/sub instructions do.
//
// word[0] += +0x10 +0x14 -0x30 -0x34
// word[1] += +0x0C +0x08 -0x28 -0x2C
// word[2] += +0x1C +0x18 -0x38 -0x3C
// word[3] += +0x04 +0x1C -0x20 -0x24
//
// This computes the CPU-side reduction only. It does not allocate or read
// the original GPU query pages, perform cache invalidation, track the
// query fence, or replace the host renderer's occlusion-query lifecycle.
constexpr ExtendedOcclusionRecord AccumulateOcclusionTiles(
    std::span<const OcclusionTileRecord> tiles) noexcept {
    ExtendedOcclusionRecord result{};
    for (const auto& tile : tiles) {
        const auto& w = tile.words;
        result.words[0] += w[4] + w[5] - w[12] - w[13];
        result.words[1] += w[3] + w[2] - w[10] - w[11];
        result.words[2] += w[7] + w[6] - w[14] - w[15];
        result.words[3] += w[1] + w[7] - w[8] - w[9];
    }
    return result;
}

} // namespace hulk::xex6534
