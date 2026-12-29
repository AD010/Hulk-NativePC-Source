#include "eor_dataset_group_codec.h"

#include <algorithm>
#include <array>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <vector>

using hulk::eor::dataset::ByteOrder;
using hulk::eor::dataset::ParseGroups;
using hulk::eor::dataset::SerializeGroups;

namespace {

void AppendU32(std::vector<std::byte>& bytes, std::uint32_t v, ByteOrder order) {
  if (order == ByteOrder::BigEndian) {
    bytes.push_back(std::byte((v >> 24u) & 0xffu));
    bytes.push_back(std::byte((v >> 16u) & 0xffu));
    bytes.push_back(std::byte((v >> 8u) & 0xffu));
    bytes.push_back(std::byte(v & 0xffu));
  } else {
    bytes.push_back(std::byte(v & 0xffu));
    bytes.push_back(std::byte((v >> 8u) & 0xffu));
    bytes.push_back(std::byte((v >> 16u) & 0xffu));
    bytes.push_back(std::byte((v >> 24u) & 0xffu));
  }
}

std::vector<std::byte> Fixture(ByteOrder order) {
  std::vector<std::byte> bytes;
  const auto group = [&](const char* name, std::uint32_t count) {
    while (*name) bytes.push_back(std::byte(static_cast<unsigned char>(*name++)));
    bytes.push_back(std::byte{0});
    AppendU32(bytes, count, order);
  };
  group("Models", 2u);
  AppendU32(bytes, 0x12345678u, order);
  AppendU32(bytes, 3u, order);
  AppendU32(bytes, 0x10203040u, order);
  bytes.insert(bytes.end(), {std::byte{0xa1}, std::byte{0xb2}, std::byte{0xc3}});
  AppendU32(bytes, 0x87654321u, order);
  AppendU32(bytes, 0u, order);
  AppendU32(bytes, 0xffffffffu, order);
  group("HavokMopps", 1u);
  AppendU32(bytes, 0x12345678u, order); // IDs are scoped to a named group.
  AppendU32(bytes, 2u, order);
  AppendU32(bytes, 0u, order);
  bytes.insert(bytes.end(), {std::byte{0x11}, std::byte{0x22}});
  return bytes;
}

template<class F> void MustThrow(F&& f) {
  bool threw = false;
  try { f(); } catch (const std::invalid_argument&) { threw = true; }
  assert(threw);
}

void CheckOrder(ByteOrder order) {
  const auto fixture = Fixture(order);
  const auto parsed = ParseGroups(fixture, order);
  assert(parsed.groups.size() == 2u);
  assert(parsed.groups[0].name == "Models");
  assert(parsed.groups[1].name == "HavokMopps");
  assert(parsed.groups[0].records.size() == 2u);
  assert(parsed.groups[1].records.size() == 1u);
  const auto& model = parsed.groups[0].records[0];
  assert(model.resource_id == 0x12345678u);
  assert(model.body_size == 3u);
  assert(model.auxiliary == 0x10203040u);
  const std::array model_body{std::byte{0xa1}, std::byte{0xb2}, std::byte{0xc3}};
  assert(std::ranges::equal(parsed.BodyBytes(model), model_body));
  const auto& empty = parsed.groups[0].records[1];
  assert(empty.resource_id == 0x87654321u && empty.body_size == 0u);
  assert(parsed.BodyBytes(empty).empty());
  assert(parsed.groups[1].records[0].resource_id == model.resource_id);
  const auto encoded = SerializeGroups(parsed, order);
  assert(encoded == fixture);

  const auto opposite = order == ByteOrder::BigEndian
      ? ByteOrder::LittleEndian : ByteOrder::BigEndian;
  const auto converted = SerializeGroups(parsed, opposite);
  const auto converted_parsed = ParseGroups(converted, opposite);
  assert(converted_parsed.groups.size() == parsed.groups.size());
  assert(converted_parsed.groups[0].records[0].resource_id == model.resource_id);
  assert(std::ranges::equal(converted_parsed.BodyBytes(
      converted_parsed.groups[0].records[0]), model_body));
}

}  // namespace

int main() {
  CheckOrder(ByteOrder::BigEndian);
  CheckOrder(ByteOrder::LittleEndian);

  auto bytes = Fixture(ByteOrder::BigEndian);
  bytes.push_back(std::byte{0x7f});
  MustThrow([&] { (void)ParseGroups(bytes, ByteOrder::BigEndian); });

  std::vector<std::byte> duplicate_group;
  const auto append_empty_group = [&](const char* name) {
    while (*name) duplicate_group.push_back(std::byte(static_cast<unsigned char>(*name++)));
    duplicate_group.push_back(std::byte{0});
    AppendU32(duplicate_group, 0u, ByteOrder::BigEndian);
  };
  append_empty_group("Models");
  append_empty_group("models");
  MustThrow([&] { (void)ParseGroups(duplicate_group, ByteOrder::BigEndian); });

  auto duplicate_id = Fixture(ByteOrder::BigEndian);
  duplicate_id[26] = duplicate_id[11];
  duplicate_id[27] = duplicate_id[12];
  duplicate_id[28] = duplicate_id[13];
  duplicate_id[29] = duplicate_id[14];
  MustThrow([&] { (void)ParseGroups(duplicate_id, ByteOrder::BigEndian); });

  auto bad_size = Fixture(ByteOrder::BigEndian);
  bad_size[15] = std::byte{0x7f};
  bad_size[16] = std::byte{0xff};
  bad_size[17] = std::byte{0xff};
  bad_size[18] = std::byte{0xff};
  MustThrow([&] { (void)ParseGroups(bad_size, ByteOrder::BigEndian); });

  auto truncated_header = Fixture(ByteOrder::BigEndian);
  truncated_header.resize(20u);
  MustThrow([&] { (void)ParseGroups(truncated_header, ByteOrder::BigEndian); });

  auto non_ascii = Fixture(ByteOrder::BigEndian);
  non_ascii[0] = std::byte{0x01};
  MustThrow([&] { (void)ParseGroups(non_ascii, ByteOrder::BigEndian); });

  const auto valid_fixture = Fixture(ByteOrder::BigEndian);
  const auto valid = ParseGroups(valid_fixture, ByteOrder::BigEndian);
  auto malformed_document = valid;
  malformed_document.groups[0].records[0].body_offset = malformed_document.source.size();
  MustThrow([&] { (void)SerializeGroups(malformed_document, ByteOrder::BigEndian); });
  return 0;
}
