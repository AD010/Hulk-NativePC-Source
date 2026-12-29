#include "eor_dataset_group_codec.h"

#include <algorithm>
#include <limits>
#include <stdexcept>
#include <string_view>
#include <unordered_set>

namespace hulk::eor::dataset {
namespace {

[[noreturn]] void Fail(const char* message) {
  throw std::invalid_argument(message);
}

std::uint32_t ReadU32(std::span<const std::byte> bytes,
                      std::size_t& offset,
                      ByteOrder order) {
  if (offset > bytes.size() || bytes.size() - offset < 4u)
    Fail("Dataset group framing: truncated 32-bit field");
  const auto b0 = std::to_integer<std::uint8_t>(bytes[offset]);
  const auto b1 = std::to_integer<std::uint8_t>(bytes[offset + 1u]);
  const auto b2 = std::to_integer<std::uint8_t>(bytes[offset + 2u]);
  const auto b3 = std::to_integer<std::uint8_t>(bytes[offset + 3u]);
  offset += 4u;
  if (order == ByteOrder::BigEndian)
    return (std::uint32_t{b0} << 24u) | (std::uint32_t{b1} << 16u) |
           (std::uint32_t{b2} << 8u) | std::uint32_t{b3};
  return (std::uint32_t{b3} << 24u) | (std::uint32_t{b2} << 16u) |
         (std::uint32_t{b1} << 8u) | std::uint32_t{b0};
}

void AppendU32(std::vector<std::byte>& output,
               std::uint32_t value,
               ByteOrder order) {
  if (order == ByteOrder::BigEndian) {
    output.push_back(static_cast<std::byte>((value >> 24u) & 0xffu));
    output.push_back(static_cast<std::byte>((value >> 16u) & 0xffu));
    output.push_back(static_cast<std::byte>((value >> 8u) & 0xffu));
    output.push_back(static_cast<std::byte>(value & 0xffu));
  } else {
    output.push_back(static_cast<std::byte>(value & 0xffu));
    output.push_back(static_cast<std::byte>((value >> 8u) & 0xffu));
    output.push_back(static_cast<std::byte>((value >> 16u) & 0xffu));
    output.push_back(static_cast<std::byte>((value >> 24u) & 0xffu));
  }
}

std::string ReadName(std::span<const std::byte> bytes,
                     std::size_t& offset,
                     std::size_t maximum) {
  if (offset >= bytes.size())
    Fail("Dataset group framing: missing group name");
  const auto begin = offset;
  const auto remaining = bytes.size() - offset;
  const auto scan = std::min(remaining, maximum + 1u);
  std::size_t length = 0;
  bool terminated = false;
  for (; length < scan; ++length) {
    const auto c = std::to_integer<std::uint8_t>(bytes[begin + length]);
    if (c == 0u) {
      terminated = true;
      break;
    }
    if (c < 0x20u || c > 0x7eu)
      Fail("Dataset group framing: group name is not printable ASCII");
  }
  if (!terminated || length == 0u || length > maximum)
    Fail("Dataset group framing: invalid or unterminated group name");
  offset += length + 1u;
  return std::string(reinterpret_cast<const char*>(bytes.data() + begin), length);
}

std::string FoldAscii(std::string_view value) {
  std::string folded;
  folded.reserve(value.size());
  for (const unsigned char c : value)
    folded.push_back(static_cast<char>(c >= 'A' && c <= 'Z' ? c + ('a' - 'A') : c));
  return folded;
}

void ValidateName(std::string_view name, std::size_t maximum) {
  if (name.empty() || name.size() > maximum)
    Fail("Dataset group framing: invalid group name length");
  for (const unsigned char c : name)
    if (c < 0x20u || c > 0x7eu || c == 0u)
      Fail("Dataset group framing: group name is not printable ASCII");
}

void CheckOutputCapacity(std::size_t current, std::size_t addition,
                         std::size_t maximum) {
  if (current > maximum || addition > maximum - current)
    Fail("Dataset group framing: serialized payload exceeds configured limit");
}

}  // namespace

std::span<const std::byte> Document::BodyBytes(const Record& record) const {
  const auto offset = record.body_offset;
  const auto size = static_cast<std::size_t>(record.body_size);
  if (offset > source.size() || size > source.size() - offset)
    throw std::out_of_range("Dataset group record body is outside borrowed storage");
  return source.subspan(offset, size);
}

Document ParseGroups(std::span<const std::byte> group_stream,
                     ByteOrder byte_order,
                     const ParseLimits& limits) {
  if (byte_order != ByteOrder::LittleEndian && byte_order != ByteOrder::BigEndian)
    Fail("Dataset group framing: unsupported byte order");
  if (group_stream.empty() || group_stream.size() > limits.max_payload_bytes)
    Fail("Dataset group framing: empty payload or payload exceeds configured limit");
  if (limits.max_groups == 0u || limits.max_records == 0u ||
      limits.max_group_name_bytes == 0u)
    Fail("Dataset group framing: invalid zero parse limit");

  Document result;
  result.source = group_stream;
  std::unordered_set<std::string> group_names;
  std::uint64_t total_records = 0u;
  std::size_t offset = 0u;

  while (offset < group_stream.size()) {
    if (result.groups.size() >= limits.max_groups)
      Fail("Dataset group framing: group count exceeds configured limit");

    Group group;
    group.name = ReadName(group_stream, offset, limits.max_group_name_bytes);
    if (!group_names.insert(FoldAscii(group.name)).second)
      Fail("Dataset group framing: duplicate group name");

    const auto count = ReadU32(group_stream, offset, byte_order);
    total_records += count;
    if (total_records > limits.max_records)
      Fail("Dataset group framing: record count exceeds configured limit");
    if (count > (group_stream.size() - offset) / 12u)
      Fail("Dataset group framing: record headers exceed remaining payload");

    group.records.reserve(count);
    std::unordered_set<std::uint32_t> record_ids;
    for (std::uint32_t i = 0u; i < count; ++i) {
      Record record;
      record.resource_id = ReadU32(group_stream, offset, byte_order);
      record.body_size = ReadU32(group_stream, offset, byte_order);
      record.auxiliary = ReadU32(group_stream, offset, byte_order);
      if (!record_ids.insert(record.resource_id).second)
        Fail("Dataset group framing: duplicate resource ID within group");
      const auto body_size = static_cast<std::size_t>(record.body_size);
      if (offset > group_stream.size() || body_size > group_stream.size() - offset)
        Fail("Dataset group framing: record body exceeds remaining payload");
      record.body_offset = offset;
      offset += body_size;
      group.records.push_back(record);
    }
    result.groups.push_back(std::move(group));
  }

  if (offset != group_stream.size())
    Fail("Dataset group framing: trailing bytes");
  return result;
}

std::vector<std::byte> SerializeGroups(const Document& document,
                                       ByteOrder byte_order,
                                       const ParseLimits& limits) {
  if (byte_order != ByteOrder::LittleEndian && byte_order != ByteOrder::BigEndian)
    Fail("Dataset group framing: unsupported byte order");
  if (document.groups.empty() || document.groups.size() > limits.max_groups ||
      limits.max_payload_bytes == 0u || limits.max_group_name_bytes == 0u)
    Fail("Dataset group framing: invalid document or serialization limits");

  std::vector<std::byte> output;
  std::unordered_set<std::string> group_names;
  std::uint64_t total_records = 0u;
  output.reserve(std::min<std::size_t>(document.source.size(), limits.max_payload_bytes));

  for (const auto& group : document.groups) {
    ValidateName(group.name, limits.max_group_name_bytes);
    if (!group_names.insert(FoldAscii(group.name)).second)
      Fail("Dataset group framing: duplicate group name");
    total_records += group.records.size();
    if (total_records > limits.max_records ||
        group.records.size() > std::numeric_limits<std::uint32_t>::max())
      Fail("Dataset group framing: record count exceeds configured limit");

    const auto name_bytes = group.name.size() + 1u;
    CheckOutputCapacity(output.size(), name_bytes + 4u, limits.max_payload_bytes);
    for (char c : group.name)
      output.push_back(static_cast<std::byte>(static_cast<unsigned char>(c)));
    output.push_back(std::byte{0});
    AppendU32(output, static_cast<std::uint32_t>(group.records.size()), byte_order);

    std::unordered_set<std::uint32_t> record_ids;
    for (const auto& record : group.records) {
      if (!record_ids.insert(record.resource_id).second)
        Fail("Dataset group framing: duplicate resource ID within group");
      const auto body_size = static_cast<std::size_t>(record.body_size);
      if (record.body_offset > document.source.size() ||
          body_size > document.source.size() - record.body_offset)
        Fail("Dataset group framing: record body is outside borrowed storage");
      CheckOutputCapacity(output.size(), 12u + body_size, limits.max_payload_bytes);
      AppendU32(output, record.resource_id, byte_order);
      AppendU32(output, record.body_size, byte_order);
      AppendU32(output, record.auxiliary, byte_order);
      const auto body = document.source.subspan(record.body_offset, body_size);
      output.insert(output.end(), body.begin(), body.end());
    }
  }
  return output;
}

}  // namespace hulk::eor::dataset
