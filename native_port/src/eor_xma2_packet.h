#pragma once

// Pure XMA2 byte-stream navigation for a future NativePC decoder.
// Deliberately excludes XMA_CONTEXT_DATA, Xbox import ABI, hardware state,
// guest pointers and APU scheduling. It only parses authenticated file bytes.

#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <span>

namespace hulk::eor::audio {

struct Xma2PacketHeader final {
  std::uint8_t frame_count = 0;
  std::uint16_t first_frame_offset_in_data_bits = 0;
  std::uint8_t metadata = 0;
  std::uint8_t packet_skip_count = 0;

  [[nodiscard]] constexpr std::uint32_t FirstFrameBitOffset() const noexcept {
    return 32u + first_frame_offset_in_data_bits;
  }
  [[nodiscard]] constexpr bool HasMetadata() const noexcept {
    return metadata == 1u;
  }
};

struct Xma2BlockLocation final {
  std::size_t block_index = 0;
  std::uint32_t sample_offset = 0;
};

struct Xma2DecodePosition final {
  std::size_t bit_offset = 0;
  std::uint32_t subframe = 0;
};

class Xma2PacketReader final {
 public:
  static constexpr std::size_t kPacketBytes = 2048u;
  static constexpr std::size_t kPacketBits = kPacketBytes * 8u;
  static constexpr std::uint32_t kSamplesPerFrame = 512u;
  static constexpr std::uint32_t kSamplesPerSubframe = 128u;
  static constexpr std::uint16_t kFinalFrameMarker = 0x7FFFu;

  [[nodiscard]] static std::optional<Xma2PacketHeader> ReadPacketHeader(
      std::span<const std::byte> packet) noexcept {
    if (packet.size() < 4u) return std::nullopt;
    const std::uint32_t word = ReadBe32(packet, 0);
    return Xma2PacketHeader{
        static_cast<std::uint8_t>((word >> 26u) & 0x3Fu),
        static_cast<std::uint16_t>((word >> 11u) & 0x7FFFu),
        static_cast<std::uint8_t>((word >> 8u) & 0x7u),
        static_cast<std::uint8_t>(word & 0xFFu)};
  }

  [[nodiscard]] static std::optional<std::uint16_t> ReadFrameLengthBits(
      std::span<const std::byte> bytes, std::uint32_t bit_offset) noexcept {
    constexpr std::uint32_t kFieldBits = 15u;
    const std::uint64_t available = static_cast<std::uint64_t>(bytes.size()) * 8u;
    if (static_cast<std::uint64_t>(bit_offset) + kFieldBits > available)
      return std::nullopt;
    std::uint16_t result = 0;
    for (std::uint32_t i = 0; i < kFieldBits; ++i) {
      const std::uint64_t position = static_cast<std::uint64_t>(bit_offset) + i;
      const auto byte_index = static_cast<std::size_t>(position >> 3u);
      const auto bit_in_byte = 7u - static_cast<std::uint32_t>(position & 7u);
      const auto value = std::to_integer<std::uint8_t>(bytes[byte_index]);
      result = static_cast<std::uint16_t>((static_cast<std::uint32_t>(result) << 1u) |
                                          ((value >> bit_in_byte) & 1u));
    }
    return result;
  }

  [[nodiscard]] static constexpr bool IsFinalFrameMarker(
      std::uint16_t length) noexcept {
    return length == kFinalFrameMarker;
  }

  // First packet for stream N is packet N; subsequent packets are found by
  // following PacketSkipCount + 1. The 0xFF sentinel advances one physical
  // packet. This indexer only resolves frame starts whose preceding frame
  // headers/bodies end within the same 2 KB packet; split-frame assembly is a
  // separate operation and must use the next packet in this stream, not the
  // next physically adjacent packet in the file.
  [[nodiscard]] static std::optional<std::size_t> FindFrameBitPosition(
      std::span<const std::byte> block, std::uint32_t stream_index,
      std::uint32_t desired_frame) noexcept {
    if (block.empty() || block.size() % kPacketBytes != 0u ||
        block.size() > std::numeric_limits<std::size_t>::max() / 8u)
      return std::nullopt;
    const std::size_t packet_count = block.size() / kPacketBytes;
    std::size_t packet_index = stream_index;
    if (packet_index >= packet_count) return std::nullopt;

    std::uint64_t frames_before = 0;
    for (;;) {
      const std::size_t packet_offset = packet_index * kPacketBytes;
      const auto packet = block.subspan(packet_offset, kPacketBytes);
      const auto header = ReadPacketHeader(packet);
      if (!header) return std::nullopt;

      // A full-packet skip is a control marker, not a data packet. Xenia's
      // decoder advances by one physical packet for this sentinel.
      if (header->packet_skip_count != 0xFFu) {
        if (!header->HasMetadata()) return std::nullopt;
        const std::uint64_t frame_end = frames_before + header->frame_count;
        if (desired_frame < frame_end) {
          const std::uint64_t relative_frame =
              static_cast<std::uint64_t>(desired_frame) - frames_before;
          std::uint32_t bit_offset = header->FirstFrameBitOffset();
          if (bit_offset >= kPacketBits) return std::nullopt;
          for (std::uint64_t i = 0; i < relative_frame; ++i) {
            // Do not read through the next physical packet: that packet may
            // belong to another interleaved stream. Split headers require a
            // stream-aware assembler and are rejected here rather than read
            // from unrelated packet bytes.
            if (bit_offset > kPacketBits - 15u) return std::nullopt;
            const auto length = ReadFrameLengthBits(packet, bit_offset);
            if (!length || IsFinalFrameMarker(*length) || *length == 0u ||
                *length > kPacketBits - bit_offset)
              return std::nullopt;
            bit_offset += *length;
          }
          const std::size_t absolute = packet_index * kPacketBits + bit_offset;
          if (absolute >= block.size() * 8u) return std::nullopt;
          return absolute;
        }
        frames_before = frame_end;
      }

      const std::size_t step = NextPacketStep(*header);
      if (step > packet_count - packet_index - 1u) return std::nullopt;
      packet_index += step;
    }
  }

  [[nodiscard]] static std::optional<std::size_t> FindLastFrameBitPosition(
      std::span<const std::byte> block, std::uint32_t stream_index) noexcept {
    if (block.empty() || block.size() % kPacketBytes != 0u ||
        block.size() > std::numeric_limits<std::size_t>::max() / 8u)
      return std::nullopt;
    const std::size_t packet_count = block.size() / kPacketBytes;
    std::size_t packet_index = stream_index;
    if (packet_index >= packet_count) return std::nullopt;

    // Keep the last actual frame position encountered in this stream. A
    // trailing empty/full-skip packet does not encode the reverse distance to
    // the previous stream packet; its own skip field points forward.
    std::optional<std::size_t> last_frame;
    for (;;) {
      const std::size_t packet_offset = packet_index * kPacketBytes;
      const auto packet = block.subspan(packet_offset, kPacketBytes);
      const auto header = ReadPacketHeader(packet);
      if (!header) return std::nullopt;

      if (header->packet_skip_count != 0xFFu) {
        if (!header->HasMetadata()) return std::nullopt;
        if (header->frame_count != 0u) {
          std::uint32_t bit_offset = header->FirstFrameBitOffset();
          if (bit_offset >= kPacketBits) return std::nullopt;
          for (std::uint32_t frame = 1u; frame < header->frame_count; ++frame) {
            if (bit_offset > kPacketBits - 15u) return std::nullopt;
            const auto length = ReadFrameLengthBits(packet, bit_offset);
            if (!length || IsFinalFrameMarker(*length) || *length == 0u ||
                *length > kPacketBits - bit_offset)
              return std::nullopt;
            bit_offset += *length;
          }
          last_frame = packet_index * kPacketBits + bit_offset;
        }
      }

      const std::size_t step = NextPacketStep(*header);
      if (step > packet_count - packet_index - 1u) break;
      packet_index += step;
    }
    return last_frame;
  }

  // Seek-table entries are BE cumulative decoded sample totals; exact equality
  // selects the next block because each block covers [previous,total).
  [[nodiscard]] static std::optional<Xma2BlockLocation> FindBlockContainingSample(
      std::span<const std::byte> seek_table_be,
      std::uint32_t desired_sample) noexcept {
    if (seek_table_be.empty() || (seek_table_be.size() % 4u) != 0u)
      return std::nullopt;
    const std::size_t count = seek_table_be.size() / 4u;
    std::uint32_t previous = 0;
    for (std::size_t i = 0; i < count; ++i) {
      const auto total = ReadBe32(seek_table_be, i * 4u);
      if (total < previous) return std::nullopt;
      previous = total;
    }
    previous = 0;
    for (std::size_t i = 0; i < count; ++i) {
      const auto total = ReadBe32(seek_table_be, i * 4u);
      if (total > desired_sample) return Xma2BlockLocation{i, desired_sample - previous};
      previous = total;
    }
    return std::nullopt;
  }

  [[nodiscard]] static std::optional<Xma2DecodePosition> FindDecodePositionForSample(
      std::span<const std::byte> block, std::uint32_t stream_index,
      std::uint32_t desired_sample) noexcept {
    const std::uint32_t frame = desired_sample / kSamplesPerFrame;
    const std::uint32_t subframe =
        (desired_sample % kSamplesPerFrame) / kSamplesPerSubframe;
    const auto bit = FindFrameBitPosition(block, stream_index, frame);
    if (!bit) return std::nullopt;
    return Xma2DecodePosition{*bit, subframe};
  }

 private:
  // XMA2 0xFF is a full-packet-skip marker, not a literal skip count.
  // Xenia's XmaContextNew advances to the next sequential packet for this
  // sentinel; ordinary values still mean PacketSkipCount + 1.
  static constexpr std::size_t NextPacketStep(
      const Xma2PacketHeader& header) noexcept {
    return header.packet_skip_count == 0xFFu
               ? 1u
               : static_cast<std::size_t>(header.packet_skip_count) + 1u;
  }

  static std::uint32_t ReadBe32(std::span<const std::byte> bytes,
                                std::size_t offset) noexcept {
    return (std::uint32_t(std::to_integer<std::uint8_t>(bytes[offset])) << 24u) |
           (std::uint32_t(std::to_integer<std::uint8_t>(bytes[offset + 1u])) << 16u) |
           (std::uint32_t(std::to_integer<std::uint8_t>(bytes[offset + 2u])) << 8u) |
           std::uint32_t(std::to_integer<std::uint8_t>(bytes[offset + 3u]));
  }
};

}  // namespace hulk::eor::audio
