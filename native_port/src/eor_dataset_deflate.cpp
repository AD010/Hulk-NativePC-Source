#include "eor_dataset_deflate.h"
#include "eor_resource_hash.h"

#include <algorithm>
#include <array>
#include <limits>
#include <stdexcept>
#include <string_view>

namespace hulk::eor::dataset {
namespace {

[[noreturn]] void Fail(std::string_view message) {
  throw std::invalid_argument(std::string(message));
}

std::uint16_t ReadLe16(std::span<const std::byte> data, std::size_t offset) {
  if (offset > data.size() || data.size() - offset < 2u)
    Fail("Dataset ZIP record: truncated 16-bit field");
  return static_cast<std::uint16_t>(
      std::to_integer<std::uint8_t>(data[offset]) |
      (std::uint16_t(std::to_integer<std::uint8_t>(data[offset + 1u])) << 8u));
}

std::uint32_t ReadLe32(std::span<const std::byte> data, std::size_t offset) {
  if (offset > data.size() || data.size() - offset < 4u)
    Fail("Dataset ZIP record: truncated 32-bit field");
  return std::uint32_t(std::to_integer<std::uint8_t>(data[offset])) |
      (std::uint32_t(std::to_integer<std::uint8_t>(data[offset + 1u])) << 8u) |
      (std::uint32_t(std::to_integer<std::uint8_t>(data[offset + 2u])) << 16u) |
      (std::uint32_t(std::to_integer<std::uint8_t>(data[offset + 3u])) << 24u);
}

std::uint32_t ReadBe32(std::span<const std::byte> data, std::size_t offset) {
  if (offset > data.size() || data.size() - offset < 4u)
    Fail("Dataset envelope: truncated 32-bit field");
  return (std::uint32_t(std::to_integer<std::uint8_t>(data[offset])) << 24u) |
      (std::uint32_t(std::to_integer<std::uint8_t>(data[offset + 1u])) << 16u) |
      (std::uint32_t(std::to_integer<std::uint8_t>(data[offset + 2u])) << 8u) |
      std::uint32_t(std::to_integer<std::uint8_t>(data[offset + 3u]));
}

class BitReader final {
 public:
  explicit BitReader(std::span<const std::byte> input) : input_(input) {}

  std::uint32_t ReadBits(unsigned count) {
    if (count > 24u) Fail("DEFLATE: invalid bit request");
    while (bit_count_ < count) {
      if (byte_offset_ >= input_.size())
        Fail("DEFLATE: truncated bitstream");
      bit_buffer_ |= std::uint64_t(
          std::to_integer<std::uint8_t>(input_[byte_offset_++])) << bit_count_;
      bit_count_ += 8u;
    }
    const auto mask = count == 0u ? 0u : ((std::uint32_t{1} << count) - 1u);
    const auto result = static_cast<std::uint32_t>(bit_buffer_) & mask;
    bit_buffer_ >>= count;
    bit_count_ -= count;
    return result;
  }

  void AlignToByte() noexcept {
    const auto discard = bit_count_ & 7u;
    bit_buffer_ >>= discard;
    bit_count_ -= discard;
  }

  void ReadAlignedBytes(std::size_t count, std::vector<std::byte>& output,
                        std::size_t maximum) {
    AlignToByte();
    if (bit_count_ != 0u)
      Fail("DEFLATE: internal bit alignment failure");
    if (byte_offset_ > input_.size() || count > input_.size() - byte_offset_)
      Fail("DEFLATE: truncated stored block");
    if (output.size() > maximum || count > maximum - output.size())
      Fail("DEFLATE: output limit exceeded by stored block");
    output.insert(output.end(),
        input_.begin() + static_cast<std::ptrdiff_t>(byte_offset_),
        input_.begin() + static_cast<std::ptrdiff_t>(byte_offset_ + count));
    byte_offset_ += count;
  }

  [[nodiscard]] std::size_t ConsumedBytes() const noexcept { return byte_offset_; }

 private:
  std::span<const std::byte> input_;
  std::size_t byte_offset_ = 0u;
  std::uint64_t bit_buffer_ = 0u;
  unsigned bit_count_ = 0u;
};

class Huffman final {
 public:
  void Build(std::span<const std::uint8_t> lengths, unsigned maximum_bits,
             bool allow_empty = false) {
    if (maximum_bits == 0u || maximum_bits > 15u)
      Fail("DEFLATE: invalid Huffman maximum width");
    count_.fill(0u);
    first_code_.fill(0u);
    first_symbol_.fill(0u);
    symbols_.clear();
    maximum_bits_ = 0u;

    std::size_t nonzero = 0u;
    for (const auto length : lengths) {
      if (length > maximum_bits)
        Fail("DEFLATE: Huffman code length exceeds format limit");
      if (length != 0u) {
        ++count_[length];
        ++nonzero;
        maximum_bits_ = std::max(maximum_bits_, static_cast<unsigned>(length));
      }
    }
    if (nonzero == 0u) {
      if (allow_empty) return;
      Fail("DEFLATE: empty Huffman tree");
    }

    int remaining = 1;
    for (unsigned bits = 1u; bits <= maximum_bits; ++bits) {
      remaining = (remaining << 1) - static_cast<int>(count_[bits]);
      if (remaining < 0)
        Fail("DEFLATE: oversubscribed Huffman tree");
    }
    // Match the recovered EoR builder: an incomplete tree is accepted only
    // for the single-bit one-symbol special case.
    if (remaining != 0 && maximum_bits_ != 1u)
      Fail("DEFLATE: incomplete Huffman tree");

    std::uint32_t code = 0u;
    std::uint32_t symbol_index = 0u;
    for (unsigned bits = 1u; bits <= maximum_bits_; ++bits) {
      code = (code + count_[bits - 1u]) << 1u;
      first_code_[bits] = code;
      first_symbol_[bits] = symbol_index;
      symbol_index += count_[bits];
    }

    symbols_.reserve(nonzero);
    for (unsigned bits = 1u; bits <= maximum_bits_; ++bits) {
      for (std::size_t symbol = 0; symbol < lengths.size(); ++symbol) {
        if (lengths[symbol] == bits)
          symbols_.push_back(static_cast<std::uint16_t>(symbol));
      }
    }
  }

  std::uint16_t Decode(BitReader& bits) const {
    if (maximum_bits_ == 0u)
      Fail("DEFLATE: attempted lookup in empty Huffman tree");
    std::uint32_t code = 0u;
    for (unsigned width = 1u; width <= maximum_bits_; ++width) {
      code = (code << 1u) | bits.ReadBits(1u);
      const auto first = first_code_[width];
      const auto count = count_[width];
      if (code >= first && code - first < count) {
        const auto index = first_symbol_[width] + (code - first);
        if (index >= symbols_.size())
          Fail("DEFLATE: Huffman symbol index outside table");
        return symbols_[index];
      }
    }
    Fail("DEFLATE: invalid Huffman code");
  }

 private:
  std::array<std::uint32_t, 16> count_{};
  std::array<std::uint32_t, 16> first_code_{};
  std::array<std::uint32_t, 16> first_symbol_{};
  std::vector<std::uint16_t> symbols_;
  unsigned maximum_bits_ = 0u;
};

constexpr std::array<std::uint16_t, 29> kLengthBase{
    3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27,
    31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
constexpr std::array<std::uint8_t, 29> kLengthExtra{
    0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3,
    4, 4, 4, 4, 5, 5, 5, 5, 0};
constexpr std::array<std::uint16_t, 30> kDistanceBase{
    1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129,
    193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097,
    6145, 8193, 12289, 16385, 24577};
constexpr std::array<std::uint8_t, 30> kDistanceExtra{
    0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6,
    7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13};
constexpr std::array<std::uint8_t, 19> kCodeLengthOrder{
    16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};

void CheckOutputGrowth(std::size_t current, std::size_t amount,
                       std::size_t maximum) {
  if (current > maximum || amount > maximum - current)
    Fail("DEFLATE: output limit exceeded");
}

void AppendMatch(std::vector<std::byte>& output, std::size_t length,
                 std::size_t distance, std::size_t maximum) {
  if (distance == 0u || distance > output.size() || distance > 32768u)
    Fail("DEFLATE: invalid backward distance");
  CheckOutputGrowth(output.size(), length, maximum);
  for (std::size_t i = 0u; i < length; ++i)
    output.push_back(output[output.size() - distance]);
}

void DecodeCompressedBlock(BitReader& bits, const Huffman& literals,
                           const Huffman& distances,
                           std::vector<std::byte>& output,
                           std::size_t maximum) {
  for (;;) {
    const auto symbol = literals.Decode(bits);
    if (symbol < 256u) {
      CheckOutputGrowth(output.size(), 1u, maximum);
      output.push_back(static_cast<std::byte>(symbol));
      continue;
    }
    if (symbol == 256u) return;
    if (symbol < 257u || symbol > 285u)
      Fail("DEFLATE: reserved literal/length symbol");
    const auto index = static_cast<std::size_t>(symbol - 257u);
    const auto length = static_cast<std::size_t>(kLengthBase[index]) +
        bits.ReadBits(kLengthExtra[index]);
    const auto distance_symbol = distances.Decode(bits);
    if (distance_symbol >= kDistanceBase.size())
      Fail("DEFLATE: reserved distance symbol");
    const auto distance = static_cast<std::size_t>(kDistanceBase[distance_symbol]) +
        bits.ReadBits(kDistanceExtra[distance_symbol]);
    AppendMatch(output, length, distance, maximum);
  }
}

void BuildFixedTrees(Huffman& literals, Huffman& distances) {
  std::array<std::uint8_t, 288> literal_lengths{};
  for (std::size_t i = 0u; i < literal_lengths.size(); ++i) {
    if (i <= 143u) literal_lengths[i] = 8u;
    else if (i <= 255u) literal_lengths[i] = 9u;
    else if (i <= 279u) literal_lengths[i] = 7u;
    else literal_lengths[i] = 8u;
  }
  std::array<std::uint8_t, 32> distance_lengths{};
  distance_lengths.fill(5u);
  literals.Build(literal_lengths, 15u);
  distances.Build(distance_lengths, 15u);
}

void BuildDynamicTrees(BitReader& bits, Huffman& literals,
                       Huffman& distances) {
  const auto literal_count = bits.ReadBits(5u) + 257u;
  const auto distance_count = bits.ReadBits(5u) + 1u;
  const auto code_length_count = bits.ReadBits(4u) + 4u;
  if (literal_count > 286u || distance_count > 30u)
    Fail("DEFLATE: dynamic tree count exceeds original EoR limit");

  std::array<std::uint8_t, 19> code_lengths{};
  for (std::uint32_t i = 0u; i < code_length_count; ++i)
    code_lengths[kCodeLengthOrder[i]] = static_cast<std::uint8_t>(bits.ReadBits(3u));

  Huffman code_tree;
  code_tree.Build(code_lengths, 7u);
  std::vector<std::uint8_t> all_lengths;
  all_lengths.reserve(literal_count + distance_count);
  const auto total = literal_count + distance_count;
  while (all_lengths.size() < total) {
    const auto symbol = code_tree.Decode(bits);
    if (symbol <= 15u) {
      all_lengths.push_back(static_cast<std::uint8_t>(symbol));
      continue;
    }
    std::size_t repeat = 0u;
    std::uint8_t value = 0u;
    if (symbol == 16u) {
      if (all_lengths.empty())
        Fail("DEFLATE: repeat-previous code has no previous value");
      repeat = 3u + bits.ReadBits(2u);
      value = all_lengths.back();
    } else if (symbol == 17u) {
      repeat = 3u + bits.ReadBits(3u);
    } else if (symbol == 18u) {
      repeat = 11u + bits.ReadBits(7u);
    } else {
      Fail("DEFLATE: reserved code-length symbol");
    }
    if (repeat > total - all_lengths.size())
      Fail("DEFLATE: repeated code lengths exceed declared alphabet");
    all_lengths.insert(all_lengths.end(), repeat, value);
  }

  const auto literal_span = std::span<const std::uint8_t>(all_lengths).first(literal_count);
  const auto distance_span = std::span<const std::uint8_t>(all_lengths).subspan(literal_count);
  if (literal_span.size() <= 256u || literal_span[256u] == 0u)
    Fail("DEFLATE: dynamic literal tree has no end-of-block symbol");
  literals.Build(literal_span, 15u);
  distances.Build(distance_span, 15u, true);
}

void DecodeStoredBlock(BitReader& bits, std::vector<std::byte>& output,
                       std::size_t maximum) {
  bits.AlignToByte();
  const auto length = bits.ReadBits(16u);
  const auto inverse = bits.ReadBits(16u);
  if ((length ^ inverse) != 0xffffu)
    Fail("DEFLATE: stored block LEN/NLEN mismatch");
  bits.ReadAlignedBytes(length, output, maximum);
}

bool AllZero(std::span<const std::byte> bytes) noexcept {
  return std::all_of(bytes.begin(), bytes.end(),
                     [](std::byte value) { return value == std::byte{0}; });
}

}  // namespace

DeflateResult InflateRawDeflate(std::span<const std::byte> input,
                                const DeflateLimits& limits) {
  if (input.empty() || input.size() > limits.max_input_bytes)
    Fail("DEFLATE: empty input or input exceeds configured limit");
  if (limits.max_output_bytes == 0u || limits.max_blocks == 0u)
    Fail("DEFLATE: invalid zero decode limit");
  BitReader bits(input);
  DeflateResult result;
  for (;;) {
    if (result.blocks >= limits.max_blocks)
      Fail("DEFLATE: block count exceeds configured limit");
    const bool final = bits.ReadBits(1u) != 0u;
    const auto type = bits.ReadBits(2u);
    ++result.blocks;
    if (type == 0u) {
      DecodeStoredBlock(bits, result.bytes, limits.max_output_bytes);
    } else if (type == 1u || type == 2u) {
      Huffman literals;
      Huffman distances;
      if (type == 1u) BuildFixedTrees(literals, distances);
      else BuildDynamicTrees(bits, literals, distances);
      DecodeCompressedBlock(bits, literals, distances, result.bytes,
                            limits.max_output_bytes);
    } else {
      Fail("DEFLATE: reserved block type");
    }
    if (final) break;
  }
  result.consumed_input_bytes = bits.ConsumedBytes();
  if (result.consumed_input_bytes != input.size())
    Fail("DEFLATE: bytes remain after final block");
  return result;
}

std::uint32_t Crc32(std::span<const std::byte> bytes) noexcept {
  std::uint32_t crc = 0xffffffffu;
  for (const auto value : bytes) {
    crc ^= std::to_integer<std::uint8_t>(value);
    for (unsigned bit = 0u; bit < 8u; ++bit)
      crc = (crc >> 1u) ^ (0xedb88320u & (0u - (crc & 1u)));
  }
  return ~crc;
}

ZipRecordResult DecodeZipLocalRecord(std::span<const std::byte> record,
                                     const ZipRecordLimits& limits) {
  if (record.size() < 30u ||
      ReadLe32(record, 0u) != 0x04034b50u)
    Fail("Dataset ZIP record: invalid or truncated local-file signature");
  ZipRecordResult result;
  result.flags = ReadLe16(record, 6u);
  result.method = ReadLe16(record, 8u);
  result.crc32 = ReadLe32(record, 14u);
  result.compressed_size = ReadLe32(record, 18u);
  result.uncompressed_size = ReadLe32(record, 22u);
  const auto name_bytes = ReadLe16(record, 26u);
  const auto extra_bytes = ReadLe16(record, 28u);
  if ((result.flags & 0x0001u) != 0u)
    Fail("Dataset ZIP record: encrypted records are unsupported");
  if ((result.flags & 0x0008u) != 0u)
    Fail("Dataset ZIP record: data-descriptor records are not self-bounded");
  if (result.method != 0u && result.method != 8u)
    Fail("Dataset ZIP record: unsupported compression method");
  if (result.compressed_size > limits.max_compressed_bytes ||
      result.uncompressed_size > limits.max_uncompressed_bytes)
    Fail("Dataset ZIP record: declared size exceeds configured limit");
  const auto data_offset = 30u + static_cast<std::size_t>(name_bytes) +
      static_cast<std::size_t>(extra_bytes);
  if (data_offset > record.size() ||
      result.compressed_size != record.size() - data_offset)
    Fail("Dataset ZIP record: local-header extents do not exactly cover record");
  const auto compressed = record.subspan(data_offset, result.compressed_size);
  if (result.method == 0u) {
    if (result.compressed_size != result.uncompressed_size)
      Fail("Dataset ZIP record: stored sizes do not match");
    result.bytes.assign(compressed.begin(), compressed.end());
  } else {
    DeflateLimits inflate_limits;
    inflate_limits.max_input_bytes = limits.max_compressed_bytes;
    inflate_limits.max_output_bytes = limits.max_uncompressed_bytes;
    result.bytes = InflateRawDeflate(compressed, inflate_limits).bytes;
  }
  if (result.bytes.size() != result.uncompressed_size)
    Fail("Dataset ZIP record: decoded size differs from local header");
  if (limits.verify_crc32 && result.crc32 != 0u &&
      Crc32(result.bytes) != result.crc32)
    Fail("Dataset ZIP record: CRC-32 mismatch");
  return result;
}

DecodedDatasetResource DecodeDatasetResource(
    std::span<const std::byte> packed_resource,
    const DatasetResourceLimits& limits) {
  if (packed_resource.size() < 14u)
    Fail("Dataset envelope: resource is shorter than its fixed header and name");
  if (limits.max_group_stream_bytes == 0u ||
      limits.max_block_output_bytes == 0u || limits.max_blocks == 0u ||
      limits.max_resource_name_bytes == 0u)
    Fail("Dataset envelope: invalid zero decode limit");
  const auto initial_end = ReadBe32(packed_resource, 0u);
  DecodedDatasetResource result;
  result.mode = std::to_integer<std::uint8_t>(packed_resource[4u]);
  result.block_capacity = ReadBe32(packed_resource, 5u);
  result.declared_group_count = ReadBe32(packed_resource, 9u);
  const auto name_begin = 13u;
  const auto remaining_name_bytes = packed_resource.size() - name_begin;
  const auto name_scan_bytes = limits.max_resource_name_bytes < remaining_name_bytes
      ? limits.max_resource_name_bytes + 1u : remaining_name_bytes;
  const auto name_limit = name_begin + name_scan_bytes;
  auto name_end = name_begin;
  while (name_end < name_limit && packed_resource[name_end] != std::byte{0})
    ++name_end;
  if (name_end == name_limit || name_end == name_begin)
    Fail("Dataset envelope: missing, empty, or overlong resource name");
  result.resource_name.assign(
      reinterpret_cast<const char*>(packed_resource.data() + name_begin),
      name_end - name_begin);
  if (initial_end <= name_end || initial_end > packed_resource.size())
    Fail("Dataset envelope: initial raw boundary is outside resource");
  if (result.block_capacity > limits.max_block_output_bytes)
    Fail("Dataset envelope: declared block capacity exceeds configured limit");
  const auto initial_group_bytes = packed_resource.subspan(name_end + 1u,
      static_cast<std::size_t>(initial_end) - name_end - 1u);
  if (initial_group_bytes.size() > limits.max_group_stream_bytes)
    Fail("Dataset envelope: initial group stream exceeds configured limit");
  result.group_stream.assign(initial_group_bytes.begin(), initial_group_bytes.end());
  std::size_t offset = initial_end;
  while (offset < packed_resource.size()) {
    const auto remaining = packed_resource.size() - offset;
    if (remaining <= limits.max_trailing_zero_padding_bytes &&
        AllZero(packed_resource.subspan(offset))) {
      result.trailing_zero_padding_bytes = remaining;
      offset = packed_resource.size();
      break;
    }
    if (remaining < 4u) {
      if (remaining <= limits.max_trailing_zero_padding_bytes &&
          AllZero(packed_resource.subspan(offset))) {
        result.trailing_zero_padding_bytes = remaining;
        offset = packed_resource.size();
        break;
      }
      Fail("Dataset envelope: incomplete trailing frame length");
    }
    const auto frame_bytes = ReadBe32(packed_resource, offset);
    if (frame_bytes == 0u) {
      if (remaining < 8u) {
        if (remaining <= limits.max_trailing_zero_padding_bytes &&
            AllZero(packed_resource.subspan(offset))) {
          result.trailing_zero_padding_bytes = remaining;
          offset = packed_resource.size();
          break;
        }
        Fail("Dataset envelope: truncated raw-frame header");
      }
      const auto raw_bytes = ReadBe32(packed_resource, offset + 4u);
      if (raw_bytes == 0u || raw_bytes > result.block_capacity ||
          raw_bytes > remaining - 8u)
        Fail("Dataset envelope: raw-frame length is invalid");
      if (result.group_stream.size() > limits.max_group_stream_bytes ||
          raw_bytes > limits.max_group_stream_bytes - result.group_stream.size())
        Fail("Dataset envelope: group stream exceeds configured limit");
      if (result.raw_blocks + result.zip_blocks >= limits.max_blocks)
        Fail("Dataset envelope: block count exceeds configured limit");
      const auto begin = offset + 8u;
      result.group_stream.insert(result.group_stream.end(),
          packed_resource.begin() + static_cast<std::ptrdiff_t>(begin),
          packed_resource.begin() + static_cast<std::ptrdiff_t>(begin + raw_bytes));
      ++result.raw_blocks;
      offset = begin + raw_bytes;
      continue;
    }
    if (frame_bytes > remaining - 4u)
      Fail("Dataset envelope: ZIP frame extends past indexed resource");
    if (result.raw_blocks + result.zip_blocks >= limits.max_blocks)
      Fail("Dataset envelope: block count exceeds configured limit");
    const auto record = packed_resource.subspan(offset + 4u, frame_bytes);
    ZipRecordLimits zip_limits;
    zip_limits.max_compressed_bytes = limits.max_group_stream_bytes;
    zip_limits.max_uncompressed_bytes = std::min<std::size_t>(
        result.block_capacity, limits.max_group_stream_bytes);
    auto decoded = DecodeZipLocalRecord(record, zip_limits);
    if (result.group_stream.size() > limits.max_group_stream_bytes ||
        decoded.bytes.size() > limits.max_group_stream_bytes - result.group_stream.size())
      Fail("Dataset envelope: group stream exceeds configured limit");
    result.group_stream.insert(result.group_stream.end(),
                               decoded.bytes.begin(), decoded.bytes.end());
    ++result.zip_blocks;
    offset += 4u + frame_bytes;
  }
  return result;
}

DecodedDatasetResource DecodeIndexedDatasetResource(
    std::span<const std::byte> packed_resource,
    std::uint32_t expected_resource_hash,
    const DatasetResourceLimits& limits) {
  if (expected_resource_hash == 0u)
    Fail("Dataset envelope: authenticated outer resource hash must be nonzero");
  auto decoded = DecodeDatasetResource(packed_resource, limits);
  if (detail::ArchiveResourceHash(decoded.resource_name) != expected_resource_hash)
    Fail("Dataset envelope: inner resource name hash differs from authenticated USA index");
  return decoded;
}

Document ParseDatasetGroups(const DecodedDatasetResource& resource,
                            ByteOrder byte_order,
                            const ParseLimits& limits) {
  if (resource.mode >= 2u)
    Fail("Dataset envelope: reference-only or no-body mode has no named groups");
  if (resource.group_stream.empty()) {
    if (resource.declared_group_count != 0u)
      Fail("Dataset envelope: empty group stream has a nonzero declared count");
    return Document{};
  }
  auto document = ParseGroups(resource.group_stream, byte_order, limits);
  if (document.groups.size() != resource.declared_group_count)
    Fail("Dataset envelope: parsed group count differs from source declaration");
  return document;
}

}  // namespace hulk::eor::dataset
