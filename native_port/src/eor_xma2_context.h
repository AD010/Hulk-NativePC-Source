#pragma once

// Narrow, endian-explicit accessors for the Xbox XMA_CONTEXT_DATA fields that
// are independently needed by the Hulk USA import migration. This is not an
// XMA decoder and intentionally does not model the hardware register bank.

#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <span>

namespace hulk::xma {

struct XmaDecodePosition final {
  std::size_t bit_offset = 0;
  std::uint32_t subframe = 0;
};

struct XmaBlockLocation final {
  std::size_t block_index = 0;
  std::uint32_t sample_offset = 0;
};

struct Xma2PacketHeader final {
  std::uint8_t frame_count = 0;
  std::uint16_t first_frame_offset_in_data_bits = 0;
  std::uint8_t metadata = 0;
  std::uint8_t packet_skip_count = 0;

  [[nodiscard]] constexpr std::uint32_t FirstFrameBitOffset() const noexcept {
    return 32u + first_frame_offset_in_data_bits;
  }

  [[nodiscard]] constexpr bool HasXma2Metadata() const noexcept {
    return metadata == 1u;
  }
};

class ContextFields final {
 public:
  static constexpr std::size_t kContextBytes = 64;
  static constexpr std::size_t kXmaBytesPerPacket = 2048;
  static constexpr std::size_t kXmaBitsPerPacket = kXmaBytesPerPacket * 8u;
  static constexpr std::uint32_t kXmaSamplesPerFrame = 512u;
  static constexpr std::uint32_t kXmaSamplesPerSubframe = 128u;
  static constexpr std::size_t kInputBufferReadOffsetByteOffset = 8;
  static constexpr std::size_t kInputAndOutputStateWordByteOffset = 0;
  static constexpr std::size_t kOutputStateWordByteOffset = 4;
  static constexpr std::size_t kOutputBufferReadOffsetByteOffset = 36;
  static constexpr std::size_t kXma2PacketHeaderBytes = 4;
  static constexpr std::uint32_t kXma2PacketHeaderBits = 32;
  static constexpr std::uint32_t kXma2FirstFrameOffsetMask = 0x7FFFu;
  static constexpr std::uint32_t kInputBuffer0ValidMask = 1u << 20u;
  static constexpr std::uint32_t kInputBuffer1ValidMask = 1u << 21u;
  static constexpr std::uint32_t kOutputBufferValidMask = 1u << 31u;
  static constexpr std::uint32_t kOutputBufferWriteOffsetMask = 0x1Fu << 27u;
  static constexpr std::uint32_t kOutputBufferReadOffsetMask = 0x1Fu;
  static constexpr std::uint32_t kInputBufferReadOffsetBits = 26;
  static constexpr std::uint32_t kInputBufferReadOffsetMask =
      (std::uint32_t{1} << kInputBufferReadOffsetBits) - 1u;
  static constexpr std::uint32_t kReservedAndStatusMask =
      ~kInputBufferReadOffsetMask;

  // The guest structure is stored as big-endian 32-bit words. In the original
  // XMA_CONTEXT_DATA layout, DWORD 2 bits [0, 25] are the read offset and
  // bits [26, 31] are independent status/error state.
  [[nodiscard]] static std::optional<std::uint32_t> ReadInputBufferReadOffset(
      std::span<const std::byte> context) noexcept {
    if (context.size() < kContextBytes) {
      return std::nullopt;
    }
    return ReadBigEndianWord(context, kInputBufferReadOffsetByteOffset) &
           kInputBufferReadOffsetMask;
  }

  // XMA2 packet DWORD 0 is big-endian:
  // [31:26] frame count, [25:11] first-frame offset in XmaData,
  // [10:8] packet metadata, [7:0] packets to skip before this stream's next
  // packet. Parsing does not silently enforce metadata == 1; callers inspect
  // HasXma2Metadata() and reject unexpected packet variants explicitly.
  [[nodiscard]] static std::optional<Xma2PacketHeader> ReadXma2PacketHeader(
      std::span<const std::byte> packet) noexcept {
    if (packet.size() < kXma2PacketHeaderBytes) {
      return std::nullopt;
    }
    const std::uint32_t word = ReadBigEndianWord(packet, 0);
    return Xma2PacketHeader{
        static_cast<std::uint8_t>((word >> 26u) & 0x3Fu),
        static_cast<std::uint16_t>((word >> 11u) & kXma2FirstFrameOffsetMask),
        static_cast<std::uint8_t>((word >> 8u) & 0x7u),
        static_cast<std::uint8_t>(word & 0xFFu)};
  }

  [[nodiscard]] static std::optional<std::uint32_t>
  ReadXma2PacketFirstFrameBitOffset(std::span<const std::byte> packet) noexcept {
    const auto header = ReadXma2PacketHeader(packet);
    if (!header) {
      return std::nullopt;
    }
    return header->FirstFrameBitOffset();
  }

  // Hulk's USA packet scheduler advances the per-stream packet slot by
  // PacketSkipCount + 1, then clears byte 3 in the consumed header. No modulo
  // or capacity wrap is applied at this layer: the target uses a flat packet
  // sequence index and performs any bounds check at its caller.
  [[nodiscard]] static std::optional<std::uint32_t> ConsumePacketSkipCount(
      std::span<std::byte> packet, std::uint32_t current_packet_index) noexcept {
    if (packet.size() < kXma2PacketHeaderBytes ||
        current_packet_index >
            (UINT32_MAX - 1u - std::to_integer<std::uint8_t>(packet[3]))) {
      return std::nullopt;
    }
    const std::uint32_t skip_count =
        std::to_integer<std::uint8_t>(packet[3]);
    packet[3] = std::byte{0};
    return current_packet_index + skip_count + 1u;
  }

  // XMA2 frame lengths are 15-bit big-endian bit fields and can start at any
  // bit position. 0x7FFF is the documented invalid-final-frame marker; return
  // it unchanged for the stream walker to apply the source-specific rule.
  [[nodiscard]] static std::optional<std::uint16_t> ReadXmaFrameLengthInBits(
      std::span<const std::byte> packet, std::uint32_t bit_offset) noexcept {
    constexpr std::uint32_t kFrameLengthBits = 15u;
    const std::uint64_t available_bits =
        static_cast<std::uint64_t>(packet.size()) * 8u;
    if (static_cast<std::uint64_t>(bit_offset) + kFrameLengthBits >
        available_bits) {
      return std::nullopt;
    }
    std::uint16_t value = 0;
    for (std::uint32_t bit = 0; bit < kFrameLengthBits; ++bit) {
      const std::uint64_t position =
          static_cast<std::uint64_t>(bit_offset) + bit;
      const std::size_t byte_index = static_cast<std::size_t>(position >> 3u);
      const std::uint32_t bit_in_byte =
          7u - static_cast<std::uint32_t>(position & 7u);
      const auto source = std::to_integer<std::uint8_t>(packet[byte_index]);
      value = static_cast<std::uint16_t>(
          (static_cast<std::uint32_t>(value) << 1u) |
          ((source >> bit_in_byte) & 1u));
    }
    return value;
  }

  [[nodiscard]] static constexpr bool IsXmaFinalFrameMarker(
      std::uint16_t frame_length_bits) noexcept {
    return frame_length_bits == 0x7FFFu;
  }

  // Walk an interleaved XMA2 packet block and return the absolute bit offset
  // of a zero-based frame in one stream. Each XMA packet is 2048 bytes; the
  // first packet for stream N is packet N, and PacketSkipCount advances to the
  // next packet for that stream. Malformed/truncated blocks fail closed.
  [[nodiscard]] static std::optional<std::size_t> FindFrameBitPosition(
      std::span<const std::byte> xma_block, std::uint32_t stream_index,
      std::uint32_t desired_frame) noexcept {
    if (xma_block.empty() ||
        xma_block.size() % kXmaBytesPerPacket != 0u ||
        xma_block.size() > std::numeric_limits<std::size_t>::max() / 8u) {
      return std::nullopt;
    }
    const std::size_t packet_count = xma_block.size() / kXmaBytesPerPacket;
    std::size_t packet_index = stream_index;
    if (packet_index >= packet_count) {
      return std::nullopt;
    }

    std::uint64_t frames_before_packet = 0;
    for (;;) {
      if (packet_index >= packet_count) {
        return std::nullopt;
      }
      const std::size_t packet_byte_offset = packet_index * kXmaBytesPerPacket;
      const auto packet = xma_block.subspan(packet_byte_offset,
                                            kXmaBytesPerPacket);
      const auto header = ReadXma2PacketHeader(packet);
      if (!header || !header->HasXma2Metadata()) {
        return std::nullopt;
      }
      const std::uint64_t frame_end =
          frames_before_packet + header->frame_count;
      if (desired_frame < frame_end) {
        if (desired_frame < frames_before_packet) {
          return std::nullopt;
        }
        std::uint32_t frame_bit_offset = header->FirstFrameBitOffset();
        if (frame_bit_offset > kXmaBitsPerPacket) {
          return std::nullopt;
        }
        const std::uint32_t frames_to_skip = static_cast<std::uint32_t>(
            static_cast<std::uint64_t>(desired_frame) - frames_before_packet);
        for (std::uint32_t i = 0; i < frames_to_skip; ++i) {
          // A frame may extend beyond this packet. Read its 15-bit length
          // field from the remaining contiguous block, not an artificially
          // truncated 2048-byte packet view.
          const auto frame_length = ReadXmaFrameLengthInBits(
              xma_block.subspan(packet_byte_offset), frame_bit_offset);
          if (!frame_length || IsXmaFinalFrameMarker(*frame_length) ||
              *frame_length == 0u) {
            return std::nullopt;
          }
          frame_bit_offset += *frame_length;
        }
        const std::size_t absolute_bit_offset =
            packet_index * kXmaBitsPerPacket + frame_bit_offset;
        if (absolute_bit_offset >= xma_block.size() * 8u) {
          return std::nullopt;
        }
        return absolute_bit_offset;
      }

      frames_before_packet = frame_end;
      const std::size_t packet_step =
          static_cast<std::size_t>(header->packet_skip_count) + 1u;
      if (packet_index > std::numeric_limits<std::size_t>::max() - packet_step) {
        return std::nullopt;
      }
      packet_index += packet_step;
    }
  }

  // Return the final seekable frame for one stream. XMA2 blocks may end
  // with a packet whose FrameCount is zero; the format helper then steps back
  // by that packet's own PacketSkipCount + 1 distance to the previous packet.
  [[nodiscard]] static std::optional<std::size_t> FindLastFrameBitPosition(
      std::span<const std::byte> xma_block,
      std::uint32_t stream_index) noexcept {
    if (xma_block.empty() ||
        xma_block.size() % kXmaBytesPerPacket != 0u ||
        xma_block.size() > std::numeric_limits<std::size_t>::max() / 8u) {
      return std::nullopt;
    }
    const std::size_t packet_count = xma_block.size() / kXmaBytesPerPacket;
    std::size_t packet_index = stream_index;
    if (packet_index >= packet_count) {
      return std::nullopt;
    }

    std::size_t last_step = 0;
    for (;;) {
      const std::size_t packet_byte_offset = packet_index * kXmaBytesPerPacket;
      const auto packet = xma_block.subspan(packet_byte_offset,
                                            kXmaBytesPerPacket);
      const auto header = ReadXma2PacketHeader(packet);
      if (!header || !header->HasXma2Metadata()) {
        return std::nullopt;
      }
      last_step = static_cast<std::size_t>(header->packet_skip_count) + 1u;
      if (last_step > packet_count - packet_index - 1u) {
        break;
      }
      packet_index += last_step;
    }

    auto last_packet_offset = packet_index * kXmaBytesPerPacket;
    auto last_header = ReadXma2PacketHeader(
        xma_block.subspan(last_packet_offset, kXmaBytesPerPacket));
    if (!last_header) {
      return std::nullopt;
    }
    if (last_header->frame_count == 0u) {
      if (last_step > packet_index || packet_index - last_step < stream_index) {
        return std::nullopt;
      }
      packet_index -= last_step;
      last_packet_offset = packet_index * kXmaBytesPerPacket;
      last_header = ReadXma2PacketHeader(
          xma_block.subspan(last_packet_offset, kXmaBytesPerPacket));
      if (!last_header || !last_header->HasXma2Metadata() ||
          last_header->frame_count == 0u) {
        return std::nullopt;
      }
    }

    std::uint32_t frame_bit_offset = last_header->FirstFrameBitOffset();
    if (frame_bit_offset >= kXmaBitsPerPacket) {
      return std::nullopt;
    }
    for (std::uint32_t frame = 1u; frame < last_header->frame_count; ++frame) {
      const auto frame_length = ReadXmaFrameLengthInBits(
          xma_block.subspan(last_packet_offset), frame_bit_offset);
      if (!frame_length || IsXmaFinalFrameMarker(*frame_length) ||
          *frame_length == 0u) {
        return std::nullopt;
      }
      frame_bit_offset += *frame_length;
    }
    const std::size_t absolute_bit_offset =
        packet_index * kXmaBitsPerPacket + frame_bit_offset;
    if (absolute_bit_offset >= xma_block.size() * 8u) {
      return std::nullopt;
    }
    return absolute_bit_offset;
  }

  // XMA2 seek-table entries are big-endian cumulative decoded sample totals.
  // Return the first block whose total is strictly greater than the requested
  // sample, matching the XMA2 format helper's exact boundary semantics.
  [[nodiscard]] static std::optional<XmaBlockLocation>
  FindBlockContainingSample(std::span<const std::byte> seek_table_be,
                            std::uint32_t desired_sample) noexcept {
    if (seek_table_be.empty() ||
        (seek_table_be.size() % sizeof(std::uint32_t)) != 0u) {
      return std::nullopt;
    }
    const std::size_t block_count =
        seek_table_be.size() / sizeof(std::uint32_t);
    std::uint32_t previous_total = 0u;
    for (std::size_t block = 0; block < block_count; ++block) {
      const std::uint32_t total = ReadBigEndianWord(
          seek_table_be, block * sizeof(std::uint32_t));
      if (total < previous_total) {
        return std::nullopt;
      }
      previous_total = total;
    }

    previous_total = 0u;
    for (std::size_t block = 0; block < block_count; ++block) {
      const std::uint32_t total = ReadBigEndianWord(
          seek_table_be, block * sizeof(std::uint32_t));
      if (total > desired_sample) {
        return XmaBlockLocation{block, desired_sample - previous_total};
      }
      previous_total = total;
    }
    return std::nullopt;
  }

  // Translate a sample position to an XMA frame bit position plus the 128-
  // sample subframe within the frame (four subframes per 512-sample frame).
  [[nodiscard]] static std::optional<XmaDecodePosition>
  FindDecodePositionForSample(std::span<const std::byte> xma_block,
                              std::uint32_t stream_index,
                              std::uint32_t desired_sample) noexcept {
    const std::uint32_t desired_frame = desired_sample / kXmaSamplesPerFrame;
    const std::uint32_t subframe =
        (desired_sample % kXmaSamplesPerFrame) / kXmaSamplesPerSubframe;
    const auto bit_offset =
        FindFrameBitPosition(xma_block, stream_index, desired_frame);
    if (!bit_offset) {
      return std::nullopt;
    }
    return XmaDecodePosition{*bit_offset, subframe};
  }

  [[nodiscard]] static std::optional<bool> IsInputBuffer0Valid(
      std::span<const std::byte> context) noexcept {
    if (context.size() < kContextBytes) {
      return std::nullopt;
    }
    return (ReadBigEndianWord(context, kInputAndOutputStateWordByteOffset) &
            kInputBuffer0ValidMask) != 0u;
  }

  [[nodiscard]] static std::optional<bool> IsInputBuffer1Valid(
      std::span<const std::byte> context) noexcept {
    if (context.size() < kContextBytes) {
      return std::nullopt;
    }
    return (ReadBigEndianWord(context, kInputAndOutputStateWordByteOffset) &
            kInputBuffer1ValidMask) != 0u;
  }

  // Set or clear only input-buffer-0 validity, preserving all other DWORD 0
  // fields, including input-buffer-1 validity and output write state.
  [[nodiscard]] static bool SetInputBuffer0Valid(
      std::span<std::byte> context, bool valid) noexcept {
    if (context.size() < kContextBytes) {
      return false;
    }
    const std::uint32_t old_word =
        ReadBigEndianWord(context, kInputAndOutputStateWordByteOffset);
    const std::uint32_t new_word = valid
        ? (old_word | kInputBuffer0ValidMask)
        : (old_word & ~kInputBuffer0ValidMask);
    WriteBigEndianWord(context, kInputAndOutputStateWordByteOffset, new_word);
    return true;
  }

  // This mirrors the XMASetInputBuffer1Valid import: set only the valid bit;
  // preserve packet counts, loop count, buffer 0 state and output fields.
  [[nodiscard]] static bool SetInputBuffer1Valid(
      std::span<std::byte> context) noexcept {
    if (context.size() < kContextBytes) {
      return false;
    }
    const std::uint32_t old_word =
        ReadBigEndianWord(context, kInputAndOutputStateWordByteOffset);
    WriteBigEndianWord(context, kInputAndOutputStateWordByteOffset,
                       old_word | kInputBuffer1ValidMask);
    return true;
  }

  [[nodiscard]] static std::optional<std::uint32_t> ReadOutputBufferWriteOffset(
      std::span<const std::byte> context) noexcept {
    if (context.size() < kContextBytes) {
      return std::nullopt;
    }
    return (ReadBigEndianWord(context, kInputAndOutputStateWordByteOffset) >>
            27u) & 0x1Fu;
  }

  [[nodiscard]] static std::optional<std::uint32_t> ReadOutputBufferReadOffset(
      std::span<const std::byte> context) noexcept {
    if (context.size() < kContextBytes) {
      return std::nullopt;
    }
    return ReadBigEndianWord(context, kOutputBufferReadOffsetByteOffset) &
           kOutputBufferReadOffsetMask;
  }

  [[nodiscard]] static bool WriteOutputBufferReadOffset(
      std::span<std::byte> context, std::uint32_t offset) noexcept {
    if (context.size() < kContextBytes ||
        offset > kOutputBufferReadOffsetMask) {
      return false;
    }
    const std::uint32_t old_word =
        ReadBigEndianWord(context, kOutputBufferReadOffsetByteOffset);
    const std::uint32_t new_word =
        (old_word & ~kOutputBufferReadOffsetMask) | offset;
    WriteBigEndianWord(context, kOutputBufferReadOffsetByteOffset, new_word);
    return true;
  }

  [[nodiscard]] static std::optional<bool> IsOutputBufferValid(
      std::span<const std::byte> context) noexcept {
    if (context.size() < kContextBytes) {
      return std::nullopt;
    }
    return (ReadBigEndianWord(context, kOutputStateWordByteOffset) &
            kOutputBufferValidMask) != 0u;
  }

  // Set or clear only the output-valid flag in DWORD 1.
  [[nodiscard]] static bool SetOutputBufferValid(
      std::span<std::byte> context, bool valid) noexcept {
    if (context.size() < kContextBytes) {
      return false;
    }
    const std::uint32_t old_word =
        ReadBigEndianWord(context, kOutputStateWordByteOffset);
    const std::uint32_t new_word = valid
        ? (old_word | kOutputBufferValidMask)
        : (old_word & ~kOutputBufferValidMask);
    WriteBigEndianWord(context, kOutputStateWordByteOffset, new_word);
    return true;
  }

  // Preserve the six high status/error bits exactly. Reject out-of-range
  // values instead of silently truncating a bad caller value.
  [[nodiscard]] static bool WriteInputBufferReadOffset(
      std::span<std::byte> context, std::uint32_t bit_offset) noexcept {
    if (context.size() < kContextBytes ||
        bit_offset > kInputBufferReadOffsetMask) {
      return false;
    }
    const std::uint32_t old_word =
        ReadBigEndianWord(context, kInputBufferReadOffsetByteOffset);
    const std::uint32_t new_word =
        (old_word & kReservedAndStatusMask) | bit_offset;
    WriteBigEndianWord(context, kInputBufferReadOffsetByteOffset, new_word);
    return true;
  }

 private:
  static std::uint32_t ReadBigEndianWord(std::span<const std::byte> bytes,
                                         std::size_t offset) noexcept {
    return (std::uint32_t(std::to_integer<std::uint8_t>(bytes[offset])) << 24u) |
           (std::uint32_t(std::to_integer<std::uint8_t>(bytes[offset + 1u])) << 16u) |
           (std::uint32_t(std::to_integer<std::uint8_t>(bytes[offset + 2u])) << 8u) |
           std::uint32_t(std::to_integer<std::uint8_t>(bytes[offset + 3u]));
  }

  static void WriteBigEndianWord(std::span<std::byte> bytes,
                                 std::size_t offset,
                                 std::uint32_t value) noexcept {
    bytes[offset] = std::byte((value >> 24u) & 0xFFu);
    bytes[offset + 1u] = std::byte((value >> 16u) & 0xFFu);
    bytes[offset + 2u] = std::byte((value >> 8u) & 0xFFu);
    bytes[offset + 3u] = std::byte(value & 0xFFu);
  }
};

static_assert(ContextFields::kInputBufferReadOffsetMask == 0x03FFFFFFu);
static_assert(ContextFields::kReservedAndStatusMask == 0xFC000000u);

}  // namespace hulk::xma
