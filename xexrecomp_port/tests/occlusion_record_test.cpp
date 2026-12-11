#include "hulk_6534_occlusion_record.h"

#include <array>
#include <cstdint>
#include <span>

using namespace hulk::xex6534;

constexpr OcclusionTileRecord MakeTile() {
    OcclusionTileRecord tile{};
    for (std::uint32_t i = 0; i < tile.words.size(); ++i) {
        tile.words[i] = i * 10u;
    }
    return tile;
}

constexpr auto kSingle = AccumulateOcclusionTiles(
    std::array<OcclusionTileRecord, 1>{MakeTile()});
static_assert(kSingle.words[0] == 0xFFFFFF60u);
static_assert(kSingle.words[1] == 0xFFFFFF60u);
static_assert(kSingle.words[2] == 0xFFFFFF60u);
static_assert(kSingle.words[3] == 0xFFFFFF60u);

static_assert(!HasExtendedOcclusionRecord(0));
static_assert(!HasExtendedOcclusionRecord(4));
static_assert(!HasExtendedOcclusionRecord(15));
static_assert(HasExtendedOcclusionRecord(16));
static_assert(HasExtendedOcclusionRecord(24));

int main() {
    const std::array<OcclusionTileRecord, 2> two_tiles{MakeTile(), MakeTile()};
    const auto two = AccumulateOcclusionTiles(two_tiles);
    if (two.words[0] != 0xFFFFFEC0u ||
        two.words[1] != 0xFFFFFEC0u ||
        two.words[2] != 0xFFFFFEC0u ||
        two.words[3] != 0xFFFFFEC0u) {
        return 1;
    }

    std::array<OcclusionTileRecord, 1> overflow{};
    overflow[0].words[4] = 0xFFFFFFFFu;
    overflow[0].words[5] = 0xFFFFFFFFu;
    const auto wrapped = AccumulateOcclusionTiles(overflow);
    if (wrapped.words[0] != 0xFFFFFFFEu) {
        return 2;
    }

    const auto empty = AccumulateOcclusionTiles(
        std::span<const OcclusionTileRecord>{});
    if (empty.words != std::array<std::uint32_t, 4>{}) {
        return 3;
    }
    return 0;
}
