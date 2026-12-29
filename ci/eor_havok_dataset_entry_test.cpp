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

std::vector<std::byte> MakeMoppBody() {
    std::vector<std::byte> body;
    AppendText(body, "synthetic_mopp_owner");
    const auto packfile = MakeXboxPackfile();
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

    const auto mopp_body = MakeMoppBody();
    auto mopp_document = MakeDataset("HavokMopps", kPackfileKey, mopp_body);
    {
        auto mopp_image = LoadDatasetHavokImageFromDocument(
            mopp_document, kPackfileKey, DatasetPackfileKind::HavokMopp, store);
        assert(mopp_image.kind == DatasetPackfileKind::HavokMopp);
        assert(mopp_image.resource_name == "synthetic_mopp_owner");
        assert(!mopp_image.has_allocated_packfile_flag);
        assert(!mopp_image.allocated_packfile);
        assert(mopp_image.image.RootType() == "hkpBoxShape");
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
