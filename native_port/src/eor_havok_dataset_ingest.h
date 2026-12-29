#pragma once

#include "eor_dataset_document.h"
#include "eor_havok_dataset_entry.h"
#include "eor_havok_native_packfile_image.h"
#include "eor_havok_packfile.h"

#include <cstdint>
#include <optional>
#include <string>
#include <array>

namespace hulk::eor::havok {

struct NativeDatasetHavokImage final {
    DatasetPackfileKind kind = DatasetPackfileKind::Havok;
    std::string resource_name;
    std::array<std::uint16_t, 3> version_chain{};
    bool has_allocated_packfile_flag = false;
    bool allocated_packfile = false;
    std::optional<OriginalMoppResource> original_mopp;
    NativeHavokPackfileImage image;
};

// Resolve a nested record by its exact source group and resource ID, decode
// its bounded owner envelope, then admit its unchanged Xbox packfile into the
// native x64 serialized-image store. This does not construct solver objects.
[[nodiscard]] NativeDatasetHavokImage LoadDatasetHavokImageFromDocument(
    const dataset::OwnedDatasetDocument& document,
    std::uint32_t embedded_resource_hash,
    DatasetPackfileKind kind,
    NativeHavokStore& store,
    const DatasetPackfileLimits& envelope_limits = {});

} // namespace hulk::eor::havok
