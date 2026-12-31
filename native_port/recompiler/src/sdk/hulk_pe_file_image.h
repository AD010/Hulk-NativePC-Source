#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <string>
#include <vector>

namespace hulk::xex_image {

// Convert a decrypted PE32 file image into the virtual image consumed by
// XEXRecomp. Every section is copied from PointerToRawData to VirtualAddress;
// raw file offsets must never be treated as RVAs.
//
// loaded_image_size is the XEX security ImageSize. It may be larger than the
// PE OptionalHeader.SizeOfImage; any remaining allocation stays zero-filled.
// The input is replaced only after all header and section ranges validate.
inline bool MapPeFileImageToLoadedImage(std::vector<std::uint8_t>& file_image,
                                        std::size_t loaded_image_size,
                                        std::string& error) {
    struct Range {
        std::uint32_t begin;
        std::uint32_t end;
    };
    const auto fail = [&error](const char* message) {
        error = message;
        return false;
    };
    const auto has = [](std::size_t size, std::uint64_t at,
                        std::uint64_t bytes) noexcept {
        return at <= size && bytes <= std::uint64_t(size) - at;
    };
    const auto u16 = [&file_image](std::size_t at) noexcept {
        return std::uint16_t(file_image[at]) |
               (std::uint16_t(file_image[at + 1u]) << 8u);
    };
    const auto u32 = [&file_image](std::size_t at) noexcept {
        return std::uint32_t(file_image[at]) |
               (std::uint32_t(file_image[at + 1u]) << 8u) |
               (std::uint32_t(file_image[at + 2u]) << 16u) |
               (std::uint32_t(file_image[at + 3u]) << 24u);
    };

    if (file_image.size() < 0x40u || file_image[0] != 'M' ||
        file_image[1] != 'Z')
        return fail("XEX decompression did not produce a DOS/PE file image");
    if (loaded_image_size == 0u ||
        loaded_image_size > std::numeric_limits<std::uint32_t>::max())
        return fail("XEX security ImageSize is outside the PE32 address space");

    const std::uint32_t nt = u32(0x3cu);
    if (!has(file_image.size(), nt, 24u) ||
        file_image[nt] != 'P' || file_image[nt + 1u] != 'E' ||
        file_image[nt + 2u] != 0 || file_image[nt + 3u] != 0)
        return fail("PE NT header is truncated or has an invalid signature");

    const std::uint16_t section_count = u16(std::size_t(nt) + 6u);
    const std::uint16_t optional_size = u16(std::size_t(nt) + 20u);
    const std::uint64_t optional = std::uint64_t(nt) + 24u;
    if (section_count == 0u || optional_size < 64u ||
        !has(file_image.size(), optional, optional_size))
        return fail("PE COFF/optional header is incomplete");
    if (u16(std::size_t(optional)) != 0x010bu)
        return fail("XEX guest image is not PE32");

    const std::uint32_t pe_image_size = u32(std::size_t(optional) + 56u);
    const std::uint32_t headers_size = u32(std::size_t(optional) + 60u);
    const std::uint64_t section_table = optional + optional_size;
    const std::uint64_t section_table_bytes =
        std::uint64_t(section_count) * 40u;
    if (!pe_image_size || pe_image_size > loaded_image_size ||
        !headers_size || headers_size > pe_image_size ||
        !has(file_image.size(), 0u, headers_size) ||
        !has(file_image.size(), section_table, section_table_bytes) ||
        section_table + section_table_bytes > headers_size)
        return fail("PE SizeOfImage/SizeOfHeaders/section table is inconsistent");

    std::vector<Range> virtual_ranges;
    std::vector<Range> raw_ranges;
    virtual_ranges.reserve(section_count);
    raw_ranges.reserve(section_count);
    struct Copy {
        std::uint32_t raw;
        std::uint32_t rva;
        std::uint32_t bytes;
    };
    std::vector<Copy> copies;
    copies.reserve(section_count);

    for (std::uint32_t i = 0; i < section_count; ++i) {
        const std::size_t at = std::size_t(section_table + std::uint64_t(i) * 40u);
        const std::uint32_t virtual_size = u32(at + 8u);
        const std::uint32_t virtual_address = u32(at + 12u);
        const std::uint32_t raw_size = u32(at + 16u);
        const std::uint32_t raw_pointer = u32(at + 20u);
        const std::uint32_t extent = virtual_size ? virtual_size : raw_size;

        if (!extent) {
            if (raw_size) return fail("PE section has raw bytes but no virtual extent");
            continue;
        }
        const std::uint64_t virtual_end =
            std::uint64_t(virtual_address) + extent;
        if (virtual_address < headers_size || virtual_end > pe_image_size ||
            virtual_end > loaded_image_size)
            return fail("PE section virtual range exceeds SizeOfImage");
        virtual_ranges.push_back(
            {virtual_address, static_cast<std::uint32_t>(virtual_end)});

        const std::uint32_t copy_size = (std::min)(raw_size, extent);
        if (raw_size) {
            if (raw_pointer < headers_size ||
                !has(file_image.size(), raw_pointer, raw_size))
                return fail("PE section raw range exceeds the decrypted file image");
            const std::uint64_t raw_end = std::uint64_t(raw_pointer) + raw_size;
            if (raw_end > std::numeric_limits<std::uint32_t>::max())
                return fail("PE section raw range wraps 32-bit file offsets");
            raw_ranges.push_back(
                {raw_pointer, static_cast<std::uint32_t>(raw_end)});
        }
        if (copy_size)
            copies.push_back({raw_pointer, virtual_address, copy_size});
    }

    const auto ranges_overlap = [](std::vector<Range>& ranges) {
        std::sort(ranges.begin(), ranges.end(), [](const Range& a, const Range& b) {
            return a.begin < b.begin;
        });
        for (std::size_t i = 1; i < ranges.size(); ++i)
            if (ranges[i].begin < ranges[i - 1u].end) return true;
        return false;
    };
    if (ranges_overlap(virtual_ranges))
        return fail("PE sections overlap in the loaded virtual image");
    if (ranges_overlap(raw_ranges))
        return fail("PE sections overlap in the decrypted file image");

    std::vector<std::uint8_t> loaded(loaded_image_size, std::uint8_t{0});
    std::copy_n(file_image.begin(), headers_size, loaded.begin());
    for (const auto& copy : copies)
        std::copy_n(file_image.begin() + copy.raw, copy.bytes,
                    loaded.begin() + copy.rva);
    file_image.swap(loaded);
    error.clear();
    return true;
}


// XEX2 import-record VAs are a separate loader overlay. Their ordinal/type
// words are stored in the decrypted basefile at file-image offset VA-ImageBase,
// even when the corresponding PE section has a different PointerToRawData.
// Restore only these explicitly enumerated four-byte slots after PE section
// mapping; never revert code/data sections to RVA-as-file-offset addressing.
inline bool RestoreXexImportRecordSlots(
    const std::vector<std::uint8_t>& xex_file,
    const std::vector<std::uint8_t>& pe_file_image,
    std::vector<std::uint8_t>& loaded_image,
    std::uint32_t image_base,
    std::string& error) {
    struct Slot {
        std::uint32_t offset;
    };
    const auto fail = [&error](const char* message) {
        error = message;
        return false;
    };
    const auto has = [](std::size_t size, std::uint64_t at,
                        std::uint64_t bytes) noexcept {
        return at <= size && bytes <= std::uint64_t(size) - at;
    };
    const auto be16 = [](const std::uint8_t* p) noexcept {
        return (std::uint16_t(p[0]) << 8u) | std::uint16_t(p[1]);
    };
    const auto be32 = [](const std::uint8_t* p) noexcept {
        return (std::uint32_t(p[0]) << 24u) |
               (std::uint32_t(p[1]) << 16u) |
               (std::uint32_t(p[2]) << 8u) |
               std::uint32_t(p[3]);
    };

    if (xex_file.size() < 0x18u ||
        std::memcmp(xex_file.data(), "XEX2", 4) != 0 || !image_base)
        return fail("invalid XEX2 header or guest image base");

    const std::uint32_t header_count = be32(xex_file.data() + 0x14u);
    if (header_count > 0x10000u ||
        !has(xex_file.size(), 0x18u, std::uint64_t(header_count) * 8u))
        return fail("XEX2 optional-header table is truncated");

    std::uint32_t import_header = 0;
    bool found_imports = false;
    for (std::uint32_t i = 0; i < header_count; ++i) {
        const auto* entry = xex_file.data() + 0x18u + std::uint64_t(i) * 8u;
        if (be32(entry) != 0x000103ffu) continue;
        if (found_imports)
            return fail("XEX2 contains duplicate import-library headers");
        import_header = be32(entry + 4u);
        found_imports = true;
    }
    if (!found_imports) {
        error.clear();
        return true;
    }
    if (!has(xex_file.size(), import_header, 12u))
        return fail("XEX2 import-library header is truncated");

    const auto* header = xex_file.data() + import_header;
    const std::uint32_t names_size = be32(header + 4u);
    const std::uint32_t library_count = be32(header + 8u);
    std::uint64_t cursor = std::uint64_t(import_header) + 12u + names_size;
    if (library_count > 4096u || cursor > xex_file.size())
        return fail("XEX2 import-library names or count are invalid");

    std::vector<Slot> slots;
    for (std::uint32_t library = 0; library < library_count; ++library) {
        if (!has(xex_file.size(), cursor, 0x28u))
            return fail("XEX2 import-library record header is truncated");
        const auto* record = xex_file.data() + cursor;
        const std::uint32_t library_size = be32(record);
        const std::uint16_t import_count = be16(record + 0x26u);
        const std::uint64_t required =
            0x28u + std::uint64_t(import_count) * 4u;
        if (library_size < required ||
            !has(xex_file.size(), cursor, library_size))
            return fail("XEX2 import-library record array exceeds its record");
        for (std::uint32_t i = 0; i < import_count; ++i) {
            const std::uint32_t record_va = be32(record + 0x28u + i * 4u);
            if (record_va < image_base || (record_va & 3u) != 0u)
                return fail("XEX2 import-record VA is below base or unaligned");
            const std::uint64_t offset = std::uint64_t(record_va) - image_base;
            if (!has(pe_file_image.size(), offset, 4u) ||
                !has(loaded_image.size(), offset, 4u))
                return fail("XEX2 import-record slot is outside the guest image");
            const std::uint32_t word = be32(pe_file_image.data() + offset);
            // XEX2 encodes function records with type byte 1 and data records
            // with type byte 0. The next byte is library/version metadata and
            // is intentionally not constrained to zero.
            if ((word >> 24u) > 1u)
                return fail("XEX2 import-record source word has an unknown type");
            slots.push_back({static_cast<std::uint32_t>(offset)});
        }
        cursor += library_size;
    }

    std::sort(slots.begin(), slots.end(),
              [](const Slot& a, const Slot& b) { return a.offset < b.offset; });
    for (std::size_t i = 1; i < slots.size(); ++i)
        if (slots[i].offset == slots[i - 1u].offset)
            return fail("XEX2 import libraries contain duplicate record VAs");

    // All source slots are validated before the first write, so malformed
    // metadata cannot leave a partially restored guest image.
    for (const auto& slot : slots)
        std::copy_n(pe_file_image.begin() + slot.offset, 4u,
                    loaded_image.begin() + slot.offset);
    error.clear();
    return true;
}

} // namespace hulk::xex_image
