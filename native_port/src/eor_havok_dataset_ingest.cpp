#include "eor_havok_dataset_ingest.h"

#include <algorithm>
#include <stdexcept>
#include <string_view>
#include <utility>

namespace hulk::eor::havok {

NativeDatasetHavokImage LoadDatasetHavokImageFromDocument(
    const dataset::OwnedDatasetDocument& document,
    std::uint32_t embedded_resource_hash,
    DatasetPackfileKind kind,
    NativeHavokStore& store,
    NativeHavokCylinderFinishState& cylinder_finish_state,
    const DatasetPackfileLimits& envelope_limits) {
    if (kind != DatasetPackfileKind::Havok &&
        kind != DatasetPackfileKind::HavokMopp)
        throw std::invalid_argument("Unsupported original USA Havok group kind");
    if (!embedded_resource_hash)
        throw std::invalid_argument("Embedded Havok resource ID must be nonzero");

    const std::string_view group_name = kind == DatasetPackfileKind::Havok
        ? "Havoks" : "HavokMopps";
    const auto group = std::find_if(
        document.groups.begin(), document.groups.end(),
        [&](const dataset::Group& candidate) {
            return candidate.name == group_name;
        });
    if (group == document.groups.end())
        throw std::out_of_range("Requested Havok group is absent from this Dataset resource");
    const auto record = std::find_if(
        group->records.begin(), group->records.end(),
        [&](const dataset::Record& candidate) {
            return candidate.resource_id == embedded_resource_hash;
        });
    if (record == group->records.end())
        throw std::out_of_range("Embedded Havok resource ID is absent from the selected group");

    // The original MOPP verifier consumes the complete nested owner body
    // (name\0 + big-endian size + packfile); the snapshot store below needs
    // only the exact extracted packfile payload.
    const auto body = document.BodyBytes(*record);
    auto envelope = DecodeDatasetPackfileEnvelope(body, kind, envelope_limits);
    std::optional<OriginalMoppResource> original_mopp;
    if (kind == DatasetPackfileKind::HavokMopp) {
        original_mopp = DecodeOriginalMopp(
            body, embedded_resource_hash, Platform::Xbox360);
    }
    auto image = store.Load(
        envelope.packfile_bytes, embedded_resource_hash, Platform::Xbox360);

    // The source cylinder finish uses one process/world-persistent global.
    // Plan against a private copy so rejection of any later object cannot
    // publish a partially updated coefficient to the caller.
    auto next_cylinder_finish_state = cylinder_finish_state;
    auto object_sidecar_plans = BuildNativeHavokObjectSidecarPlans(
        image, next_cylinder_finish_state);

    NativeDatasetHavokImage result;
    result.kind = envelope.kind;
    result.resource_name = std::move(envelope.resource_name);
    result.version_chain = envelope.version_chain;
    result.has_allocated_packfile_flag = envelope.has_allocated_packfile_flag;
    result.allocated_packfile = envelope.allocated_packfile;
    result.original_mopp = std::move(original_mopp);
    result.object_sidecar_plans = std::move(object_sidecar_plans);
    result.image = std::move(image);

    // Commit caller-visible source-global state only after the image, MOPP
    // snapshot and all sidecar plans have been constructed successfully.
    cylinder_finish_state = next_cylinder_finish_state;
    return result;
}

} // namespace hulk::eor::havok
