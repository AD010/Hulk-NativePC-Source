#!/usr/bin/env python3
"""Preserve source XEX import descriptors without remapping the XEX basefile."""
from __future__ import annotations

import hashlib
import re
import sys
from pathlib import Path

SDK_CPP = Path("runtime/xex/xex.cpp")
SDK_HEADER = Path("runtime/xex/xex.h")
UPSTREAM_CPP_BLOB = "bb47cc3c44a732d12c55292acb3f7056689e4f17"
UPSTREAM_HEADER_BLOB = "c61accc6576dea7ab5a5702869ad5f7438e2513d"
CPP_MARKER = "HULK_XEX_BASEFILE_IMPORT_SOURCE_V1"
HEADER_MARKER = "HULK_IMPORT_DESCRIPTOR_SOURCE_WORD_V1"

IMPORT_OLD = """struct Import {
    uint32_t record = 0;
    uint16_t ordinal = 0;
    bool function = false;
};"""

IMPORT_NEW = """struct Import {
    uint32_t record = 0;
    uint16_t ordinal = 0;
    bool function = false;
    // The descriptor is read from the original XEX basefile before the
    // runtime loader rewrites its slot or thunk.
    uint32_t source_word = 0xFFFFFFFFu; // HULK_IMPORT_DESCRIPTOR_SOURCE_WORD_V1
};"""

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

READ_IMPORTS_NEW = """// XEX import records are guest VAs in the decompressed basefile. Image::Read32
// intentionally uses image.memory[record - image.base]; do not translate
// through PE PointerToRawData as though Windows had loaded this PE.
void ReadImports(const Reader& r, Image& img) { // HULK_XEX_BASEFILE_IMPORT_SOURCE_V1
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
                im.source_word = value;
                im.ordinal = uint16_t(value);
                im.function = (value >> 24) == 1;
            }
            lib.imports.push_back(im);
        }
        img.import_libraries.push_back(std::move(lib));
        o += lib_size;
    }
}"""

def git_blob_sha(source: str) -> str:
    data = source.encode("utf-8")
    header = f"blob {len(data)}\0".encode("ascii")
    return hashlib.sha1(header + data).hexdigest()

def replace_once(source: str, old: str, new: str, label: str) -> str:
    count = source.count(old)
    if count != 1:
        raise ValueError(f"XEX basefile {label} anchor mismatch: found {count}, expected 1")
    return source.replace(old, new, 1)

def patch_import_struct(source: str) -> str:
    if HEADER_MARKER in source:
        if source.count(HEADER_MARKER) != 1 or "uint32_t source_word = 0xFFFFFFFFu;" not in source:
            raise ValueError("Pinned XEX Import struct has a partial or duplicate source-word patch")
        return source
    return replace_once(source, IMPORT_OLD, IMPORT_NEW, "Import struct")

def strip_cpp_comments(source: str) -> str:
    """Remove C++ line/block comments before checking executable source tokens."""
    return re.sub(r"//[^\\r\\n]*|/\\*[\\s\\S]*?\\*/", "", source)


def patch_read_imports(source: str) -> str:
    if CPP_MARKER in source:
        if (source.count(CPP_MARKER) != 1 or
            "im.source_word = value;" not in source or
            "if (img.Read32(im.record, value))" not in source):
            raise ValueError("Pinned XEX ReadImports has a partial or duplicate basefile patch")
        # The correct explanatory comment names PointerToRawData explicitly.
        # Validate executable C++ tokens rather than prose in comments.
        implementation = re.sub(r"//[^\r\n]*|/\*[\s\S]*?\*/", "", source)
        for forbidden in ("MapBasefileToLoadedImage", "ReadImportDescriptorWord",
                          "PointerToRawData", "file_image_layout"):
            if forbidden in implementation:
                raise ValueError(f"Unexpected PE file-layout remapping token remains: {forbidden}")
        return source
    return replace_once(source, READ_IMPORTS_OLD, READ_IMPORTS_NEW, "ReadImports")

def patch_header(source: str) -> str:
    if git_blob_sha(source) != UPSTREAM_HEADER_BLOB and HEADER_MARKER not in source:
        raise ValueError("Pinned SDK xex.h does not match the reviewed upstream blob")
    return patch_import_struct(source)

def patch_cpp(source: str) -> str:
    if git_blob_sha(source) != UPSTREAM_CPP_BLOB and CPP_MARKER not in source:
        raise ValueError("Pinned SDK xex.cpp does not match the reviewed upstream blob")
    return patch_read_imports(source)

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
        raise ValueError("XEX basefile import metadata patch is not idempotent")
    cpp.write_text(patched_cpp, encoding="utf-8", newline="\n")
    hdr.write_text(patched_hdr, encoding="utf-8", newline="\n")

def verify_sdk(root: Path) -> None:
    cpp = (root / SDK_CPP).read_text(encoding="utf-8")
    hdr = (root / SDK_HEADER).read_text(encoding="utf-8")
    required_cpp = (
        CPP_MARKER, "if (img.Read32(im.record, value))", "im.source_word = value;",
        "im.ordinal = uint16_t(value);", "im.function = (value >> 24) == 1;",
    )
    if any(token not in cpp for token in required_cpp):
        raise ValueError("SDK XEX loader does not retain original basefile import descriptors")
    if HEADER_MARKER not in hdr or "uint32_t source_word = 0xFFFFFFFFu;" not in hdr:
        raise ValueError("SDK XEX Import metadata is missing source_word")
    # The patch's explanatory comments intentionally name the forbidden PE
    # field. Verify executable C++ tokens only, matching patch_read_imports().
    cpp_implementation = strip_cpp_comments(cpp)
    hdr_implementation = strip_cpp_comments(hdr)
    for forbidden in ("MapBasefileToLoadedImage", "ReadImportDescriptorWord",
                      "PointerToRawData", "file_image_layout"):
        if forbidden in cpp_implementation or forbidden in hdr_implementation:
            raise ValueError(f"SDK XEX loader still contains incorrect PE layout remapping: {forbidden}")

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
    print("[HULK/XEX-BASEFILE] source import descriptors retained using base-relative XEX guest addresses")
    return 0

if __name__ == "__main__":
    try:
        raise SystemExit(main())
    except (OSError, ValueError) as exc:
        print(f"[HULK/XEX-BASEFILE] error: {exc}", file=sys.stderr)
        raise SystemExit(2)
