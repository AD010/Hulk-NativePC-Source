#include "eor_havok_dataset_entry.h"
#include <algorithm>
#include <stdexcept>
#include <string_view>
namespace hulk::eor::havok {
namespace {
[[noreturn]] void Fail(std::string_view message) {
    throw std::invalid_argument(std::string(message));
}
std::uint16_t ReadBe16(std::span<const std::byte> bytes, std::size_t offset) {
    if (offset > bytes.size() || bytes.size() - offset < 2u)
        Fail("Dataset Havok envelope: truncated version halfword");
    return static_cast<std::uint16_t>(
        (std::uint16_t(std::to_integer<std::uint8_t>(bytes[offset])) << 8u) |
        std::uint16_t(std::to_integer<std::uint8_t>(bytes[offset + 1u])));
}
std::uint32_t ReadBe32(std::span<const std::byte> bytes, std::size_t offset) {
    if (offset > bytes.size() || bytes.size() - offset < 4u)
        Fail("Dataset Havok envelope: truncated packfile size");
    return (std::uint32_t(std::to_integer<std::uint8_t>(bytes[offset])) << 24u) |
        (std::uint32_t(std::to_integer<std::uint8_t>(bytes[offset + 1u])) << 16u) |
        (std::uint32_t(std::to_integer<std::uint8_t>(bytes[offset + 2u])) << 8u) |
        std::uint32_t(std::to_integer<std::uint8_t>(bytes[offset + 3u]));
}
}
DatasetPackfileEnvelope DecodeDatasetPackfileEnvelope(
    std::span<const std::byte> body, DatasetPackfileKind kind,
    const DatasetPackfileLimits& limits) {
    if (kind != DatasetPackfileKind::Havok && kind != DatasetPackfileKind::HavokMopp)
        Fail("Dataset Havok envelope: unsupported owner kind");
    if (!limits.max_name_bytes || !limits.max_packfile_bytes)
        Fail("Dataset Havok envelope: invalid zero decode limit");
    DatasetPackfileEnvelope result;
    result.kind = kind;
    std::size_t offset = 0u;
    if (kind == DatasetPackfileKind::Havok) {
        if (body.size() < 6u)
            Fail("Dataset Havok envelope: missing three-version prefix");
        for (std::size_t i=0;i<result.version_chain.size();++i) {
            result.version_chain[i]=ReadBe16(body,i*2u);
            if (result.version_chain[i] != 0u)
                Fail("Dataset Havok envelope: unsupported nonzero version chain");
        }
        offset=6u;
    }
    if (offset>=body.size())
        Fail("Dataset Havok envelope: resource name is missing");
    const std::size_t remaining=body.size()-offset;
    const std::size_t scan=limits.max_name_bytes>=remaining
        ?remaining:limits.max_name_bytes+1u;
    std::size_t name_length=0u;
    bool terminated=false;
    for (;name_length<scan;++name_length) {
        const auto c=std::to_integer<std::uint8_t>(body[offset+name_length]);
        if (!c) {terminated=true;break;}
        if (c<0x20u || c>0x7eu)
            Fail("Dataset Havok envelope: resource name is not printable ASCII");
    }
    if (!terminated || !name_length || name_length>limits.max_name_bytes)
        Fail("Dataset Havok envelope: invalid or unterminated resource name");
    result.resource_name.assign(
        reinterpret_cast<const char*>(body.data()+offset),name_length);
    offset+=name_length+1u;
    const std::uint32_t packfile_size=ReadBe32(body,offset);
    offset+=4u;
    if (!packfile_size || packfile_size>limits.max_packfile_bytes)
        Fail("Dataset Havok envelope: packfile size is empty or exceeds limit");
    if (kind==DatasetPackfileKind::Havok) {
        if (offset>=body.size())
            Fail("Dataset Havok envelope: allocated-reader flag is missing");
        const auto allocated=std::to_integer<std::uint8_t>(body[offset++]);
        if (allocated>1u)
            Fail("Dataset Havok envelope: allocated-reader flag is not boolean");
        result.has_allocated_packfile_flag=true;
        result.allocated_packfile=allocated!=0u;
    }
    if (offset>body.size() || static_cast<std::size_t>(packfile_size)!=body.size()-offset)
        Fail("Dataset Havok envelope: declared packfile size does not cover exact record tail");
    result.packfile_bytes.assign(body.begin()+static_cast<std::ptrdiff_t>(offset),body.end());
    return result;
}
} // namespace hulk::eor::havok
