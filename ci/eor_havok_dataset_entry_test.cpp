#include "eor_dataset_document.h"
#include "eor_havok_dataset_ingest.h"

#include <array>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <stdexcept>
#include <string_view>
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
std::vector<std::byte> MakeXboxPackfile() {
    std::vector<std::byte> bytes(400);
    constexpr std::size_t marker = 29u;
    constexpr std::array<unsigned char, 8> magic{
        0x57, 0xe0, 0xe0, 0x57, 0x10, 0xc0, 0xc0, 0x10};
    for (std::size_t i = 0; i < magic.size(); ++i)
        bytes[marker + i] = static_cast<std::byte>(magic[i]);
    Put32(bytes, marker + 8u, kPackfileKey, true);
    Put32(bytes, marker + 12u, 5u, true);
    bytes[marker + 16u] = std::byte{4};
    bytes[marker + 17u] = std::byte{0};
    bytes[marker + 18u] = std::byte{0};
    bytes[marker + 19u] = std::byte{1};
    Put32(bytes, marker + 20u, 3u, true);
    Put32(bytes, marker + 24u, 1u, true);
    Put32(bytes, marker + 28u, 8u, true);
    Put32(bytes, marker + 32u, 0u, true);
    Put32(bytes, marker + 36u, 5u, true);
    Put32(bytes, marker + 208u, 0x3444d2d5u, true);
    bytes[marker + 212u] = std::byte{9};
    constexpr std::string_view type = "hkpBoxShape";
    for (std::size_t i = 0; i < type.size(); ++i)
        bytes[marker + 213u + i] =
            static_cast<std::byte>(static_cast<unsigned char>(type[i]));
    constexpr std::string_view version = "Havok-5.1.0-r1";
    for (std::size_t i = 0; i < version.size(); ++i)
        bytes[marker + 40u + i] =
            static_cast<std::byte>(static_cast<unsigned char>(version[i]));
    constexpr std::array<std::string_view, 3> section_names{
        "__classnames__", "__data__", "__types__"};
    for (std::size_t section = 0; section < section_names.size(); ++section) {
        const std::size_t offset = marker + 64u + section * 48u;
        for (std::size_t i = 0; i < section_names[section].size(); ++i)
            bytes[offset + i] =
                static_cast<std::byte>(static_cast<unsigned char>(section_names[section][i]));
        bytes[offset + 19u] = std::byte{0xff};
        Put32(bytes, offset + 20u,
              static_cast<std::uint32_t>(208u + section * 16u), true);
    }
    const std::size_t section0 = marker + 64u;
    const std::size_t section1 = section0 + 48u;
    const std::size_t section2 = section1 + 48u;
    Put32(bytes, section1 + 20u, 240u, true);
    for (std::size_t offset = 24u; offset <= 44u; offset += 4u)
        Put32(bytes, section0 + offset, 32u, true);
    Put32(bytes, section1 + 24u, 0x40u, true);
    Put32(bytes, section1 + 28u, 0x50u, true);
    Put32(bytes, section1 + 32u, 0x60u, true);
    Put32(bytes, section1 + 36u, 0x70u, true);
    Put32(bytes, section1 + 40u, 0x70u, true);
    Put32(bytes, section1 + 44u, 0x70u, true);
    Put32(bytes, section2 + 20u, 352u, true);
    for (std::size_t offset = 24u; offset <= 44u; offset += 4u)
        Put32(bytes, section2 + offset, 0u, true);
    const std::size_t data = marker + 240u;
    Put32(bytes, data + 0x40u, 0u, true);
    Put32(bytes, data + 0x44u, 8u, true);
    Put32(bytes, data + 0x48u, 0xffffffffu, true);
    Put32(bytes, data + 0x4cu, 0xffffffffu, true);
    Put32(bytes, data + 0x50u, 4u, true);
    Put32(bytes, data + 0x54u, 1u, true);
    Put32(bytes, data + 0x58u, 8u, true);
    Put32(bytes, data + 0x5cu, 0xffffffffu, true);
    Put32(bytes, data + 0x60u, 8u, true);
    Put32(bytes, data + 0x64u, 0u, true);
    Put32(bytes, data + 0x68u, 5u, true);
    Put32(bytes, data + 0x6cu, 0xffffffffu, true);
    return bytes;
}
std::vector<std::byte> MakeHavokBody() {
    std::vector<std::byte> body;
    AppendBe16(body, 0u);
    AppendBe16(body, 0u);
    AppendBe16(body, 0u);
    AppendText(body, "synthetic_havok_owner");
    const auto packfile = MakeXboxPackfile();
    AppendBe32(body, static_cast<std::uint32_t>(packfile.size()));
    body.push_back(std::byte{1});
    body.insert(body.end(), packfile.begin(), packfile.end());
    return body;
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

std::vector<std::byte> MakeMoppPackfile(std::uint32_t hash) {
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
    constexpr std::array<std::string_view, 5> types{
        "hkpRigidBody","hkpMoppBvTreeShape","hkpMoppCode",
        "hkpStorageExtendedMeshShape",
        "hkpStorageExtendedMeshShapeMeshSubpartStorage"};
    constexpr std::array<std::uint32_t, 5> name_offsets{446u,470u,500u,520u,560u};
    constexpr std::array<std::uint32_t, 5> root_offsets{0u,512u,576u,mesh,sub};
    for (std::size_t i = 0; i < types.size(); ++i)
        for (std::size_t j = 0; j < types[i].size(); ++j)
            bytes[marker + 208u + name_offsets[i] + j] =
                static_cast<std::byte>(static_cast<unsigned char>(types[i][j]));
    const std::size_t base = marker + data;
    constexpr std::array<std::pair<std::uint32_t,std::uint32_t>,7> locals{{
        {0x260u,0x270u},{mesh+0x50u,mesh+224u},{mesh+0xc0u,mesh+288u},
        {sub+4u,sub+80u},{sub+8u,sub+84u},{sub+12u,sub+88u},{sub+16u,sub+92u}}};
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
    put(base + 0x264u, 13u);
    put(base + 0x268u, 13u);
    for (std::size_t i = 0; i < 13u; ++i)
        bytes[base + 0x270u + i] = static_cast<std::byte>(0x90u + i);
    return bytes;
}

std::vector<std::byte> MakeMoppBody() {
    constexpr std::string_view name = "MOPP_FIXTURE";
    const auto hash = HashResourceName(name);
    const auto packfile = MakeMoppPackfile(hash);
    std::vector<std::byte> body;
    AppendText(body, name);
    AppendBe32(body, static_cast<std::uint32_t>(packfile.size()));
    body.insert(body.end(), packfile.begin(), packfile.end());
    return body;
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
    const auto body = MakeHavokBody();
    auto document = MakeDataset("Havoks", kPackfileKey, body);
    NativeHavokStore store;
    {
        auto image = LoadDatasetHavokImageFromDocument(
            document, kPackfileKey, DatasetPackfileKind::Havok, store);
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
        assert(store.GetStatistics().live_allocations == 1u);
    }
    assert(store.GetStatistics().live_allocations == 0u);
    (void)store.Collect();
    assert(store.GetStatistics().segment_count == 0u);

    constexpr std::uint32_t mopp_hash = HashResourceName("MOPP_FIXTURE");
    const auto mopp_body = MakeMoppBody();
    auto mopp_document = MakeDataset("HavokMopps", mopp_hash, mopp_body);
    {
        auto mopp_image = LoadDatasetHavokImageFromDocument(
            mopp_document, mopp_hash, DatasetPackfileKind::HavokMopp, store);
        assert(mopp_image.kind == DatasetPackfileKind::HavokMopp);
        assert(mopp_image.resource_name == "synthetic_mopp_owner");
        assert(!mopp_image.has_allocated_packfile_flag);
        assert(!mopp_image.allocated_packfile);
        assert(mopp_image.image.RootType() == "hkpRigidBody");
        assert(mopp_image.original_mopp.has_value());
        assert(mopp_image.original_mopp->roots[0] == (ObjectRef{1u, 0u}));
        assert(mopp_image.original_mopp->roots[2] == (ObjectRef{1u, 576u}));
        assert(mopp_image.original_mopp->instructions.size() == 13u);
        for (std::size_t i = 0; i < 13u; ++i)
            assert(mopp_image.original_mopp->instructions[i] ==
                   static_cast<std::byte>(0x90u + i));
    }
    assert(store.GetStatistics().live_allocations == 0u);
    (void)store.Collect();
    assert(store.GetStatistics().segment_count == 0u);

    auto wrong_group = MakeDataset("Models", kPackfileKey, body);
    MustThrow([&] {
        (void)LoadDatasetHavokImageFromDocument(
            wrong_group, kPackfileKey, DatasetPackfileKind::Havok, store);
    });
    MustThrow([&] {
        (void)LoadDatasetHavokImageFromDocument(
            document, 0xdeadbeefu, DatasetPackfileKind::Havok, store);
    });
    MustThrow([&] {
        (void)LoadDatasetHavokImageFromDocument(
            document, 0u, DatasetPackfileKind::Havok, store);
    });
    return 0;
}
