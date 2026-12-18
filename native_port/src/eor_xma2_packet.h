#pragma once

// Pure XMA2 byte-stream navigation for a future NativePC decoder.
// Deliberately excludes XMA_CONTEXT_DATA, Xbox import ABI, hardware state,
// guest pointers and APU scheduling. It only parses authenticated file bytes.

#include <cstddef>
#include <algorithm>
#include <array>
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

struct Xma2StreamPosition final {
  std::size_t packet_index = 0;
  std::uint32_t bit_offset = 0;
};

struct Xma2FrameDescriptor final {
  std::uint16_t frame_length_bits = 0;
  std::uint8_t padding_start_bits = 0;
  std::uint8_t padding_end_bits = 0;
  std::size_t decoder_packet_bytes = 0;
  std::size_t end_packet_index = 0;
  std::uint32_t end_bit_offset = 0;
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

  // First packet for stream N is packet N; subsequent packets follow the
  // target game's recovered PacketSkipCount + 1 operation (including 0xFF,
  // which advances 256 packet slots). This is intentionally distinct from
  // Xenia's decoder-internal 0xFF full-packet-skip heuristic. The indexer
  // only resolves frame starts whose preceding frame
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

      const std::size_t step = NextPacketStep(*header);
      if (step > packet_count - packet_index - 1u) break;
      packet_index += step;
    }
    return last_frame;
  }

  // Describe one XMA frame at a physical packet/bit position. Frame-length
  // fields and frame payloads may cross packet boundaries; continuation data
  // is read from the next packet in the same stream, after its 4-byte header.
  [[nodiscard]] static std::optional<Xma2FrameDescriptor> DescribeFrame(
      std::span<const std::byte> block, std::size_t packet_index,
      std::uint32_t frame_bit_offset) noexcept {
    if (frame_bit_offset < 32u || frame_bit_offset >= kPacketBits)
      return std::nullopt;
    const auto frame_length =
        ReadStreamFrameLength(block, packet_index, frame_bit_offset);
    if (!frame_length || *frame_length == 0u ||
        IsFinalFrameMarker(*frame_length)) {
      return std::nullopt;
    }

    const std::uint8_t padding_start =
        static_cast<std::uint8_t>(frame_bit_offset & 7u);
    const std::uint32_t padded_frame_bits =
        static_cast<std::uint32_t>(padding_start) + *frame_length;
    const std::uint8_t padding_end =
        static_cast<std::uint8_t>((8u - (padded_frame_bits & 7u)) & 7u);
    const std::size_t packet_bytes =
        1u + static_cast<std::size_t>((padded_frame_bits + 7u) / 8u);

    const auto end = AdvanceStreamBits(
        block, packet_index, frame_bit_offset, *frame_length);
    if (!end) return std::nullopt;

    return Xma2FrameDescriptor{
        *frame_length, padding_start, padding_end, packet_bytes,
        end->packet_index, end->bit_offset};
  }

  // Construct the one-byte-padding + raw XMA frame packet expected by
  // frame-oriented decoders such as AV_CODEC_ID_XMAFRAMES. The caller owns
  // storage and can keep allocation/decoding off the XAudio2 callback.
  [[nodiscard]] static bool WriteDecoderFramePacket(
      std::span<const std::byte> block, std::size_t packet_index,
      std::uint32_t frame_bit_offset,
      std::span<std::byte> decoder_packet) noexcept {
    const auto descriptor =
        DescribeFrame(block, packet_index, frame_bit_offset);
    if (!descriptor || decoder_packet.size() < descriptor->decoder_packet_bytes)
      return false;

    auto output = decoder_packet.first(descriptor->decoder_packet_bytes);
    std::fill(output.begin(), output.end(), std::byte{0});
    output[0] = std::byte(
        (static_cast<std::uint32_t>(descriptor->padding_start_bits) << 5u) |
        (static_cast<std::uint32_t>(descriptor->padding_end_bits) << 2u));

    return CopyStreamBits(
        block, packet_index, frame_bit_offset, descriptor->frame_length_bits,
        output.subspan(1u),
        descriptor->padding_start_bits);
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
  [[nodiscard]] static std::optional<Xma2StreamPosition> AdvanceStreamBits(
      std::span<const std::byte> block, std::size_t packet_index,
      std::uint32_t bit_offset, std::uint32_t bit_count) noexcept {
    if (block.empty() || block.size() % kPacketBytes != 0u ||
        block.size() > std::numeric_limits<std::size_t>::max() / 8u ||
        bit_offset < 32u || bit_offset > kPacketBits) {
      return std::nullopt;
    }
    const std::size_t packet_count = block.size() / kPacketBytes;
    if (packet_index >= packet_count) return std::nullopt;

    std::uint32_t remaining = bit_count;
    for (;;) {
      const auto packet = block.subspan(packet_index * kPacketBytes,
                                         kPacketBytes);
      const auto header = ReadPacketHeader(packet);
      if (!header || !header->HasMetadata()) return std::nullopt;

      const std::uint32_t available = kPacketBits - bit_offset;
      if (remaining <= available) {
        return Xma2StreamPosition{packet_index, bit_offset + remaining};
      }
      remaining -= available;

      const std::size_t step =
          static_cast<std::size_t>(header->packet_skip_count) + 1u;
      if (step > packet_count - packet_index - 1u) return std::nullopt;
      packet_index += step;
      bit_offset = 32u;
    }
  }

  [[nodiscard]] static bool CopyStreamBits(
      std::span<const std::byte> block, std::size_t packet_index,
      std::uint32_t bit_offset, std::uint32_t bit_count,
      std::span<std::byte> destination,
      std::uint32_t destination_bit_offset) noexcept {
    const std::uint64_t destination_end =
        static_cast<std::uint64_t>(destination_bit_offset) + bit_count;
    if (destination_end >
        static_cast<std::uint64_t>(destination.size()) * 8u ||
        !AdvanceStreamBits(block, packet_index, bit_offset, bit_count)) {
      return false;
    }

    for (std::uint32_t i = 0; i < bit_count; ++i) {
      if (bit_offset == kPacketBits) {
        const auto packet = block.subspan(packet_index * kPacketBytes,
                                          kPacketBytes);
        const auto header = ReadPacketHeader(packet);
        if (!header || !header->HasMetadata()) return false;
        const std::size_t step =
            static_cast<std::size_t>(header->packet_skip_count) + 1u;
        const std::size_t packet_count = block.size() / kPacketBytes;
        if (step > packet_count - packet_index - 1u) return false;
        packet_index += step;
        bit_offset = 32u;
      }

      const std::size_t source_byte =
          packet_index * kPacketBytes + (bit_offset >> 3u);
      const std::uint32_t source_shift = 7u - (bit_offset & 7u);
      const std::uint32_t bit =
          (std::to_integer<std::uint8_t>(block[source_byte]) >> source_shift) &
          1u;

      const std::uint32_t target_position = destination_bit_offset + i;
      const std::size_t target_byte = target_position >> 3u;
      const std::uint32_t target_shift = 7u - (target_position & 7u);
      const std::uint8_t old_value =
          std::to_integer<std::uint8_t>(destination[target_byte]);
      const std::uint8_t mask =
          static_cast<std::uint8_t>(1u << target_shift);
      destination[target_byte] =
          std::byte(bit ? static_cast<std::uint8_t>(old_value | mask)
                        : static_cast<std::uint8_t>(old_value & ~mask));
      ++bit_offset;
    }
    return true;
  }

  [[nodiscard]] static std::optional<std::uint16_t> ReadStreamFrameLength(
      std::span<const std::byte> block, std::size_t packet_index,
      std::uint32_t frame_bit_offset) noexcept {
    std::array<std::byte, 2> packed{};
    if (!CopyStreamBits(block, packet_index, frame_bit_offset, 15u,
                        packed, 0u)) {
      return std::nullopt;
    }
    return ReadFrameLengthBits(packed, 0u);
  }

  // Match the recovered Hulk USA caller: byte 3 is added to the current
  // per-stream slot, then incremented. Do not substitute Xenia's separate
  // decoder-internal 0xFF packet heuristic for this game-level operation.
  static constexpr std::size_t NextPacketStep(
      const Xma2PacketHeader& header) noexcept {
    return static_cast<std::size_t>(header.packet_skip_count) + 1u;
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
