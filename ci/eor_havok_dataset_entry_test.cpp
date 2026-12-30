#include "eor_dataset_document.h"
#include "eor_havok_dataset_ingest.h"

#include <array>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <stdexcept>
#include <span>
#include <string_view>
#include <variant>
#include <utility>
#include <vector>

using namespace hulk::eor::dataset;
using namespace hulk::eor::havok;

namespace {

constexpr std::uint32_t kPackfileKey = 0xAABBAA11u;

void AppendBe16(std::vector<std::byte>& out, std::uint16_t value) {
    out.push_back(static_cast<std::byte>(value >> 8u));
    out.push_back(static_cast<std::byte>(value));
}
void AppendBe32(std::vector<std::byte>& out, std::uint32_t value) {
    out.push_back(static_cast<std::byte>(value >> 24u));
    out.push_back(static_cast<std::byte>(value >> 16u));
    out.push_back(static_cast<std::byte>(value >> 8u));
    out.push_back(static_cast<std::byte>(value));
}
void AppendText(std::vector<std::byte>& out, std::string_view value) {
    for (const char c : value)
        out.push_back(static_cast<std::byte>(static_cast<unsigned char>(c)));
    out.push_back(std::byte{0});
}
void MustThrow(const std::function<void()>& action) {
    bool threw = false;
    try { action(); } catch (const std::exception&) { threw = true; }
    assert(threw);
}
void Put32(std::vector<std::byte>& bytes, std::size_t offset,
           std::uint32_t value, bool big_endian) {
    for (unsigned i = 0; i < 4; ++i) {
        const unsigned shift = 8u * (big_endian ? 3u - i : i);
        bytes.at(offset + i) = static_cast<std::byte>((value >> shift) & 0xffu);
    }
}
std::vector<std::byte> MakeXboxPackfile(
    std::string_view type = "hkpBoxShape",
    std::uint32_t class_signature = 0x3444d2d5u,
    std::uint32_t serialized_extent = 0x30u,
    const std::function<void(std::span<std::byte>)>& initialize_object = {}) {
    if (type.empty() || type.size() > 26u ||
        !serialized_extent || serialized_extent > 0x10000u)
        throw std::invalid_argument("Invalid synthetic Havok class fixture");

    constexpr std::size_t marker = 29u;
    const std::size_t data_bytes =
        (8u + static_cast<std::size_t>(serialized_extent) + 15u) &
        ~std::size_t{15u};
    const auto local = static_cast<std::uint32_t>(data_bytes);
    const auto global = local + 16u;
    const auto virtuals = global + 16u;
    const auto end = virtuals + 16u;
    const auto section2_start = 240u + end;
    std::vector<std::byte> bytes(marker + section2_start + 19u);
    const auto put = [&](std::size_t offset, std::uint32_t value) {
        Put32(bytes, offset, value, true);
    };
    constexpr std::array<unsigned char, 8> magic{
        0x57, 0xe0, 0xe0, 0x57, 0x10, 0xc0, 0xc0, 0x10};
    for (std::size_t i = 0; i < magic.size(); ++i)
        bytes[marker + i] = static_cast<std::byte>(magic[i]);
    put(marker + 8u, kPackfileKey);
    put(marker + 12u, 5u);
    bytes[marker + 16u] = std::byte{4};
    bytes[marker + 17u] = std::byte{0};
    bytes[marker + 18u] = std::byte{0};
    bytes[marker + 19u] = std::byte{1};
    put(marker + 20u, 3u);
    put(marker + 24u, 1u);
    put(marker + 28u, 8u);
    put(marker + 32u, 0u);
    put(marker + 36u, 5u);
    put(marker + 208u, class_signature);
    bytes[marker + 212u] = std::byte{9};
    for (std::size_t i = 0; i < type.size(); ++i)
        bytes[marker + 213u + i] =
            static_cast<std::byte>(static_cast<unsigned char>(type[i]));
    constexpr std::string_view version = "Havok-5.1.0-r1";
    for (std::size_t i = 0; i < version.size(); ++i)
        bytes[marker + 40u + i] =
            static_cast<std::byte>(static_cast<unsigned char>(version[i]));

    const auto write_section = [&](std::size_t index, std::string_view name,
                                   std::array<std::uint32_t, 7> words) {
        const std::size_t offset = marker + 64u + index * 48u;
        for (std::size_t i = 0; i < name.size(); ++i)
            bytes[offset + i] =
                static_cast<std::byte>(static_cast<unsigned char>(name[i]));
        bytes[offset + 19u] = std::byte{0xff};
        for (std::size_t i = 0; i < words.size(); ++i)
            put(offset + 20u + i * 4u, words[i]);
    };
    write_section(0u, "__classnames__",
                  {208u, 32u, 32u, 32u, 32u, 32u, 32u});
    write_section(1u, "__data__",
                  {240u, local, global, virtuals, end, end, end});
    write_section(2u, "__types__",
                  {section2_start, 0u, 0u, 0u, 0u, 0u, 0u});

    const std::size_t data = marker + 240u;
    const std::size_t local_table = data + local;
    put(local_table, 0u);
    put(local_table + 4u, 8u);
    put(local_table + 8u, 0xffffffffu);
    put(local_table + 12u, 0xffffffffu);
    const std::size_t global_table = data + global;
    put(global_table, 4u);
    put(global_table + 4u, 1u);
    put(global_table + 8u, 8u);
    put(global_table + 12u, 0xffffffffu);
    const std::size_t virtual_table = data + virtuals;
    put(virtual_table, 8u);
    put(virtual_table + 4u, 0u);
    put(virtual_table + 8u, 5u);
    put(virtual_table + 12u, 0xffffffffu);

    if (initialize_object)
        initialize_object(
            std::span<std::byte>(bytes).subspan(data + 8u, serialized_extent));
    return bytes;
}

std::vector<std::byte> MakeHavokBody(
    std::vector<std::byte> packfile = MakeXboxPackfile()) {
    std::vector<std::byte> body;
    AppendBe16(body, 0u);
    AppendBe16(body, 0u);
    AppendBe16(body, 0u);
    AppendText(body, "synthetic_havok_owner");
    AppendBe32(body, static_cast<std::uint32_t>(packfile.size()));
    body.push_back(std::byte{1});
    body.insert(body.end(), packfile.begin(), packfile.end());
    return body;
}

void PutObjectBe32(std::span<std::byte> bytes, std::size_t offset,
                   std::uint32_t value) {
    if (offset > bytes.size() || bytes.size() - offset < 4u)
        throw std::out_of_range("Synthetic Havok member exceeds object extent");
    bytes[offset] = static_cast<std::byte>(value >> 24u);
    bytes[offset + 1u] = static_cast<std::byte>(value >> 16u);
    bytes[offset + 2u] = static_cast<std::byte>(value >> 8u);
    bytes[offset + 3u] = static_cast<std::byte>(value);
}

std::uint32_t HashResourceName(std::string_view name) {
    std::uint32_t crc = 0xffffffffu;
    for (unsigned char value : name) {
        if (value >= 'a' && value <= 'z')
            value = static_cast<unsigned char>(value - 'a' + 'A');
        crc ^= value;
        for (unsigned bit = 0; bit < 8; ++bit)
            crc = (crc >> 1u) ^ ((crc & 1u) ? 0xedb88320u : 0u);
    }
    return crc ^ 0xffffffffu;
}

void Put32(std::vector<std::byte>& bytes, std::size_t offset,
           std::uint32_t value) {
    for (unsigned i = 0; i < 4; ++i)
        bytes.at(offset + i) =
            static_cast<std::byte>((value >> (8u * (3u - i))) & 0xffu);
}

std::vector<std::byte> MakeMoppPackfile(
    std::uint32_t hash, bool valid_cylinder_then_invalid = false) {
    constexpr std::string_view name = "MOPP_FIXTURE";
    constexpr std::size_t marker = name.size() + 1u + 4u;
    constexpr std::uint32_t data = 1344u;
    constexpr std::uint32_t mesh = 0x280u;
    constexpr std::uint32_t sub = mesh + 304u;
    constexpr std::uint32_t local = sub + 80u + 64u;
    constexpr std::uint32_t global = local + 64u;
    constexpr std::uint32_t virtuals = global + 48u;
    constexpr std::uint32_t end = virtuals + 64u;
    std::vector<std::byte> bytes(marker + data + end);
    const auto put = [&](std::size_t at, std::uint32_t value) {
        Put32(bytes, at, value);
    };
    for (std::size_t i = 0; i < name.size(); ++i)
        bytes[i] = static_cast<std::byte>(static_cast<unsigned char>(name[i]));
    put(marker - 4u, data + end);
    constexpr std::array<unsigned char, 8> magic{
        0x57, 0xe0, 0xe0, 0x57, 0x10, 0xc0, 0xc0, 0x10};
    for (std::size_t i = 0; i < magic.size(); ++i)
        bytes[marker + i] = static_cast<std::byte>(magic[i]);
    put(marker + 8u, hash);
    put(marker + 12u, 5u);
    bytes[marker + 16u] = std::byte{4};
    bytes[marker + 17u] = std::byte{0};
    bytes[marker + 19u] = std::byte{1};
    put(marker + 20u, 3u);
    put(marker + 24u, 1u);
    put(marker + 36u, 446u);
    constexpr std::string_view version = "Havok-5.1.0-r1";
    for (std::size_t i = 0; i < version.size(); ++i)
        bytes[marker + 40u + i] =
            static_cast<std::byte>(static_cast<unsigned char>(version[i]));
    const auto section = [&](std::size_t index, std::string_view tag,
                             std::array<std::uint32_t, 7> words) {
        const std::size_t pos = marker + 64u + 48u * index;
        for (std::size_t i = 0; i < tag.size(); ++i)
            bytes[pos + i] =
                static_cast<std::byte>(static_cast<unsigned char>(tag[i]));
        bytes[pos + 19u] = std::byte{0xff};
        for (std::size_t i = 0; i < words.size(); ++i)
            put(pos + 20u + i * 4u, words[i]);
    };
    section(0u, "__classnames__", {208u,1136u,1136u,1136u,1136u,1136u,1136u});
    section(1u, "__data__", {data,local,global,virtuals,end,end,end});
    section(2u, "__types__", {data+end,0u,0u,0u,0u,0u,0u});
    std::array<std::string_view, 5> types{
        "hkpRigidBody","hkpMoppBvTreeShape","hkpMoppCode",
        "hkpStorageExtendedMeshShape",
        "hkpStorageExtendedMeshShapeMeshSubpartStorage"};
    constexpr std::array<std::uint32_t, 5> name_offsets{446u,470u,500u,520u,560u};
    constexpr std::array<std::uint32_t, 5> root_offsets{0u,512u,576u,mesh,sub};
    std::array<std::uint32_t, 5> signatures{
        0x3224DE76u, 0xDBBA3C29u, 0xBD097996u,
        0x60233CA1u, 0x3B2F0B51u};
    if (valid_cylinder_then_invalid) {
        // The object list is offset-ordered: a complete cylinder is planned
        // first, then a same-name cylinder with a deliberately unknown
        // class signature forces a failure after the staged finish changed.
        types[3] = "hkpCylinderShape";
        types[4] = "hkpCylinderShape";
        signatures[3] = 0x3E463C3Au;
        signatures[4] = 0x01020304u;
    }
    for (std::size_t i = 0; i < types.size(); ++i) {
        put(marker + 208u + name_offsets[i] - 5u, signatures[i]);
        bytes[marker + 208u + name_offsets[i] - 1u] = std::byte{9};
        for (std::size_t j = 0; j < types[i].size(); ++j)
            bytes[marker + 208u + name_offsets[i] + j] =
                static_cast<std::byte>(static_cast<unsigned char>(types[i][j]));
    }
    const std::size_t base = marker + data;
    constexpr std::array<std::pair<std::uint32_t,std::uint32_t>,7> locals{{
        {0x260u,0x270u},{mesh+0x50u,mesh+224u},{mesh+0xc0u,mesh+288u},
        {sub+8u,sub+80u},{sub+0x20u,sub+84u},
        {sub+0x2cu,sub+88u},{sub+0x38u,sub+92u}}};
    constexpr std::array<std::pair<std::uint32_t,std::uint32_t>,4> globals{{
        {0x10u,0x200u},{0x210u,0x240u},{0x234u,mesh},{mesh+288u,sub}}};
    for (std::size_t i = 0; i < locals.size(); ++i) {
        put(base + local + 8u*i, locals[i].first);
        put(base + local + 8u*i + 4u, locals[i].second);
    }
    put(base + local + 56u, 0xffffffffu);
    put(base + local + 60u, 0xffffffffu);
    for (std::size_t i = 0; i < globals.size(); ++i) {
        put(base + global + 12u*i, globals[i].first);
        put(base + global + 12u*i + 4u, 1u);
        put(base + global + 12u*i + 8u, globals[i].second);
    }
    for (std::size_t i = 0; i < root_offsets.size(); ++i) {
        put(base + virtuals + 12u*i, root_offsets[i]);
        put(base + virtuals + 12u*i + 8u, name_offsets[i]);
    }
    put(base + virtuals + 60u, 0xffffffffu);
    put(base + mesh + 0x54u, 1u); // USA hkpStorageExtendedMeshShape subpart count.
    if (valid_cylinder_then_invalid) {
        // Authenticated hkpCylinderShape fields, BE IEEE-754 payloads.
        put(base + mesh + 0x14u, 0x3F800000u);
        put(base + mesh + 0x18u, 0x3F800000u);
    }
    put(base + 0x264u, 13u);
    put(base + 0x268u, 13u);
    for (std::size_t i = 0; i < 13u; ++i)
        bytes[base + 0x270u + i] = static_cast<std::byte>(0x90u + i);
    return bytes;
}

std::vector<std::byte> MakeMoppBody() {
    // MakeMoppPackfile already includes the original USA nested entry
    // envelope (name NUL + BE size + Havok packfile). Do not double-wrap it.
    return MakeMoppPackfile(HashResourceName("MOPP_FIXTURE"));
}
OwnedDatasetDocument MakeDataset(std::string_view group_name,
                                 std::uint32_t resource_hash,
                                 const std::vector<std::byte>& body) {
    DecodedDatasetResource resource;
    resource.resource_name = "synthetic_owner_dataset";
    resource.mode = 1u;
    resource.declared_group_count = 1u;
    AppendText(resource.group_stream, group_name);
    AppendBe32(resource.group_stream, 1u);
    AppendBe32(resource.group_stream, resource_hash);
    AppendBe32(resource.group_stream, static_cast<std::uint32_t>(body.size()));
    AppendBe32(resource.group_stream, 0u);
    resource.group_stream.insert(
        resource.group_stream.end(), body.begin(), body.end());
    return OwnDatasetDocument(std::move(resource), ByteOrder::BigEndian);
}
}

int main() {
    NativeHavokStore store;
    NativeHavokCylinderFinishState cylinder_finish_state;

    // Ordinary serializable objects remain admitted but do not produce
    // rigid-body/cylinder sidecars.
    const auto body = MakeHavokBody();
    auto document = MakeDataset("Havoks", kPackfileKey, body);
    {
        auto image = LoadDatasetHavokImageFromDocument(
            document, kPackfileKey, DatasetPackfileKind::Havok,
            store, cylinder_finish_state);
        assert(image.kind == DatasetPackfileKind::Havok);
        assert(image.resource_name == "synthetic_havok_owner");
        assert((image.version_chain == std::array<std::uint16_t, 3>{0u, 0u, 0u}));
        assert(image.has_allocated_packfile_flag && image.allocated_packfile);
        assert(!image.original_mopp.has_value());
        assert(image.image.Root() == (ObjectRef{1u, 8u}));
        assert(image.image.RootType() == "hkpBoxShape");
        assert(image.image.RootExtentVerified());
        assert(image.image.RootSerializedSize() == 0x30u);
        assert(image.image.SerializedBytes().size() == 400u);
        assert(image.object_sidecar_plans.empty());
        assert(cylinder_finish_state.CoefficientBits() == NativeHavokCylinderFinishState::kOriginalStaticInitialBits);
        assert(store.GetStatistics().live_allocations == 1u);
    }
    assert(store.GetStatistics().live_allocations == 0u);
    (void)store.Collect();
    assert(store.GetStatistics().segment_count == 0u);

    // The original MOPP owner includes a source hkpRigidBody and keeps its
    // MOPP roots/instructions alongside the portable rigid-body plan.
    const std::uint32_t mopp_hash = HashResourceName("MOPP_FIXTURE");
    const auto mopp_body = MakeMoppBody();
    auto mopp_document = MakeDataset("HavokMopps", mopp_hash, mopp_body);
    {
        auto mopp_image = LoadDatasetHavokImageFromDocument(
            mopp_document, mopp_hash, DatasetPackfileKind::HavokMopp,
            store, cylinder_finish_state);
        assert(mopp_image.kind == DatasetPackfileKind::HavokMopp);
        assert(mopp_image.resource_name == "MOPP_FIXTURE");
        assert(!mopp_image.has_allocated_packfile_flag);
        assert(!mopp_image.allocated_packfile);
        assert(mopp_image.image.RootType() == "hkpRigidBody");
        assert(mopp_image.original_mopp.has_value());
        assert(mopp_image.original_mopp->roots[0] == (ObjectRef{1u, 0u}));
        assert(mopp_image.original_mopp->roots[2] == (ObjectRef{1u, 576u}));
        assert(mopp_image.original_mopp->instructions.size() == 13u);
        assert(mopp_image.object_sidecar_plans.size() == 1u);
        const auto* mopp_body_plan = std::get_if<HkpRigidBodySidecarPlan>(
            &mopp_image.object_sidecar_plans.front());
        assert(mopp_body_plan);
        assert(mopp_body_plan->source_object == (ObjectRef{1u, 0u}));
        assert(mopp_body_plan->source_motion_selector == 0u);
        assert(!mopp_body_plan->motion_storage_variant.has_value());
        for (std::size_t i = 0; i < 13u; ++i)
            assert(mopp_image.original_mopp->instructions[i] ==
                   static_cast<std::byte>(0x90u + i));
    }
    assert(store.GetStatistics().live_allocations == 0u);
    (void)store.Collect();
    assert(store.GetStatistics().segment_count == 0u);

    // A typed rigid body is admitted only with its verified USA signature and
    // extent; its source motion selector remains a numeric enum, not a pointer.
    const auto rigid_body_body = MakeHavokBody(MakeXboxPackfile(
        "hkpRigidBody", 0x3224DE76u, 0x200u,
        [](std::span<std::byte> object) { object[0xD8u] = std::byte{7}; }));
    auto rigid_body_document = MakeDataset(
        "Havoks", kPackfileKey, rigid_body_body);
    {
        auto rigid_body_image = LoadDatasetHavokImageFromDocument(
            rigid_body_document, kPackfileKey, DatasetPackfileKind::Havok,
            store, cylinder_finish_state);
        assert(rigid_body_image.object_sidecar_plans.size() == 1u);
        const auto* plan = std::get_if<HkpRigidBodySidecarPlan>(
            &rigid_body_image.object_sidecar_plans.front());
        assert(plan);
        assert(plan->source_object == (ObjectRef{1u, 8u}));
        assert(plan->class_signature == 0x3224DE76u);
        assert(plan->serialized_extent == 0x200u);
        assert(plan->source_motion_selector == 7u);
        assert(plan->motion_storage_variant ==
               HkpRigidBodyMotionStorageVariant::SourceVariant7);
        assert(cylinder_finish_state.CoefficientBits() == NativeHavokCylinderFinishState::kOriginalStaticInitialBits);
    }

    // Cylinder source members are retained as exact IEEE-754 bit patterns.
    const std::array<std::uint32_t, 4> vertex_a{
        0x3F800000u, 0x40000000u, 0x40400000u, 0x3F800000u};
    const std::array<std::uint32_t, 4> vertex_b{
        0x40800000u, 0x40A00000u, 0x40C00000u, 0x3F800000u};
    const std::array<std::uint32_t, 4> perpendicular1{
        0x3F000000u, 0x3E800000u, 0x3E000000u, 0u};
    const std::array<std::uint32_t, 4> perpendicular2{
        0xBF000000u, 0xBE800000u, 0xBE000000u, 0u};
    const auto cylinder_body = MakeHavokBody(MakeXboxPackfile(
        "hkpCylinderShape", 0x3E463C3Au, 0x60u,
        [&](std::span<std::byte> object) {
            PutObjectBe32(object, 0x14u, 0x3F800000u);
            PutObjectBe32(object, 0x18u, 0x3E800000u);
            for (std::size_t i = 0; i < 4u; ++i) {
                PutObjectBe32(object, 0x20u + i * 4u, vertex_a[i]);
                PutObjectBe32(object, 0x30u + i * 4u, vertex_b[i]);
                PutObjectBe32(object, 0x40u + i * 4u, perpendicular1[i]);
                PutObjectBe32(object, 0x50u + i * 4u, perpendicular2[i]);
            }
        }));
    auto cylinder_document = MakeDataset(
        "Havoks", kPackfileKey, cylinder_body);
    assert(cylinder_finish_state.CoefficientBits() == NativeHavokCylinderFinishState::kOriginalStaticInitialBits);
    {
        auto cylinder_image = LoadDatasetHavokImageFromDocument(
            cylinder_document, kPackfileKey, DatasetPackfileKind::Havok,
            store, cylinder_finish_state);
        assert(cylinder_image.object_sidecar_plans.size() == 1u);
        const auto* plan = std::get_if<HkpCylinderShapeSidecarPlan>(
            &cylinder_image.object_sidecar_plans.front());
        assert(plan);
        assert(plan->source_object == (ObjectRef{1u, 8u}));
        assert(plan->class_signature == 0x3E463C3Au);
        assert(plan->serialized_extent == 0x60u);
        assert(plan->cylinder_radius_bits == 0x3F800000u);
        assert(plan->base_radius_factor_bits == 0x3E800000u);
        assert(plan->vertex_a_bits == vertex_a && plan->vertex_b_bits == vertex_b);
        assert(plan->perpendicular1_bits == perpendicular1);
        assert(plan->perpendicular2_bits == perpendicular2);
        assert(plan->finish_global_coefficient_bits == NativeHavokCylinderFinishState::kOriginalStaticInitialBits);
        assert(cylinder_finish_state.CoefficientBits() == NativeHavokCylinderFinishState::kOriginalStaticInitialBits);
    }
    {
        auto repeated = LoadDatasetHavokImageFromDocument(
            cylinder_document, kPackfileKey, DatasetPackfileKind::Havok,
            store, cylinder_finish_state);
        assert(repeated.object_sidecar_plans.size() == 1u);
        const auto* plan = std::get_if<HkpCylinderShapeSidecarPlan>(
            &repeated.object_sidecar_plans.front());
        assert(plan);
        assert(plan->finish_global_coefficient_bits == NativeHavokCylinderFinishState::kOriginalStaticInitialBits);
        assert(cylinder_finish_state.CoefficientBits() == NativeHavokCylinderFinishState::kOriginalStaticInitialBits);
    }

    // A valid cylinder creates a snapshot-only plan and does not advance
    // the finish-global. A later object with an unrecognized class signature
    // rejects the whole packfile and leaves caller state/store unchanged.
    NativeHavokCylinderFinishState transactional_state;
    const auto mixed_mopp_envelope = MakeMoppPackfile(mopp_hash, true);
    constexpr std::size_t mixed_packfile_offset =
        std::string_view("MOPP_FIXTURE").size() + 1u + 4u;
    assert(mixed_mopp_envelope.size() > mixed_packfile_offset);
    const std::vector<std::byte> mixed_packfile(
        mixed_mopp_envelope.begin() +
            static_cast<std::ptrdiff_t>(mixed_packfile_offset),
        mixed_mopp_envelope.end());
    const auto mixed_havok_body = MakeHavokBody(mixed_packfile);
    auto mixed_havok_document = MakeDataset(
        "Havoks", mopp_hash, mixed_havok_body);
    MustThrow([&] {
        (void)LoadDatasetHavokImageFromDocument(
            mixed_havok_document, mopp_hash, DatasetPackfileKind::Havok,
            store, transactional_state);
    });
    assert(transactional_state.CoefficientBits() == NativeHavokCylinderFinishState::kOriginalStaticInitialBits);
    assert(store.GetStatistics().live_allocations == 0u);
    (void)store.Collect();
    assert(store.GetStatistics().segment_count == 0u);

    auto wrong_group = MakeDataset("Models", kPackfileKey, body);
    MustThrow([&] {
        (void)LoadDatasetHavokImageFromDocument(
            wrong_group, kPackfileKey, DatasetPackfileKind::Havok,
            store, cylinder_finish_state);
    });
    MustThrow([&] {
        (void)LoadDatasetHavokImageFromDocument(
            document, 0xdeadbeefu, DatasetPackfileKind::Havok,
            store, cylinder_finish_state);
    });
    MustThrow([&] {
        (void)LoadDatasetHavokImageFromDocument(
            document, 0u, DatasetPackfileKind::Havok,
            store, cylinder_finish_state);
    });
    return 0;
}
