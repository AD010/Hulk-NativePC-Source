#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <vector>
namespace hulk::eor::havok {
enum class DatasetPackfileKind : std::uint8_t { Havok = 0, HavokMopp = 1 };
struct DatasetPackfileLimits {
    std::size_t max_name_bytes = 1024u;
    std::size_t max_packfile_bytes = 64u * 1024u * 1024u;
};
struct DatasetPackfileEnvelope final {
    DatasetPackfileKind kind = DatasetPackfileKind::Havok;
    std::string resource_name;
    std::array<std::uint16_t, 3> version_chain{};
    bool has_allocated_packfile_flag = false;
    bool allocated_packfile = false;
    std::vector<std::byte> packfile_bytes;
};
// USA 82609508 (Havoks) / 82687880 (HavokMopps). The supported USA
// corpus uses version chain 0,0,0. The packfile payload is copied verbatim.
[[nodiscard]] DatasetPackfileEnvelope DecodeDatasetPackfileEnvelope(
    std::span<const std::byte> body,
    DatasetPackfileKind kind,
    const DatasetPackfileLimits& limits = {});
} // namespace hulk::eor::havok
