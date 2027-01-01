#!/usr/bin/env python3
"""Repair the pinned XEX SDK's raw-PE versus loaded-image address mapping."""
from __future__ import annotations

import hashlib
import sys
from pathlib import Path

SDK_CPP = Path("runtime/xex/xex.cpp")
SDK_HEADER = Path("runtime/xex/xex.h")
UPSTREAM_CPP_BLOB = "bb47cc3c44a732d12c55292acb3f7056689e4f17"
UPSTREAM_HEADER_BLOB = "c61accc6576dea7ab5a5702869ad5f7438e2513d"
CPP_MARKER = "HULK_SECTION_MAPPED_BASEFILE_V1"
HEADER_MARKER = "HULK_SECTION_RAW_COORDINATES_V1"
IMAGE_LAYOUT_MARKER = "HULK_XEX_FILE_IMAGE_RETAINED_V1"

INCLUDE_OLD = "#include <utility>\n"
INCLUDE_NEW = "#include <algorithm>\n#include <utility>\n"

SECTION_OLD = """struct Section {
    std::string name;
    uint32_t va = 0;
    uint32_t size = 0;
    uint32_t flags = 0;
};"""
IMPORT_OLD = """struct Import {
    uint32_t record = 0;
    uint16_t ordinal = 0;
    bool function = false;
};"""
IMPORT_NEW = """struct Import {
    uint32_t record = 0;
    uint16_t ordinal = 0;
    bool function = false;
    // Original XEX file-image descriptor word. The mapped guest IAT/thunk
    // at `record` is a different view and must never replace this metadata.
    uint32_t source_word = 0xFFFFFFFFu; // HULK_IMPORT_DESCRIPTOR_SOURCE_WORD_V1
};"""

SECTION_NEW = """struct Section {
    std::string name;
    uint32_t va = 0;
    uint32_t size = 0;
    uint32_t raw_size = 0;
    uint32_t raw_pointer = 0;
    uint32_t flags = 0;
};"""

READ_SECTIONS_OLD = """        sec.name = Name(s, 8);
        sec.size = Le32(s + 8);
        sec.va = img.base + Le32(s + 12);
        sec.flags = Le32(s + 36);"""
READ_SECTIONS_NEW = """        sec.name = Name(s, 8);
        sec.size = Le32(s + 8);
        sec.va = img.base + Le32(s + 12);
        sec.raw_size = Le32(s + 16);
        sec.raw_pointer = Le32(s + 20);
        sec.flags = Le32(s + 36);"""

READ_IMPORTS_OLD = """void ReadImports(const Reader& r, Image& img) {
    uint32_t at = 0;
    if (!r.Header(kImportLibraries, at) || !r.Has(at, 12)) return;
    uint32_t names_size = r.U32(at + 4);
    uint32_t count = r.U32(at + 8);
    std::vector<std::string> names = ImportNames(r, at + 12, names_size);
    uint32_t o = at + 12 + names_size;
    for (uint32_t i = 0; i < count && r.Has(o, 0x28); i++) {
        uint32_t lib_size = r.U32(o);
        ImportLibrary lib;
        lib.version = r.U32(o + 0x1C);
        lib.min_version = r.U32(o + 0x20);
        uint16_t name = r.U16(o + 0x24) & 0xFF;  // older XDK builds leave a stray high byte
        uint16_t records = r.U16(o + 0x26);
        if (name < names.size()) lib.name = names[name];
        for (uint32_t k = 0; k < records && r.Has(o + 0x28 + k * 4, 4); k++) {
            Import im;
            im.record = r.U32(o + 0x28 + k * 4);
            uint32_t value = 0;
            if (img.Read32(im.record, value)) {
                im.ordinal = uint16_t(value);
                im.function = (value >> 24) == 1;
            }
            lib.imports.push_back(im);
        }
        img.import_libraries.push_back(std::move(lib));
        o += lib_size;
    }
}"""

READ_IMPORTS_NEW = """// XEX import descriptors are addressed by guest VA, but Basic/Stored image
// input is a PE file image. Resolve section-backed descriptors using
// PointerToRawData + (RVA - Section.VirtualAddress), never flat VA-ImageBase.
uint32_t ReadImportDescriptorWord(const Image& img, uint32_t record) {
    if (!img.file_image_layout) {
        uint32_t value = 0;
        return img.Read32(record, value) ? value : 0xFFFFFFFFu;
    }
    const auto& file = img.file_image;
    if (record < img.base || file.size() < 0x40u) return 0xFFFFFFFFu;

    const uint64_t nt = Le32(file.data() + 0x3Cu);
    if (nt > file.size() || file.size() - size_t(nt) < 24u ||
        std::memcmp(file.data() + size_t(nt), "PE\\0\\0", 4) != 0)
        return 0xFFFFFFFFu;
    const uint16_t machine = Le16(file.data() + size_t(nt) + 4u);
    const uint16_t section_count = Le16(file.data() + size_t(nt) + 6u);
    const uint16_t optional_size = Le16(file.data() + size_t(nt) + 20u);
    const uint64_t optional = nt + 24u;
    if (machine != 0x01F2u || optional_size < 64u ||
        optional > file.size() || optional_size > file.size() - size_t(optional) ||
        Le16(file.data() + size_t(optional)) != 0x010Bu ||
        Le32(file.data() + size_t(optional) + 28u) != img.base)
        return 0xFFFFFFFFu;

    const uint32_t size_image = Le32(file.data() + size_t(optional) + 56u);
    const uint32_t size_headers = Le32(file.data() + size_t(optional) + 60u);
    const uint64_t section_table = optional + optional_size;
    if (!size_image || !size_headers || size_headers > file.size() ||
        size_headers > size_image || section_table > size_headers ||
        uint64_t(section_count) * 40u > uint64_t(size_headers) - section_table ||
        section_count != img.sections.size())
        return 0xFFFFFFFFu;

    const uint64_t rva = uint64_t(record) - img.base;
    if (rva > size_image || 4u > uint64_t(size_image) - rva)
        return 0xFFFFFFFFu;

    uint64_t raw_offset = 0;
    const bool header_owner =
        rva <= size_headers && 4u <= uint64_t(size_headers) - rva;
    const Section* selected = nullptr;
    uint64_t selected_delta = 0;
    for (const Section& section : img.sections) {
        if (section.va < img.base || record < section.va) continue;
        const uint64_t delta = uint64_t(record) - section.va;
        const uint64_t virtual_extent = section.size ? section.size : section.raw_size;
        if (delta > virtual_extent || 4u > virtual_extent - delta) continue;
        if (selected) return 0xFFFFFFFFu; // overlapping/ambiguous section ownership
        selected = &section;
        selected_delta = delta;
    }

    if (header_owner) {
        if (selected) return 0xFFFFFFFFu; // header/section overlap is not a valid owner
        raw_offset = rva;
    } else {
        if (!selected || selected_delta > selected->raw_size ||
            4u > uint64_t(selected->raw_size) - selected_delta)
            return 0xFFFFFFFFu; // includes PE virtual zero-fill tails
        raw_offset = uint64_t(selected->raw_pointer) +
            (uint64_t(record) - selected->va);
    }
    if (raw_offset > file.size() || 4u > uint64_t(file.size()) - raw_offset)
        return 0xFFFFFFFFu;
    return Be32(file.data() + size_t(raw_offset));
}

void ReadImports(const Reader& r, Image& img) {
    uint32_t at = 0;
    if (!r.Header(kImportLibraries, at) || !r.Has(at, 12)) return;
    uint32_t names_size = r.U32(at + 4);
    uint32_t count = r.U32(at + 8);
    std::vector<std::string> names = ImportNames(r, at + 12, names_size);
    uint32_t o = at + 12 + names_size;
    for (uint32_t i = 0; i < count && r.Has(o, 0x28); i++) {
        uint32_t lib_size = r.U32(o);
        ImportLibrary lib;
        lib.version = r.U32(o + 0x1C);
        lib.min_version = r.U32(o + 0x20);
        uint16_t name = r.U16(o + 0x24) & 0xFF;  // older XDK builds leave a stray high byte
        uint16_t records = r.U16(o + 0x26);
        if (name < names.size()) lib.name = names[name];
        for (uint32_t k = 0; k < records && r.Has(o + 0x28 + k * 4, 4); k++) {
            Import im;
            im.record = r.U32(o + 0x28 + k * 4);
            im.source_word = ReadImportDescriptorWord(img, im.record);
            const uint32_t record_type = im.source_word >> 24;
            if (record_type <= 1u) {
                im.ordinal = uint16_t(im.source_word);
                im.function = record_type == 1u;
            }
            lib.imports.push_back(im);
        }
        img.import_libraries.push_back(std::move(lib));
        o += lib_size;
    }
}"""

READ_IMAGE_OLD = """// the header's fields and what the loaded image's headers describe
void ReadImage(const Reader& r, Image& img) {
    uint32_t security = r.U32(kSecurityOffset);
    img.module_flags = r.U32(kModuleFlags);
    img.image_flags = r.U32(security + kImageFlags);
    img.base = r.U32(security + kLoadAddress);
    r.Header(kImageBase, img.base);
    ReadSections(img);
    ReadLibraries(r, img);
    ReadImports(r, img);
    ReadResources(r, img);
    ReadFields(r, img);
}"""

READ_IMAGE_NEW = r"""// HULK_SECTION_MAPPED_BASEFILE_V1
// Read PE/XEX headers while memory still contains the decompressed PE file image.
void ReadImageHeader(const Reader& r, Image& img) {
    uint32_t security = r.U32(kSecurityOffset);
    img.module_flags = r.U32(kModuleFlags);
    img.image_flags = r.U32(security + kImageFlags);
    img.base = r.U32(security + kLoadAddress);
    r.Header(kImageBase, img.base);
    ReadSections(img);
}

// Import records contain guest VAs and can only be read after the PE sections
// have been placed at their RVAs in the title's loaded address space.
void ReadImageMetadata(const Reader& r, Image& img) {
    ReadLibraries(r, img);
    ReadImports(r, img);
    ReadResources(r, img);
    ReadFields(r, img);
}

// XEX Basic/Stored compression yields a PE file image. Recreate the actual
// loaded layout: headers remain at RVA zero; section bytes move from
// PointerToRawData to VirtualAddress; zero-filled virtual tails stay zero.
// This is required by U32/Ptr/Contains, PData traversal, signature scanning,
// PPC analysis, and guest memory mapping, all of which address image.base+RVA.
bool MapBasefileToLoadedImage(Image& img, std::string& error) {
    const std::vector<uint8_t>& file = img.file_image;
    if (file.size() < 0x40 || file[0] != 'M' || file[1] != 'Z') {
        error = "decompressed XEX basefile is not a PE file image";
        return false;
    }
    const uint32_t nt = Le32(file.data() + 0x3C);
    if (uint64_t(nt) + 24 > file.size() || std::memcmp(file.data() + nt, "PE\0\0", 4)) {
        error = "decompressed XEX basefile has an invalid PE signature";
        return false;
    }
    const uint16_t machine = Le16(file.data() + nt + 4);
    const uint16_t section_count = Le16(file.data() + nt + 6);
    const uint16_t optional_size = Le16(file.data() + nt + 20);
    const uint32_t optional = nt + 24;
    if (machine != 0x01F2 || optional_size < 64 ||
        uint64_t(optional) + optional_size > file.size() ||
        Le16(file.data() + optional) != 0x010B) {
        error = "XEX PE image is not a supported PPC32 PE32 image";
        return false;
    }
    const uint32_t image_base = Le32(file.data() + optional + 28);
    const uint32_t size_image = Le32(file.data() + optional + 56);
    const uint32_t size_headers = Le32(file.data() + optional + 60);
    const uint32_t section_table = optional + optional_size;
    if (image_base != img.base || !size_image || size_image > 128u * 1024u * 1024u ||
        !size_headers || size_headers > file.size() || size_headers > size_image ||
        uint64_t(section_table) + uint64_t(section_count) * 40u > size_headers ||
        section_count != img.sections.size()) {
        error = "PE image base, SizeOfImage, headers, or section table is inconsistent";
        return false;
    }

    std::vector<uint8_t> loaded(size_image, 0);
    std::copy_n(file.data(), size_headers, loaded.data());
    std::vector<std::pair<uint32_t, uint32_t>> virtual_ranges;
    virtual_ranges.reserve(img.sections.size());
    for (const Section& section : img.sections) {
        if (section.va < img.base) {
            error = "PE section VA is below ImageBase";
            return false;
        }
        const uint32_t rva = section.va - img.base;
        const uint32_t extent = section.size ? section.size : section.raw_size;
        if (rva > size_image || extent > size_image - rva ||
            (section.raw_size &&
             (section.raw_pointer < size_headers ||
              section.raw_pointer > file.size() ||
              section.raw_size > file.size() - section.raw_pointer))) {
            error = "PE section raw or virtual extent is outside its image";
            return false;
        }
        if (extent) {
            for (const auto& previous : virtual_ranges) {
                if (rva < previous.second && previous.first < rva + extent) {
                    error = "PE sections have overlapping virtual ranges";
                    return false;
                }
            }
            virtual_ranges.emplace_back(rva, rva + extent);
        }
        const uint32_t copy_bytes = std::min(extent, section.raw_size);
        if (copy_bytes)
            std::copy_n(file.data() + section.raw_pointer, copy_bytes, loaded.data() + rva);
    }
    img.memory = std::move(loaded);
    return true;
}

"""

LOAD_OLD = """    memory.resize(r.U32(security + kImageSize));
    ReadImage(r, *this);
    return true;"""
LOAD_NEW = """    memory.resize(r.U32(security + kImageSize));
    file_image = memory;
    ReadImageHeader(r, *this);
    file_image_layout = ff.compression == kBasic || ff.compression == kStored;
    if (file_image_layout && !MapBasefileToLoadedImage(*this, error)) return false;
    ReadImageMetadata(r, *this);
    return true;"""

PATCH_OLD = """    patched.memory.resize(t.U32(t.U32(kSecurityOffset) + kImageSize));
    if (!CopyRange(r, delta + DeltaHeader::kImageSource, memory, patched.memory) ||
        !ApplyImageDeltas(data, r.U32(ff.info + 4), window, patched.memory)) {
        error = "patch does not fit this image";
        return false;
    }
    ReadImage(t, patched);"""
PATCH_NEW = """    patched.file_image.resize(t.U32(t.U32(kSecurityOffset) + kImageSize));
    if (!CopyRange(r, delta + DeltaHeader::kImageSource, file_image, patched.file_image) ||
        !ApplyImageDeltas(data, r.U32(ff.info + 4), window, patched.file_image)) {
        error = "patch does not fit this image";
        return false;
    }
    patched.file_image_layout = file_image_layout;
    patched.memory = patched.file_image;
    ReadImageHeader(t, patched);
    if (patched.file_image_layout && !MapBasefileToLoadedImage(patched, error)) return false;
    ReadImageMetadata(t, patched);"""

def git_blob_sha(source: str) -> str:
    data = source.encode("utf-8")
    header = f"blob {len(data)}\0".encode("ascii")
    return hashlib.sha1(header + data).hexdigest()

def replace_once(source: str, old: str, new: str, label: str) -> str:
    count = source.count(old)
    if count != 1:
        raise ValueError(f"XEX section-map {label} anchor mismatch: found {count}, expected 1")
    return source.replace(old, new, 1)

def patch_header(source: str) -> str:
    if HEADER_MARKER in source or IMAGE_LAYOUT_MARKER in source:
        if (source.count(HEADER_MARKER) != 1 or
            source.count(IMAGE_LAYOUT_MARKER) != 1 or
            source.count("HULK_IMPORT_DESCRIPTOR_SOURCE_WORD_V1") != 1):
            raise ValueError("Pinned XEX header contains a partial/duplicate section/import patch")
        if ("uint32_t raw_size = 0;" not in source or
            "std::vector<uint8_t> file_image;" not in source or
            "uint32_t source_word = 0xFFFFFFFFu;" not in source):
            raise ValueError("Pinned XEX header is missing raw/layout/import descriptor state")
        return source
    if git_blob_sha(source) != UPSTREAM_HEADER_BLOB:
        raise ValueError("Pinned SDK xex.h does not match the reviewed upstream blob")
    source = replace_once(source, SECTION_OLD,
        SECTION_NEW.replace("uint32_t raw_pointer = 0;", "uint32_t raw_pointer = 0; // " + HEADER_MARKER),
        "Section definition")
    source = replace_once(source, IMPORT_OLD, IMPORT_NEW, "XEX import descriptor provenance")
    image_old = """    std::vector<uint8_t> header;  // the XEX header, up to the image data
    std::vector<uint8_t> memory;"""
    image_new = """    std::vector<uint8_t> header;  // the XEX header, up to the image data
    std::vector<uint8_t> file_image;  // original PE basefile retained for XEX delta updates
    std::vector<uint8_t> memory;      // loaded image with PE sections placed at their RVAs
    bool file_image_layout = false;   // Basic/Stored input requires file-offset section mapping"""
    return replace_once(source, image_old, image_new + " // " + IMAGE_LAYOUT_MARKER,
        "Image storage layout")

def patch_cpp(source: str) -> str:
    if CPP_MARKER in source:
        if (source.count(CPP_MARKER) != 1 or
            "MapBasefileToLoadedImage" not in source or
            "ReadImportDescriptorWord" not in source or
            "selected->raw_pointer" not in source or
            "selected->va" not in source or
            "im.source_word = ReadImportDescriptorWord(img, im.record)" not in source):
            raise ValueError("Pinned XEX source contains a partial/duplicate section/import patch")
        return source
    if git_blob_sha(source) != UPSTREAM_CPP_BLOB:
        raise ValueError("Pinned SDK xex.cpp does not match the reviewed upstream blob")
    source = replace_once(source, INCLUDE_OLD, INCLUDE_NEW, "standard includes")
    source = replace_once(source, READ_SECTIONS_OLD, READ_SECTIONS_NEW, "PE section fields")
    source = replace_once(source, READ_IMPORTS_OLD, READ_IMPORTS_NEW, "XEX source import descriptor reader")
    source = replace_once(source, READ_IMAGE_OLD, READ_IMAGE_NEW, "image reader split")
    source = replace_once(source, PATCH_OLD, PATCH_NEW, "XEX title-update file-image preservation")
    source = replace_once(source, LOAD_OLD, LOAD_NEW, "XEX load sequence")
    return source

def patch_sdk(root: Path) -> None:
    root = root.resolve()
    cpp = root / SDK_CPP
    hdr = root / SDK_HEADER
    if not cpp.is_file() or not hdr.is_file():
        raise FileNotFoundError("Pinned SDK XEX loader source/header is missing")
    original_cpp = cpp.read_text(encoding="utf-8")
    original_hdr = hdr.read_text(encoding="utf-8")
    patched_cpp = patch_cpp(original_cpp)
    patched_hdr = patch_header(original_hdr)
    if patch_cpp(patched_cpp) != patched_cpp or patch_header(patched_hdr) != patched_hdr:
        raise ValueError("XEX PE section-map patch is not idempotent")
    cpp.write_text(patched_cpp, encoding="utf-8", newline="\n")
    hdr.write_text(patched_hdr, encoding="utf-8", newline="\n")

def verify_sdk(root: Path) -> None:
    cpp = (root / SDK_CPP).read_text(encoding="utf-8")
    hdr = (root / SDK_HEADER).read_text(encoding="utf-8")
    required_cpp = (
        "MapBasefileToLoadedImage", "ReadImageHeader(r, *this)",
        "ReadImageMetadata(r, *this)", "PointerToRawData", "VirtualAddress",
        "ff.compression == kBasic || ff.compression == kStored",
        "file_image = memory", "patched.file_image", "patched.memory = patched.file_image",
        "ReadImportDescriptorWord", "selected->raw_pointer", "selected->va",
        "size_headers", "raw_offset", "im.source_word",
    )
    if any(token not in cpp for token in required_cpp):
        raise ValueError("SDK XEX loader lacks a required PE section mapping operation")
    if ("raw_size = 0" not in hdr or HEADER_MARKER not in hdr or
        "std::vector<uint8_t> file_image;" not in hdr or
        "bool file_image_layout = false;" not in hdr or
        "uint32_t source_word = 0xFFFFFFFFu;" not in hdr or
        "HULK_IMPORT_DESCRIPTOR_SOURCE_WORD_V1" not in hdr or IMAGE_LAYOUT_MARKER not in hdr):
        raise ValueError("SDK XEX Image does not preserve raw and loaded PE layouts")

def main() -> int:
    if len(sys.argv) not in (2, 3):
        print("usage: patch_sdk_xex_image_section_mapping.py SDK_ROOT [--verify]", file=sys.stderr)
        return 2
    root = Path(sys.argv[1])
    if len(sys.argv) == 3:
        if sys.argv[2] != "--verify":
            print("unknown option", file=sys.stderr)
            return 2
        verify_sdk(root)
    else:
        patch_sdk(root)
        verify_sdk(root)
    print("[HULK/XEX-PE-MAP] XEX Basic/Stored PE sections are remapped from file offsets to loaded RVAs")
    return 0

if __name__ == "__main__":
    try:
        raise SystemExit(main())
    except (OSError, ValueError) as exc:
        print(f"[HULK/XEX-PE-MAP] error: {exc}", file=sys.stderr)
        raise SystemExit(2)
