#include "eor_xma2_context.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <span>
#include <vector>

namespace {
void Check(bool condition, const char* expression, int line) {
  if (!condition) {
    std::cerr << "FAIL line " << line << ": " << expression << '\n';
    std::exit(1);
  }
}
#define CHECK(expression) Check((expression), #expression, __LINE__)

std::uint32_t ReadWord(const std::array<std::byte, 64>& data,
                       std::size_t offset) {
  return (std::uint32_t(std::to_integer<std::uint8_t>(data[offset])) << 24u) |
         (std::uint32_t(std::to_integer<std::uint8_t>(data[offset + 1u])) << 16u) |
         (std::uint32_t(std::to_integer<std::uint8_t>(data[offset + 2u])) << 8u) |
         std::uint32_t(std::to_integer<std::uint8_t>(data[offset + 3u]));
}

void WriteWord(std::array<std::byte, 64>& data, std::size_t offset,
               std::uint32_t value) {
  data[offset] = std::byte((value >> 24u) & 0xFFu);
  data[offset + 1u] = std::byte((value >> 16u) & 0xFFu);
  data[offset + 2u] = std::byte((value >> 8u) & 0xFFu);
  data[offset + 3u] = std::byte(value & 0xFFu);
}

void TestReadMasksStatusBits() {
  std::array<std::byte, 64> context{};
  WriteWord(context, 8, 0xD2345678u);
  const auto value = hulk::xma::ContextFields::ReadInputBufferReadOffset(context);
  CHECK(value.has_value());
  CHECK(*value == 0x02345678u);
}

void TestWritePreservesStatusBitsAndBigEndianEncoding() {
  std::array<std::byte, 64> context{};
  WriteWord(context, 8, 0xD2345678u);
  CHECK(hulk::xma::ContextFields::WriteInputBufferReadOffset(context, 0x01234567u));
  CHECK(ReadWord(context, 8) == 0xD1234567u);
  const auto value = hulk::xma::ContextFields::ReadInputBufferReadOffset(context);
  CHECK(value.has_value());
  CHECK(*value == 0x01234567u);
}

void TestBoundaryValues() {
  std::array<std::byte, 64> context{};
  WriteWord(context, 8, 0xA0000000u);
  CHECK(hulk::xma::ContextFields::WriteInputBufferReadOffset(context, 0u));
  CHECK(ReadWord(context, 8) == 0xA0000000u);
  CHECK(hulk::xma::ContextFields::WriteInputBufferReadOffset(
      context, hulk::xma::ContextFields::kInputBufferReadOffsetMask));
  CHECK(ReadWord(context, 8) == 0xA3FFFFFFu);
}

void TestRejectsShortContextAndOverflowWithoutMutation() {
  std::array<std::byte, 64> context{};
  WriteWord(context, 8, 0x6ABCDEF0u);
  const auto before = context;
  CHECK(!hulk::xma::ContextFields::ReadInputBufferReadOffset(
      std::span<const std::byte>(context).first(63)).has_value());
  CHECK(!hulk::xma::ContextFields::WriteInputBufferReadOffset(
      std::span<std::byte>(context).first(63), 1u));
  CHECK(!hulk::xma::ContextFields::WriteInputBufferReadOffset(
      context, 0x04000000u));
  CHECK(context == before);
}

void TestXmaResourceCursorAndOutputStateFields() {
  std::array<std::byte, 64> context{};
  // DWORD 0: input-buffer 1 valid (bit 21) plus output write cursor (bits 27-31).
  WriteWord(context, 0, 0xA0123456u);
  CHECK(hulk::xma::ContextFields::IsInputBuffer1Valid(context).has_value());
  CHECK(!*hulk::xma::ContextFields::IsInputBuffer1Valid(context));
  CHECK(*hulk::xma::ContextFields::ReadOutputBufferWriteOffset(context) == 0x14u);
  CHECK(hulk::xma::ContextFields::SetInputBuffer1Valid(context));
  CHECK(*hulk::xma::ContextFields::IsInputBuffer1Valid(context));
  CHECK(ReadWord(context, 0) == 0xA0323456u);

  // DWORD 1 bit 31 is output-valid; DWORD 9 bits 0-4 are read cursor.
  WriteWord(context, 4, 0x7FFFFFFFu);
  WriteWord(context, 36, 0xABCDE015u);
  CHECK(!*hulk::xma::ContextFields::IsOutputBufferValid(context));
  CHECK(*hulk::xma::ContextFields::ReadOutputBufferReadOffset(context) == 0x15u);
  WriteWord(context, 4, 0xFFFFFFFFu);
  CHECK(*hulk::xma::ContextFields::IsOutputBufferValid(context));
}

void WriteBits(std::span<std::byte> destination, std::uint32_t bit_offset,
               std::uint32_t bit_count, std::uint32_t value) {
  for (std::uint32_t bit = 0; bit < bit_count; ++bit) {
    const std::uint32_t source_shift = bit_count - 1u - bit;
    const std::uint32_t value_bit = (value >> source_shift) & 1u;
    const std::uint32_t position = bit_offset + bit;
    const std::size_t byte_index = position >> 3u;
    const std::uint32_t bit_in_byte = 7u - (position & 7u);
    auto current = std::to_integer<std::uint8_t>(destination[byte_index]);
    const auto mask = static_cast<std::uint8_t>(1u << bit_in_byte);
    current = value_bit ? static_cast<std::uint8_t>(current | mask)
                        : static_cast<std::uint8_t>(current & ~mask);
    destination[byte_index] = std::byte{current};
  }
}

void TestXma2PacketHeaderFieldsAndFirstFrameOffset() {
  // Published XMA2 example: 0x30107902 decodes to 12 frames, offset 527,
  // metadata signature 1 and packet skip count 2. Absolute bit offset is 559.
  const std::array<std::byte, 4> packet{
      std::byte{0x30}, std::byte{0x10}, std::byte{0x79}, std::byte{0x02}};
  const auto header = hulk::xma::ContextFields::ReadXma2PacketHeader(packet);
  CHECK(header.has_value());
  CHECK(header->frame_count == 12u);
  CHECK(header->first_frame_offset_in_data_bits == 527u);
  CHECK(header->metadata == 1u);
  CHECK(header->HasXma2Metadata());
  CHECK(header->packet_skip_count == 2u);
  CHECK(header->FirstFrameBitOffset() == 559u);
  const auto offset =
      hulk::xma::ContextFields::ReadXma2PacketFirstFrameBitOffset(packet);
  CHECK(offset.has_value());
  CHECK(*offset == 559u);
  CHECK(!hulk::xma::ContextFields::ReadXma2PacketHeader(
      std::span<const std::byte>(packet).first(3)).has_value());
}

void TestPacketSkipAdvancesAndClearsConsumedHeaderByte() {
  std::array<std::byte, 4> packet{
      std::byte{0x30}, std::byte{0x10}, std::byte{0x79}, std::byte{0x02}};
  const auto before = packet;
  const auto next =
      hulk::xma::ContextFields::ConsumePacketSkipCount(packet, 7u);
  CHECK(next.has_value());
  CHECK(*next == 10u);
  CHECK(packet[0] == before[0]);
  CHECK(packet[1] == before[1]);
  CHECK(packet[2] == before[2]);
  CHECK(packet[3] == std::byte{0});
}

void TestPacketSkipRejectsOverflowWithoutClearingHeader() {
  std::array<std::byte, 4> packet{
      std::byte{0x30}, std::byte{0x10}, std::byte{0x79}, std::byte{0x02}};
  const auto before = packet;
  CHECK(!hulk::xma::ContextFields::ConsumePacketSkipCount(
      packet, UINT32_MAX - 2u).has_value());
  CHECK(packet == before);
  CHECK(!hulk::xma::ContextFields::ConsumePacketSkipCount(
      std::span<std::byte>(packet).first(3), 0u).has_value());
  CHECK(packet == before);
}

void WriteXma2Header(std::span<std::byte> packet, std::uint8_t frame_count,
                     std::uint16_t first_frame_offset,
                     std::uint8_t metadata, std::uint8_t skip_count) {
  const std::uint32_t word =
      (static_cast<std::uint32_t>(frame_count) << 26u) |
      (static_cast<std::uint32_t>(first_frame_offset) << 11u) |
      (static_cast<std::uint32_t>(metadata) << 8u) | skip_count;
  packet[0] = std::byte((word >> 24u) & 0xFFu);
  packet[1] = std::byte((word >> 16u) & 0xFFu);
  packet[2] = std::byte((word >> 8u) & 0xFFu);
  packet[3] = std::byte(word & 0xFFu);
}

void TestInterleavedStreamFrameSeekUsesPacketSkipCount() {
  std::vector<std::byte> block(3u * hulk::xma::ContextFields::kXmaBytesPerPacket);
  constexpr std::size_t packet_bytes = hulk::xma::ContextFields::kXmaBytesPerPacket;
  auto packet0 = std::span<std::byte>(block).subspan(0u, packet_bytes);
  auto packet1 = std::span<std::byte>(block).subspan(packet_bytes, packet_bytes);
  auto packet2 = std::span<std::byte>(block).subspan(2u * packet_bytes, packet_bytes);
  WriteXma2Header(packet0, 1u, 0u, 1u, 1u);
  WriteXma2Header(packet1, 1u, 0u, 1u, 0u);
  WriteXma2Header(packet2, 2u, 0u, 1u, 0u);
  WriteBits(packet2, 32u, 15u, 512u);

  const auto bit_position =
      hulk::xma::ContextFields::FindFrameBitPosition(block, 0u, 2u);
  CHECK(bit_position.has_value());
  CHECK(*bit_position == 2u * hulk::xma::ContextFields::kXmaBitsPerPacket + 544u);

  const std::uint32_t sample = 2u * 512u + 3u * 128u + 17u;
  const auto decode = hulk::xma::ContextFields::FindDecodePositionForSample(
      block, 0u, sample);
  CHECK(decode.has_value());
  CHECK(decode->bit_offset == *bit_position);
  CHECK(decode->subframe == 3u);
}

void TestInterleavedFrameSeekRejectsInvalidBlocksAndOffsets() {
  std::vector<std::byte> block(2u * hulk::xma::ContextFields::kXmaBytesPerPacket);
  constexpr std::size_t packet_bytes = hulk::xma::ContextFields::kXmaBytesPerPacket;
  WriteXma2Header(std::span<std::byte>(block).first(packet_bytes), 1u, 0u, 1u, 2u);
  CHECK(!hulk::xma::ContextFields::FindFrameBitPosition(block, 0u, 1u).has_value());
  CHECK(!hulk::xma::ContextFields::FindFrameBitPosition(block, 2u, 0u).has_value());
  CHECK(!hulk::xma::ContextFields::FindFrameBitPosition(
      std::span<const std::byte>(block).first(block.size() - 1u), 0u, 0u).has_value());

  WriteXma2Header(std::span<std::byte>(block).first(packet_bytes), 2u, 0u, 1u, 0u);
  WriteBits(std::span<std::byte>(block).first(packet_bytes), 32u, 15u, 0x7FFFu);
  CHECK(!hulk::xma::ContextFields::FindFrameBitPosition(block, 0u, 1u).has_value());

  WriteXma2Header(std::span<std::byte>(block).first(packet_bytes), 1u, 0u, 0u, 0u);
  CHECK(!hulk::xma::ContextFields::FindFrameBitPosition(block, 0u, 0u).has_value());
}

void TestXmaFrameLengthFieldAtAlignedAndUnalignedPositions() {
  std::array<std::byte, 8> packet{};
  WriteBits(packet, 0u, 15u, 0x1234u);
  const auto aligned =
      hulk::xma::ContextFields::ReadXmaFrameLengthInBits(packet, 0u);
  CHECK(aligned.has_value());
  CHECK(*aligned == 0x1234u);

  WriteBits(packet, 13u, 15u, 0x4567u);
  const auto unaligned =
      hulk::xma::ContextFields::ReadXmaFrameLengthInBits(packet, 13u);
  CHECK(unaligned.has_value());
  CHECK(*unaligned == 0x4567u);

  WriteBits(packet, 37u, 15u, 0x7FFFu);
  const auto terminal =
      hulk::xma::ContextFields::ReadXmaFrameLengthInBits(packet, 37u);
  CHECK(terminal.has_value());
  CHECK(hulk::xma::ContextFields::IsXmaFinalFrameMarker(*terminal));
  CHECK(!hulk::xma::ContextFields::ReadXmaFrameLengthInBits(packet, 50u).has_value());
}

std::uint16_t ReadXmaFrameLengthReference(std::span<const std::byte> packet,
                                          std::uint32_t bit_position) {
  const std::size_t byte_position = bit_position / 8u;
  const std::uint32_t bit_offset = bit_position % 8u;
  if (bit_offset < 2u) {
    const std::uint32_t region =
        (static_cast<std::uint32_t>(std::to_integer<std::uint8_t>(packet[byte_position])) << 8u) |
        std::to_integer<std::uint8_t>(packet[byte_position + 1u]);
    return static_cast<std::uint16_t>((region >> (1u - bit_offset)) & 0x7FFFu);
  }
  const std::uint32_t region =
      (static_cast<std::uint32_t>(std::to_integer<std::uint8_t>(packet[byte_position])) << 16u) |
      (static_cast<std::uint32_t>(std::to_integer<std::uint8_t>(packet[byte_position + 1u])) << 8u) |
      std::to_integer<std::uint8_t>(packet[byte_position + 2u]);
  return static_cast<std::uint16_t>((region >> (9u - bit_offset)) & 0x7FFFu);
}

void TestFrameLengthReaderCanCrossPacketBoundary() {
  constexpr std::size_t packet_bytes =
      hulk::xma::ContextFields::kXmaBytesPerPacket;
  std::array<std::byte, packet_bytes + 4u> contiguous{};
  constexpr std::uint32_t bit_offset =
      static_cast<std::uint32_t>(packet_bytes * 8u - 7u);
  WriteBits(contiguous, bit_offset, 15u, 0x2345u);
  const auto actual = hulk::xma::ContextFields::ReadXmaFrameLengthInBits(
      contiguous, bit_offset);
  CHECK(actual.has_value());
  CHECK(*actual == 0x2345u);

  const auto truncated = hulk::xma::ContextFields::ReadXmaFrameLengthInBits(
      std::span<const std::byte>(contiguous).first(packet_bytes), bit_offset);
  CHECK(!truncated.has_value());
}

void TestFrameLengthReaderMatchesReferenceAtEveryBitAlignment() {
  std::array<std::byte, 128> packet{};
  std::uint32_t state = 0xC001D00Du;
  for (auto& byte : packet) {
    state = state * 1664525u + 1013904223u;
    byte = std::byte((state >> 24u) & 0xFFu);
  }
  const std::uint32_t final_bit_position =
      static_cast<std::uint32_t>(packet.size() * 8u - 15u);
  for (std::uint32_t bit_position = 0;
       bit_position <= final_bit_position; ++bit_position) {
    const auto actual = hulk::xma::ContextFields::ReadXmaFrameLengthInBits(
        packet, bit_position);
    CHECK(actual.has_value());
    CHECK(*actual == ReadXmaFrameLengthReference(packet, bit_position));
  }
}

void TestFrameSeekAllowsPreviousFrameToSpanPacketBoundary() {
  constexpr std::size_t packet_bytes =
      hulk::xma::ContextFields::kXmaBytesPerPacket;
  std::vector<std::byte> block(2u * packet_bytes);
  auto packet0 = std::span<std::byte>(block).first(packet_bytes);
  WriteXma2Header(packet0, 2u, 15968u, 1u, 0u);
  WriteBits(block, 16000u, 15u, 512u);
  const auto position =
      hulk::xma::ContextFields::FindFrameBitPosition(block, 0u, 1u);
  CHECK(position.has_value());
  CHECK(*position == 16512u);
}

void TestFindLastFrameBitPositionSkipsTrailingEmptyPacket() {
  constexpr std::size_t packet_bytes =
      hulk::xma::ContextFields::kXmaBytesPerPacket;
  std::vector<std::byte> block(3u * packet_bytes);
  auto packet0 = std::span<std::byte>(block).subspan(0u, packet_bytes);
  auto packet1 = std::span<std::byte>(block).subspan(packet_bytes, packet_bytes);
  auto packet2 = std::span<std::byte>(block).subspan(2u * packet_bytes, packet_bytes);
  WriteXma2Header(packet0, 2u, 0u, 1u, 1u);
  WriteXma2Header(packet1, 2u, 0u, 1u, 1u);
  WriteXma2Header(packet2, 0u, 0u, 1u, 1u);
  WriteBits(packet0, 32u, 15u, 512u);
  const auto last = hulk::xma::ContextFields::FindLastFrameBitPosition(block, 0u);
  CHECK(last.has_value());
  CHECK(*last == 544u);
}

void TestFindLastFrameBitPositionRejectsMissingPreviousPacket() {
  constexpr std::size_t packet_bytes =
      hulk::xma::ContextFields::kXmaBytesPerPacket;
  std::vector<std::byte> block(packet_bytes);
  WriteXma2Header(block, 0u, 0u, 1u, 0u);
  CHECK(!hulk::xma::ContextFields::FindLastFrameBitPosition(block, 0u).has_value());
}

void WriteBigEndianDword(std::span<std::byte> bytes, std::size_t offset,
                         std::uint32_t value) {
  bytes[offset] = std::byte((value >> 24u) & 0xFFu);
  bytes[offset + 1u] = std::byte((value >> 16u) & 0xFFu);
  bytes[offset + 2u] = std::byte((value >> 8u) & 0xFFu);
  bytes[offset + 3u] = std::byte(value & 0xFFu);
}

void TestFindBlockContainingSampleBigEndianBoundaries() {
  std::array<std::byte, 12> seek_table{};
  WriteBigEndianDword(seek_table, 0u, 512u);
  WriteBigEndianDword(seek_table, 4u, 1024u);
  WriteBigEndianDword(seek_table, 8u, 1536u);

  const auto first =
      hulk::xma::ContextFields::FindBlockContainingSample(seek_table, 0u);
  CHECK(first.has_value());
  CHECK(first->block_index == 0u);
  CHECK(first->sample_offset == 0u);

  const auto boundary =
      hulk::xma::ContextFields::FindBlockContainingSample(seek_table, 512u);
  CHECK(boundary.has_value());
  CHECK(boundary->block_index == 1u);
  CHECK(boundary->sample_offset == 0u);

  const auto last =
      hulk::xma::ContextFields::FindBlockContainingSample(seek_table, 1535u);
  CHECK(last.has_value());
  CHECK(last->block_index == 2u);
  CHECK(last->sample_offset == 511u);
  CHECK(!hulk::xma::ContextFields::FindBlockContainingSample(
      seek_table, 1536u).has_value());
}

void TestFindBlockContainingSampleRejectsMalformedTables() {
  std::array<std::byte, 8> non_monotonic{};
  WriteBigEndianDword(non_monotonic, 0u, 1024u);
  WriteBigEndianDword(non_monotonic, 4u, 512u);
  CHECK(!hulk::xma::ContextFields::FindBlockContainingSample(
      non_monotonic, 1100u).has_value());
  CHECK(!hulk::xma::ContextFields::FindBlockContainingSample(
      non_monotonic, 0u).has_value());
  CHECK(!hulk::xma::ContextFields::FindBlockContainingSample(
      std::span<const std::byte>(non_monotonic).first(7), 0u).has_value());
  CHECK(!hulk::xma::ContextFields::FindBlockContainingSample(
      std::span<const std::byte>(non_monotonic).first(0), 0u).has_value());
}


void TestInputBuffer0ValidTransitionsPreserveAdjacentFields() {
  std::array<std::byte, 64> context{};
  WriteWord(context, 0, 0xA0023456u);
  CHECK(hulk::xma::ContextFields::SetInputBuffer0Valid(context, true));
  CHECK(ReadWord(context, 0) == 0xA0123456u);
  CHECK(*hulk::xma::ContextFields::IsInputBuffer0Valid(context));
  CHECK(!*hulk::xma::ContextFields::IsInputBuffer1Valid(context));

  CHECK(hulk::xma::ContextFields::SetInputBuffer1Valid(context));
  CHECK(ReadWord(context, 0) == 0xA0323456u);
  CHECK(hulk::xma::ContextFields::SetInputBuffer0Valid(context, false));
  CHECK(ReadWord(context, 0) == 0xA0223456u);
  CHECK(!*hulk::xma::ContextFields::IsInputBuffer0Valid(context));
  CHECK(*hulk::xma::ContextFields::IsInputBuffer1Valid(context));
}

void TestOutputValidAndReadCursorTransitionsPreserveAdjacentFields() {
  std::array<std::byte, 64> context{};
  WriteWord(context, 4, 0x7FFFFFFFu);
  CHECK(hulk::xma::ContextFields::SetOutputBufferValid(context, true));
  CHECK(ReadWord(context, 4) == 0xFFFFFFFFu);
  CHECK(*hulk::xma::ContextFields::IsOutputBufferValid(context));
  CHECK(hulk::xma::ContextFields::SetOutputBufferValid(context, false));
  CHECK(ReadWord(context, 4) == 0x7FFFFFFFu);
  CHECK(!*hulk::xma::ContextFields::IsOutputBufferValid(context));

  WriteWord(context, 36, 0xABCDE015u);
  CHECK(hulk::xma::ContextFields::WriteOutputBufferReadOffset(context, 0x0Bu));
  CHECK(ReadWord(context, 36) == 0xABCDE00Bu);
  CHECK(*hulk::xma::ContextFields::ReadOutputBufferReadOffset(context) == 0x0Bu);
  const auto before = context;
  CHECK(!hulk::xma::ContextFields::WriteOutputBufferReadOffset(context, 0x20u));
  CHECK(context == before);
}

void TestXmaFieldReadersRejectShortContexts() {
  std::array<std::byte, 64> context{};
  const auto short_view = std::span<const std::byte>(context).first(63);
  CHECK(!hulk::xma::ContextFields::IsInputBuffer0Valid(short_view).has_value());
  CHECK(!hulk::xma::ContextFields::IsInputBuffer1Valid(short_view).has_value());
  CHECK(!hulk::xma::ContextFields::ReadOutputBufferWriteOffset(short_view).has_value());
  CHECK(!hulk::xma::ContextFields::ReadOutputBufferReadOffset(short_view).has_value());
  CHECK(!hulk::xma::ContextFields::IsOutputBufferValid(short_view).has_value());
  CHECK(!hulk::xma::ContextFields::SetInputBuffer0Valid(
      std::span<std::byte>(context).first(63), true));
  CHECK(!hulk::xma::ContextFields::WriteOutputBufferReadOffset(
      std::span<std::byte>(context).first(63), 0u));
  CHECK(!hulk::xma::ContextFields::SetOutputBufferValid(
      std::span<std::byte>(context).first(63), true));
  CHECK(!hulk::xma::ContextFields::SetInputBuffer1Valid(
      std::span<std::byte>(context).first(63)));
}

void TestOtherContextWordsRemainUntouched() {
  std::array<std::byte, 64> context{};
  for (std::size_t i = 0; i < context.size(); ++i) {
    context[i] = std::byte(static_cast<std::uint8_t>((i * 37u) & 0xFFu));
  }
  const auto before = context;
  CHECK(hulk::xma::ContextFields::WriteInputBufferReadOffset(context, 0x00123456u));
  for (std::size_t i = 0; i < context.size(); ++i) {
    if (i >= 8u && i < 12u) continue;
    CHECK(context[i] == before[i]);
  }
  CHECK((ReadWord(context, 8) & 0xFC000000u) ==
        (ReadWord(before, 8) & 0xFC000000u));
}
}  // namespace

int main() {
  TestReadMasksStatusBits();
  TestWritePreservesStatusBitsAndBigEndianEncoding();
  TestBoundaryValues();
  TestRejectsShortContextAndOverflowWithoutMutation();
  TestXmaResourceCursorAndOutputStateFields();
  TestInputBuffer0ValidTransitionsPreserveAdjacentFields();
  TestOutputValidAndReadCursorTransitionsPreserveAdjacentFields();
  TestXma2PacketHeaderFieldsAndFirstFrameOffset();
  TestPacketSkipAdvancesAndClearsConsumedHeaderByte();
  TestPacketSkipRejectsOverflowWithoutClearingHeader();
  TestInterleavedStreamFrameSeekUsesPacketSkipCount();
  TestInterleavedFrameSeekRejectsInvalidBlocksAndOffsets();
  TestXmaFrameLengthFieldAtAlignedAndUnalignedPositions();
  TestFrameLengthReaderCanCrossPacketBoundary();
  TestFrameLengthReaderMatchesReferenceAtEveryBitAlignment();
  TestFrameSeekAllowsPreviousFrameToSpanPacketBoundary();
  TestFindLastFrameBitPositionSkipsTrailingEmptyPacket();
  TestFindLastFrameBitPositionRejectsMissingPreviousPacket();
  TestFindBlockContainingSampleBigEndianBoundaries();
  TestFindBlockContainingSampleRejectsMalformedTables();
  TestXmaFieldReadersRejectShortContexts();
  TestOtherContextWordsRemainUntouched();
  std::cout << "Hulk XMA context field tests passed\n";
  return 0;
}
