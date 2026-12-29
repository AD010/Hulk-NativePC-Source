#pragma once

// Structural codec for the named-group records found in the original EoR
// system Dataset resources (_app_, _engine_, _shader_effects_).
//
// This layer parses only the framing (name, count, id, size, auxiliary word).
// Record bodies remain opaque byte ranges: their class-specific schemas and
// pointer/reference semantics must be recovered independently.

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace hulk::eor::dataset {

enum class ByteOrder : std::uint8_t { LittleEndian, BigEndian };

struct ParseLimits {
  std::size_t max_payload_bytes = 256u * 1024u * 1024u;
  std::uint32_t max_groups = 64u;
  std::uint32_t max_records = 131072u;
  std::size_t max_group_name_bytes = 127u;
};

struct Record {
  std::uint32_t resource_id = 0;
  std::uint32_t body_size = 0;
  std::uint32_t auxiliary = 0;
  std::size_t body_offset = 0;
};

struct Group {
  std::string name;
  std::vector<Record> records;
};

// The source storage is borrowed. It must outlive this document and every
// span returned by BodyBytes(). The offsets keep the parsed metadata small.
struct Document {
  std::span<const std::byte> source;
  std::vector<Group> groups;

  [[nodiscard]] std::span<const std::byte> BodyBytes(
      const Record& record) const;
};

// `group_stream` begins at the first NUL-terminated group name. Any enclosing
// Dataset header (notably the _engine_ wrapper) must be removed by its
// caller using a source-proven boundary. No global endian swap is performed.
[[nodiscard]] Document ParseGroups(
    std::span<const std::byte> group_stream,
    ByteOrder byte_order,
    const ParseLimits& limits = {});

// Rebuild only the group framing in the requested byte order. Body bytes and
// ordering are copied exactly. This is a structural serializer, not a
// platform-specific class-body converter.
[[nodiscard]] std::vector<std::byte> SerializeGroups(
    const Document& document,
    ByteOrder byte_order,
    const ParseLimits& limits = {});

}  // namespace hulk::eor::dataset
