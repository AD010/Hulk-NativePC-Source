#pragma once

#include "eor_dataset_document.h"
#include "eor_havok_dataset_entry.h"
#include "eor_havok_native_object_sidecars.h"
#include "eor_havok_native_packfile_image.h"
#include "eor_havok_packfile.h"

#include <cstdint>
#include <optional>
#include <string>
#include <array>
#include <vector>

namespace hulk::eor::havok {

struct NativeDatasetHavokImage final {
    DatasetPackfileKind kind = DatasetPackfileKind::Havok;
    std::string resource_name;
    std::array<std::uint16_t, 3> version_chain{};
    bool has_allocated_packfile_flag = false;
    bool allocated_packfile = false;
    std::optional<OriginalMoppResource> original_mopp;
    // Portable source-finish plans; these are not solver-ready Havok objects.
    std::vector<NativeHavokObjectSidecarPlan> object_sidecar_plans;
    NativeHavokPackfileImage image;
};

// Resolve a nested record by its exact source group and resource ID, decode
// its bounded owner envelope, then admit its unchanged Xbox packfile into the
// native x64 serialized-image store and derive verified portable source-finish
// plans. The caller owns persistent cylinder-finish state and synchronizes
// concurrent calls that share it. This does not construct solver objects.
[[nodiscard]] NativeDatasetHavokImage LoadDatasetHavokImageFromDocument(
    const dataset::OwnedDatasetDocument& document,
    std::uint32_t embedded_resource_hash,
    DatasetPackfileKind kind,
    NativeHavokStore& store,
    NativeHavokCylinderFinishState& cylinder_finish_state,
    const DatasetPackfileLimits& envelope_limits = {});

} // namespace hulk::eor::havok
