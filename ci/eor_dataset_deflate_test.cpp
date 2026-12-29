#include "eor_dataset_deflate.h"
#include "eor_resource_hash.h"

#include <algorithm>
#include <array>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <stdexcept>
#include <string>
#include <vector>

using namespace hulk::eor::dataset;

namespace {

void AppendLe16(std::vector<std::byte>& out, std::uint16_t value) {
  out.push_back(static_cast<std::byte>(value & 0xffu));
  out.push_back(static_cast<std::byte>((value >> 8u) & 0xffu));
}

void AppendLe32(std::vector<std::byte>& out, std::uint32_t value) {
  for (unsigned shift = 0u; shift < 32u; shift += 8u)
    out.push_back(static_cast<std::byte>((value >> shift) & 0xffu));
}

void AppendBe32(std::vector<std::byte>& out, std::uint32_t value) {
  for (int shift = 24; shift >= 0; shift -= 8)
    out.push_back(static_cast<std::byte>((value >> shift) & 0xffu));
}

void AppendBytes(std::vector<std::byte>& out, std::string_view value) {
  for (const unsigned char c : value)
    out.push_back(static_cast<std::byte>(c));
}

void AppendGroup(std::vector<std::byte>& out, std::string_view name,
                 std::span<const std::byte> body, std::uint32_t id,
                 std::uint32_t auxiliary) {
  AppendBytes(out, name);
  out.push_back(std::byte{0});
  AppendBe32(out, body.empty() ? 0u : 1u);
  if (!body.empty()) {
    AppendBe32(out, id);
    AppendBe32(out, static_cast<std::uint32_t>(body.size()));
    AppendBe32(out, auxiliary);
    out.insert(out.end(), body.begin(), body.end());
  }
}

std::vector<std::byte> MakeStoredDeflate(std::span<const std::byte> input) {
  assert(input.size() <= 65535u);
  std::vector<std::byte> result;
  result.reserve(input.size() + 5u);
  result.push_back(std::byte{0x01});
  const auto length = static_cast<std::uint16_t>(input.size());
  AppendLe16(result, length);
  AppendLe16(result, static_cast<std::uint16_t>(~length));
  result.insert(result.end(), input.begin(), input.end());
  return result;
}

std::vector<std::byte> MakeZipRecord(std::span<const std::byte> compressed,
                                     std::span<const std::byte> decoded,
                                     std::uint16_t method) {
  std::vector<std::byte> record;
  record.reserve(34u + compressed.size());
  AppendLe32(record, 0x04034b50u);
  AppendLe16(record, 20u);
  AppendLe16(record, 0u);
  AppendLe16(record, method);
  AppendLe16(record, 0u);
  AppendLe16(record, 0u);
  AppendLe32(record, Crc32(decoded));
  AppendLe32(record, static_cast<std::uint32_t>(compressed.size()));
  AppendLe32(record, static_cast<std::uint32_t>(decoded.size()));
  AppendLe16(record, 4u);
  AppendLe16(record, 0u);
  AppendBytes(record, "unit");
  record.insert(record.end(), compressed.begin(), compressed.end());
  return record;
}

void MustThrow(const std::function<void()>& action) {
  bool threw = false;
  try {
    action();
  } catch (const std::exception&) {
    threw = true;
  }
  assert(threw);
}

void TestStoredAndFixedBlocks() {
  const std::array stored{
      std::byte{0x01}, std::byte{0x05}, std::byte{0x00}, std::byte{0xfa},
      std::byte{0xff}, std::byte{'h'}, std::byte{'e'}, std::byte{'l'},
      std::byte{'l'}, std::byte{'o'}};
  const auto raw = InflateRawDeflate(stored);
  assert(raw.bytes.size() == 5u);
  assert(raw.consumed_input_bytes == stored.size());
  assert(std::ranges::equal(raw.bytes, std::array{
      std::byte{'h'}, std::byte{'e'}, std::byte{'l'}, std::byte{'l'},
      std::byte{'o'}}));
  assert(raw.blocks == 1u);

  const std::array fixed{
      0x4b,0xcb,0xac,0x48,0x4d,0xd1,0xcd,0x28,0x4d,0x4b,0xcb,0x4d,
      0xcc,0xd3,0x4d,0xca,0xc9,0x4f,0xce,0xb6,0x32,0x30,0x34,0x32,
      0x36,0x31,0x35,0x33,0xb7,0xb0,0xac,0x49,0x1b,0xae,0xd2,0x00};
  std::vector<std::byte> fixed_input;
  for (const auto byte : fixed)
    fixed_input.push_back(static_cast<std::byte>(byte));
  const auto fixed_output = InflateRawDeflate(fixed_input);
  std::string fixed_expected;
  for (unsigned i = 0; i < 8; ++i)
    fixed_expected += "fixed-huffman-block:0123456789|";
  assert(fixed_output.bytes.size() == fixed_expected.size());
  assert(std::equal(fixed_output.bytes.begin(), fixed_output.bytes.end(),
      reinterpret_cast<const std::byte*>(fixed_expected.data())));
}

void TestDynamicHuffmanAndLongBackReferences() {
  const std::array dynamic{
      0xed,0xcb,0xc9,0x15,0x40,0x30,0x00,0x05,0xc0,0xbb,0x5e,0xf2,
      0x9e,0x7d,0xab,0x40,0x1b,0x91,0x85,0x20,0x41,0x16,0x44,0xf5,
      0x0a,0xf1,0xe7,0x3e,0x3c,0x1a,0xaa,0x15,0x23,0x43,0x90,0x52,
      0x53,0x43,0x9c,0xb7,0x82,0xea,0x3e,0xcd,0xf2,0xa2,0xac,0xea,
      0xa6,0xed,0x7a,0x3a,0x32,0x2e,0xe4,0x34,0xab,0x65,0xdd,0xb4,
      0xd9,0x8f,0xd3,0x3a,0x1f,0xae,0xfb,0x89,0x6f,0xc2,0x91,0x91,
      0x91,0x91,0x91,0x91,0x91,0x91,0x91,0x91,0x91,0x91,0x91,0xff,
      0x98,0x3f};
  std::vector<std::byte> compressed;
  for (const auto byte : dynamic)
    compressed.push_back(static_cast<std::byte>(byte));
  const auto decoded = InflateRawDeflate(compressed);
  std::string expected;
  for (unsigned i = 0; i < 60; ++i)
    expected += "dynamic-Huffman-stream:0123456789:abcdefghijklmnopqrstuvwxyz\n";
  assert(decoded.bytes.size() == expected.size());
  assert(std::equal(decoded.bytes.begin(), decoded.bytes.end(),
      reinterpret_cast<const std::byte*>(expected.data())));

  const std::array long_run{
      0xed,0xc1,0x31,0x01,0x00,0x00,0x00,0xc2,0xa0,0x6c,0xeb,0x5f,
      0xca,0xcb,0x16,0x40,0x01,0x00,0x00,0x00,0x00,0x00,0x00,0x00,
      0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,
      0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,
      0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x37};
  std::vector<std::byte> long_compressed;
  for (const auto byte : long_run)
    long_compressed.push_back(static_cast<std::byte>(byte));
  DeflateLimits limits;
  limits.max_output_bytes = 40000u;
  const auto long_decoded = InflateRawDeflate(long_compressed, limits);
  assert(long_decoded.bytes.size() == 40000u);
  assert(std::all_of(long_decoded.bytes.begin(), long_decoded.bytes.end(),
                     [](std::byte b) { return b == std::byte{'A'}; }));
  limits.max_output_bytes = 39999u;
  MustThrow([&] { (void)InflateRawDeflate(long_compressed, limits); });
}

void TestZipLocalRecord() {
  constexpr char crc_vector[] = "123456789";
  assert(Crc32(std::as_bytes(std::span(
      crc_vector, sizeof(crc_vector) - 1u))) == 0xcbf43926u);
  const std::string text = "bounded local ZIP record";
  const auto expected = std::as_bytes(std::span(text.data(), text.size()));
  const auto compressed = MakeStoredDeflate(expected);
  const auto zip = MakeZipRecord(compressed, expected, 8u);
  const auto decoded = DecodeZipLocalRecord(zip);
  assert(decoded.method == 8u && decoded.flags == 0u);
  assert(std::ranges::equal(decoded.bytes, expected));

  const auto stored_zip = MakeZipRecord(expected, expected, 0u);
  assert(std::ranges::equal(DecodeZipLocalRecord(stored_zip).bytes, expected));

  auto bad_crc = zip;
  bad_crc[14] ^= std::byte{0x01};
  MustThrow([&] { (void)DecodeZipLocalRecord(bad_crc); });
  auto encrypted = zip;
  encrypted[6] = std::byte{0x01};
  MustThrow([&] { (void)DecodeZipLocalRecord(encrypted); });
  auto descriptor = zip;
  descriptor[6] = std::byte{0x08};
  MustThrow([&] { (void)DecodeZipLocalRecord(descriptor); });
  auto trailing = zip;
  trailing.push_back(std::byte{0});
  MustThrow([&] { (void)DecodeZipLocalRecord(trailing); });
}

void TestDatasetEnvelopeAndGroupIntegration() {
  const std::array body_a{std::byte{0x11}, std::byte{0x22}, std::byte{0x33}};
  const std::array body_b{std::byte{0x44}, std::byte{0x55}};
  std::vector<std::byte> group_a;
  std::vector<std::byte> group_b;
  std::vector<std::byte> group_c;
  AppendGroup(group_a, "Models", body_a, 0x12345678u, 0x01020304u);
  AppendGroup(group_b, "Textures", body_b, 0x87654321u, 0xaabbccddu);
  AppendGroup(group_c, "HavokMopps", {}, 0u, 0u);

  const auto compressed_group = MakeStoredDeflate(group_b);
  const auto zip_record = MakeZipRecord(compressed_group, group_b, 8u);
  std::vector<std::byte> packed(13u, std::byte{0});
  packed[4] = std::byte{1};
  packed[5] = std::byte{0}; packed[6] = std::byte{1};
  packed[7] = std::byte{0}; packed[8] = std::byte{0};
  packed[9] = std::byte{0}; packed[10] = std::byte{0};
  packed[11] = std::byte{0}; packed[12] = std::byte{3};
  AppendBytes(packed, "_native_dataset_test_");
  packed.push_back(std::byte{0});
  packed.insert(packed.end(), group_a.begin(), group_a.end());
  const auto end = static_cast<std::uint32_t>(packed.size());
  packed[0] = static_cast<std::byte>((end >> 24u) & 0xffu);
  packed[1] = static_cast<std::byte>((end >> 16u) & 0xffu);
  packed[2] = static_cast<std::byte>((end >> 8u) & 0xffu);
  packed[3] = static_cast<std::byte>(end & 0xffu);
  AppendBe32(packed, 0u);
  AppendBe32(packed, static_cast<std::uint32_t>(group_c.size()));
  packed.insert(packed.end(), group_c.begin(), group_c.end());
  AppendBe32(packed, static_cast<std::uint32_t>(zip_record.size()));
  packed.insert(packed.end(), zip_record.begin(), zip_record.end());
  packed.insert(packed.end(), {std::byte{0}, std::byte{0}});

  DatasetResourceLimits limits;
  limits.max_trailing_zero_padding_bytes = 2u;
  const auto decoded = DecodeDatasetResource(packed, limits);
  assert(decoded.resource_name == "_native_dataset_test_");
  const auto indexed_decoded = DecodeIndexedDatasetResource(
      packed, hulk::eor::detail::ArchiveResourceHash("_native_dataset_test_"), limits);
  assert(indexed_decoded.resource_name == decoded.resource_name);
  MustThrow([&] { (void)DecodeIndexedDatasetResource(packed, 0u, limits); });
  MustThrow([&] {
    (void)DecodeIndexedDatasetResource(
        packed, hulk::eor::detail::ArchiveResourceHash("wrong_dataset_name"), limits);
  });
  assert(decoded.mode == 1u && decoded.block_capacity == 65536u);
  assert(decoded.declared_group_count == 3u);
  assert(decoded.zip_blocks == 1u && decoded.raw_blocks == 1u);
  assert(decoded.trailing_zero_padding_bytes == 2u);

  std::vector<std::byte> expected = group_a;
  expected.insert(expected.end(), group_c.begin(), group_c.end());
  expected.insert(expected.end(), group_b.begin(), group_b.end());
  assert(decoded.group_stream == expected);
  const auto groups = ParseDatasetGroups(decoded, ByteOrder::BigEndian);
  assert(groups.groups.size() == 3u);
  assert(groups.groups[0].name == "Models");
  assert(groups.groups[1].name == "HavokMopps");
  assert(groups.groups[2].name == "Textures");
  assert(groups.groups[0].records[0].resource_id == 0x12345678u);
  assert(std::ranges::equal(groups.BodyBytes(groups.groups[0].records[0]), body_a));
  assert(groups.groups[2].records[0].auxiliary == 0xaabbccddu);
  assert(std::ranges::equal(groups.BodyBytes(groups.groups[2].records[0]), body_b));

  auto wrong_count = decoded;
  ++wrong_count.declared_group_count;
  MustThrow([&] { (void)ParseDatasetGroups(wrong_count, ByteOrder::BigEndian); });
  auto reference_mode = decoded;
  reference_mode.mode = 2u;
  MustThrow([&] { (void)ParseDatasetGroups(reference_mode, ByteOrder::BigEndian); });
  DecodedDatasetResource empty;
  empty.mode = 0u;
  assert(ParseDatasetGroups(empty, ByteOrder::BigEndian).groups.empty());
  empty.declared_group_count = 1u;
  MustThrow([&] { (void)ParseDatasetGroups(empty, ByteOrder::BigEndian); });

  DatasetResourceLimits strict;
  MustThrow([&] { (void)DecodeDatasetResource(packed, strict); });
  auto corrupted = packed;
  corrupted[corrupted.size() - 3u] ^= std::byte{0x80};
  MustThrow([&] { (void)DecodeDatasetResource(corrupted, limits); });
}

void TestMalformedDeflate() {
  const std::array reserved_type{std::byte{0x07}};
  MustThrow([&] { (void)InflateRawDeflate(reserved_type); });
  const std::array truncated_stored{
      std::byte{0x01}, std::byte{0x05}, std::byte{0x00}, std::byte{0xfa}};
  MustThrow([&] { (void)InflateRawDeflate(truncated_stored); });
  const std::array valid_stored{
      std::byte{0x01}, std::byte{0x01}, std::byte{0x00}, std::byte{0xfe},
      std::byte{0xff}, std::byte{'x'}};
  std::vector<std::byte> trailing(valid_stored.begin(), valid_stored.end());
  trailing.push_back(std::byte{0});
  MustThrow([&] { (void)InflateRawDeflate(trailing); });
}

}  // namespace

int main() {
  TestStoredAndFixedBlocks();
  TestDynamicHuffmanAndLongBackReferences();
  TestZipLocalRecord();
  TestDatasetEnvelopeAndGroupIntegration();
  TestMalformedDeflate();
  return 0;
}
