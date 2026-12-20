#pragma once
// Offline/source-archive access only. This interface belongs to
// hulk_original_archive_compat, never to the native runtime core.
#include "eor_archive.h"
#include "eor_havok_packfile.h"
#include <filesystem>
#include <string_view>

namespace hulk::eor::havok {
OriginalMoppResource ReadIndexedMopp(
    const Index& index, const std::filesystem::path& archive,
    std::uint32_t hash, std::size_t maximum_size = 4u << 20);
TypedGraph ReadIndexedTyped(
    const Index& index, const std::filesystem::path& archive,
    std::string_view category, std::uint32_t hash,
    std::size_t maximum_size = 4u << 20);
Packfile ReadIndexed(
    const Index& index, const std::filesystem::path& archive,
    std::string_view category, std::uint32_t hash,
    std::size_t maximum_size = 4u << 20);
} // namespace hulk::eor::havok
