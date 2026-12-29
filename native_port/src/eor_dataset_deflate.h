#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

#include "eor_dataset_group_codec.h"

namespace hulk::eor::dataset {

struct DeflateLimits {
  std::size_t max_output_bytes = 256u * 1024u * 1024u;
  std::size_t max_input_bytes = 256u * 1024u * 1024u;
  std::uint32_t max_blocks = 32768u;
};

struct DeflateResult {
  std::vector<std::byte> bytes;
  std::size_t consumed_input_bytes = 0;
  std::uint32_t blocks = 0;
};

// Decode raw RFC 1951 (not zlib/gzip framing). Bytes after the final block
// are rejected.
[[nodiscard]] DeflateResult InflateRawDeflate(
    std::span<const std::byte> input,
    const DeflateLimits& limits = {});

struct ZipRecordLimits {
  std::size_t max_compressed_bytes = 256u * 1024u * 1024u;
  std::size_t max_uncompressed_bytes = 256u * 1024u * 1024u;
  bool verify_crc32 = true;
};

struct ZipRecordResult {
  std::vector<std::byte> bytes;
  std::uint16_t flags = 0;
  std::uint16_t method = 0;
  std::uint32_t crc32 = 0;
  std::uint32_t compressed_size = 0;
  std::uint32_t uncompressed_size = 0;
};

// Decode one bounded ZIP local-file record. Encryption and data descriptors
// are rejected; trailing bytes are rejected.
[[nodiscard]] ZipRecordResult DecodeZipLocalRecord(
    std::span<const std::byte> record,
    const ZipRecordLimits& limits = {});

struct DatasetResourceLimits {
  std::size_t max_group_stream_bytes = 256u * 1024u * 1024u;
  std::size_t max_block_output_bytes = 16u * 1024u * 1024u;
  std::size_t max_resource_name_bytes = 1024u;
  std::size_t max_trailing_zero_padding_bytes = 0u;
  std::uint32_t max_blocks = 32768u;
};

struct DecodedDatasetResource {
  std::string resource_name;
  std::uint8_t mode = 0;
  std::uint32_t block_capacity = 0;
  std::uint32_t declared_group_count = 0;
  std::uint32_t zip_blocks = 0;
  std::uint32_t raw_blocks = 0;
  std::size_t trailing_zero_padding_bytes = 0;
  std::vector<std::byte> group_stream;
};

// Decode the original big-endian DATASETS envelope, initial raw prefix and
// length-prefixed raw/ZIP-local blocks. Record bodies remain opaque.
[[nodiscard]] DecodedDatasetResource DecodeDatasetResource(
    std::span<const std::byte> packed_resource,
    const DatasetResourceLimits& limits = {});

// Decode and authenticate the Dataset envelope's own resource name
// against the hash supplied by the pinned outer USA INDEX.IND entry.
[[nodiscard]] DecodedDatasetResource DecodeIndexedDatasetResource(
    std::span<const std::byte> packed_resource,
    std::uint32_t expected_resource_hash,
    const DatasetResourceLimits& limits = {});

// Parse named groups and verify the source-declared group count. The returned
// Document borrows resource.group_stream; keep resource alive while using it.
// Reference-only and no-body modes do not have a named-group stream.
[[nodiscard]] Document ParseDatasetGroups(
    const DecodedDatasetResource& resource,
    ByteOrder byte_order,
    const ParseLimits& limits = {});

[[nodiscard]] std::uint32_t Crc32(std::span<const std::byte> bytes) noexcept;

}  // namespace hulk::eor::dataset
