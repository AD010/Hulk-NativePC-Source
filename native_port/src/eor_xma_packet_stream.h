#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <span>
#include <vector>
#include <utility>

namespace hulk::eor::audio {

inline constexpr std::size_t kOriginalXmaPacketBytes = 2048;
inline constexpr std::uint32_t kOriginalXmaPacketBits =
    static_cast<std::uint32_t>(kOriginalXmaPacketBytes * 8u);

struct OriginalXmaFrame final {
  std::uint32_t stream_index = 0;
  std::uint32_t bit_count = 0;
  std::vector<std::uint8_t> bits;
};

// Recovers whole frames from the interleaved 2 KiB XMA packet sequence.
// This is deliberately only a framing layer: it does not assume an Xbox
// memory layout, invoke XDK imports, or own an audio device.
class OriginalXmaPacketStream final {
 public:
  static constexpr std::uint32_t kHeaderBits = 32;
  static constexpr std::uint32_t kContinuedFrameBitsOffset = 6;
  static constexpr std::uint32_t kPacketSkipCountOffset = 24;
  static constexpr std::uint32_t kPacketSkipCountBits = 8;
  static constexpr std::uint32_t kMaxFrameBits = 1u << 15u;
  static constexpr std::size_t kMaxFramesPerPacket = 64;

  explicit OriginalXmaPacketStream(std::uint16_t channels) {
    if (channels == 0u || channels > 64u) {
      return;
    }
    streams_.resize((static_cast<std::size_t>(channels) + 1u) / 2u);
    for (std::size_t i = 0; i < streams_.size(); ++i) {
      streams_[i].next_packet = i;
    }
    valid_ = !streams_.empty();
  }

  [[nodiscard]] bool valid() const noexcept { return valid_; }

  void Reset() noexcept {
    packets_seen_ = 0;
    for (std::size_t i = 0; i < streams_.size(); ++i) {
      streams_[i] = StreamState{};
      streams_[i].next_packet = i;
    }
  }

  // Packet headers carry the distance to the next packet belonging to the
  // same stream. The stable minimum chooses the earliest stream exactly as
  // the original XMA packet scheduler does.
  [[nodiscard]] bool PushPacket(
      std::span<const std::byte> packet,
      std::vector<OriginalXmaFrame>& completed) {
    if (!valid_ || packet.size() != kOriginalXmaPacketBytes ||
        packets_seen_ == std::numeric_limits<std::uint64_t>::max()) {
      return false;
    }

    const auto skip = ReadBits(packet, kPacketSkipCountOffset,
                               kPacketSkipCountBits);
    const auto continued = ReadBits(packet, kContinuedFrameBitsOffset, 15u);
    if (!skip || !continued) {
      return false;
    }

    const auto owner = std::min_element(
        streams_.begin(), streams_.end(),
        [](const StreamState& a, const StreamState& b) {
          return a.next_packet < b.next_packet;
        });
    if (owner == streams_.end() ||
        packets_seen_ >
            std::numeric_limits<std::uint64_t>::max() - 1u - *skip) {
      return false;
    }

    const auto stream_index =
        static_cast<std::uint32_t>(owner - streams_.begin());
    const std::uint64_t next_packet = packets_seen_ + 1u + *skip;

    // Parse against a private snapshot. A malformed packet, frame-limit
    // violation or allocation failure must not partially advance the stream
    // scheduler or append frames to the caller's output.
    StreamState candidate = *owner;
    std::vector<OriginalXmaFrame> emitted;
    emitted.reserve(kMaxFramesPerPacket);
    if (!WalkPacket(candidate, stream_index, packet, *continued, emitted, 0u)) {
      return false;
    }
    if (emitted.size() > completed.max_size() - completed.size()) {
      return false;
    }
    completed.reserve(completed.size() + emitted.size());

    candidate.next_packet = next_packet;
    *owner = std::move(candidate);
    ++packets_seen_;
    for (auto& frame : emitted) {
      completed.push_back(std::move(frame));
    }
    return true;
  }

 private:
  struct StreamState final {
    std::array<std::uint8_t, kMaxFrameBits / 8u> open_frame{};
    std::uint32_t open_bits = 0;
    std::uint64_t next_packet = 0;
  };

  [[nodiscard]] static std::optional<std::uint32_t> ReadBits(
      std::span<const std::byte> source, std::uint32_t bit_offset,
      std::uint32_t count) noexcept {
    if (count > 32u ||
        static_cast<std::uint64_t>(bit_offset) + count >
            static_cast<std::uint64_t>(source.size()) * 8u) {
      return std::nullopt;
    }
    std::uint32_t value = 0;
    for (std::uint32_t i = 0; i < count; ++i) {
      const std::uint32_t position = bit_offset + i;
      const auto byte =
          std::to_integer<std::uint8_t>(source[position >> 3u]);
      const std::uint32_t bit = (byte >> (7u - (position & 7u))) & 1u;
      value = (value << 1u) | bit;
    }
    return value;
  }

  static void WriteBit(std::uint8_t* destination, std::uint32_t bit_offset,
                       std::uint32_t value) noexcept {
    const auto mask =
        static_cast<std::uint8_t>(0x80u >> (bit_offset & 7u));
    auto& target = destination[bit_offset >> 3u];
    target = value ? static_cast<std::uint8_t>(target | mask)
                   : static_cast<std::uint8_t>(target & ~mask);
  }

  static void CopyBits(std::uint8_t* destination,
                       std::uint32_t destination_offset,
                       std::span<const std::byte> source,
                       std::uint32_t source_offset,
                       std::uint32_t count) noexcept {
    for (std::uint32_t i = 0; i < count; ++i) {
      const auto bit = ReadBits(source, source_offset + i, 1u);
      WriteBit(destination, destination_offset + i, bit.value_or(0u));
    }
  }

  static void CopyBits(std::uint8_t* destination,
                       std::uint32_t destination_offset,
                       const std::uint8_t* source,
                       std::uint32_t source_offset,
                       std::uint32_t count) noexcept {
    for (std::uint32_t i = 0; i < count; ++i) {
      const auto bit =
          (source[(source_offset + i) >> 3u] >>
           (7u - ((source_offset + i) & 7u))) &
          1u;
      WriteBit(destination, destination_offset + i, bit);
    }
  }

  [[nodiscard]] static bool KeepBits(
      StreamState& stream, std::span<const std::byte> packet,
      std::uint32_t source_offset, std::uint32_t count) noexcept {
    if (count > kMaxFrameBits - stream.open_bits) {
      return false;
    }
    CopyBits(stream.open_frame.data(), stream.open_bits, packet,
             source_offset, count);
    stream.open_bits += count;
    return true;
  }

  [[nodiscard]] static bool EmitPacketFrame(
      std::uint32_t stream_index, std::span<const std::byte> packet,
      std::uint32_t source_offset, std::uint32_t bit_count,
      std::vector<OriginalXmaFrame>& completed) {
    if (bit_count == 0u || bit_count > kMaxFrameBits) {
      return false;
    }
    OriginalXmaFrame frame;
    frame.stream_index = stream_index;
    frame.bit_count = bit_count;
    frame.bits.resize((static_cast<std::size_t>(bit_count) + 7u) / 8u);
    CopyBits(frame.bits.data(), 0u, packet, source_offset, bit_count);
    completed.push_back(std::move(frame));
    return true;
  }

  [[nodiscard]] static bool EmitOpenFrame(
      std::uint32_t stream_index, const StreamState& stream,
      std::vector<OriginalXmaFrame>& completed) {
    if (stream.open_bits == 0u ||
        stream.open_bits > kMaxFrameBits) {
      return false;
    }
    OriginalXmaFrame frame;
    frame.stream_index = stream_index;
    frame.bit_count = stream.open_bits;
    frame.bits.resize((static_cast<std::size_t>(stream.open_bits) + 7u) /
                      8u);
    CopyBits(frame.bits.data(), 0u, stream.open_frame.data(), 0u,
             stream.open_bits);
    completed.push_back(std::move(frame));
    return true;
  }

  [[nodiscard]] static bool WalkPacket(
      StreamState& stream, std::uint32_t stream_index,
      std::span<const std::byte> packet, std::uint32_t continued,
      std::vector<OriginalXmaFrame>& completed, std::size_t before) {
    const std::uint32_t taken =
        (std::min)(continued, kOriginalXmaPacketBits - kHeaderBits);
    std::uint32_t bit_offset = kHeaderBits + taken;
    bool more = taken == continued;

    if (continued == 0u) {
      stream.open_bits = 0u;
    }
    if (stream.open_bits != 0u &&
        !KeepBits(stream, packet, kHeaderBits, taken)) {
      return false;
    }
    if (stream.open_bits != 0u && taken == continued) {
      if (completed.size() - before >= kMaxFramesPerPacket ||
          !EmitOpenFrame(stream_index, stream, completed)) {
        return false;
      }
      stream.open_bits = 0u;
    }

    while (more && bit_offset < kOriginalXmaPacketBits) {
      const std::uint32_t remaining = kOriginalXmaPacketBits - bit_offset;
      std::uint32_t frame_bits = 0u;
      if (remaining > 15u) {
        const auto length = ReadBits(packet, bit_offset, 15u);
        if (!length) {
          return false;
        }
        frame_bits = *length;
      }
      if (frame_bits <= 15u || frame_bits > remaining) {
        break;
      }
      if (completed.size() - before >= kMaxFramesPerPacket ||
          !EmitPacketFrame(stream_index, packet, bit_offset, frame_bits,
                           completed)) {
        return false;
      }
      const auto next_frame = ReadBits(packet, bit_offset + frame_bits - 1u, 1u);
      if (!next_frame) {
        return false;
      }
      more = *next_frame != 0u;
      bit_offset += frame_bits;
    }

    return more ? KeepBits(stream, packet, bit_offset,
                           kOriginalXmaPacketBits - bit_offset) : true;
  }

  std::vector<StreamState> streams_;
  std::uint64_t packets_seen_ = 0;
  bool valid_ = false;
};

}  // namespace hulk::eor::audio
