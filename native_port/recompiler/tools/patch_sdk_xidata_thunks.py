#!/usr/bin/env python3
"""Expose the USA XEX's executable .xidata branch thunks to PPC dispatch."""
from pathlib import Path
import hashlib
import sys

SOURCE = Path("tools/recomp/analysis.cpp")
# patch_sdk_import_thunks.py runs first in CMake and changes AddImports in this file.
# This is the exact git blob after that verified patch, before the .xidata edits.
PIN = "9a28b7b45d7ace8765a63c1f1bba3df29d1a3355"

SEED_ANCHOR = """void Analysis::SeedPointers() {
    std::vector<uint32_t> targets;
"""
SEED_INSERT = """    // USA XEX .xidata is executable code, but unlike .text its thunk entries
    // have no .pdata rows. Each ordinary 16-byte thunk is lis/addi/mtctr/bctr.
    // Seed both addresses: the thunk itself and the PPC destination it jumps to.
    // Import thunks have already been marked as data by AddImports().
    for (const auto& section : img.sections) {
        if (section.name != ".xidata" || !(section.flags & xex::kExecute) || section.size < 16)
            continue;
        const uint64_t section_end = uint64_t(section.va) + section.size;
        for (uint32_t at = section.va; uint64_t(at) + 16 <= section_end; at += 16) {
            if (CoverAt(at) == kData || functions.count(at)) continue;
            const uint32_t lis = img.U32(at);
            const uint32_t addi = img.U32(at + 4);
            if ((lis & 0xFFFF0000u) != 0x3D600000u ||
                (addi & 0xFFFF0000u) != 0x396B0000u ||
                img.U32(at + 8) != 0x7D6903A6u || img.U32(at + 12) != 0x4E800420u)
                continue;
            const uint32_t high = (lis & 0xFFFFu) << 16;
            const uint32_t low = (addi & 0x8000u)
                ? ((addi & 0xFFFFu) | 0xFFFF0000u) : (addi & 0xFFFFu);
            const uint32_t destination = high + low;
            if (!IsCode(destination)) continue;
            targets.push_back(at);
            targets.push_back(destination);
        }
    }
"""

GAP_ANCHOR = """void Analysis::GapFill() {
    for (uint32_t a = lo_; a + 4 <= hi_; a += 4) {
"""
GAP_INSERT = """        // .xidata is a thunk table, not a contiguous PPC function section.
        // Only exact direct-branch thunks seeded above are code; leave import
        // records, zero padding and non-thunk records out of gap filling.
        const xex::Section* section = img.SectionAt(a);
        if (section && section->name == ".xidata" && !functions.count(a)) continue;
"""

PATCH_MARKERS = (SEED_INSERT, GAP_INSERT)
PATCH_SIGNATURES = (
    'for (const auto& section : img.sections)',
    'const uint32_t lis = img.U32(at);',
    'const uint32_t destination = high + low;',
    'if (section && section->name == ".xidata" && !functions.count(a)) continue;',
)


def git_blob_sha1(source: str) -> str:
    data = source.encode("utf-8")
    header = f"blob {len(data)}\0".encode("ascii")
    return hashlib.sha1(header + data).hexdigest()


def replace_once(source: str, old: str, new: str, label: str) -> str:
    count = source.count(old)
    if count != 1:
        raise ValueError(f"Pinned .xidata {label} anchor mismatch (found {count}, expected 1)")
    return source.replace(old, new, 1)


def patch_source(source: str, verify_pin: bool = True) -> str:
    source = source.replace("\r\n", "\n").replace("\r", "\n")
    marker_counts = [source.count(marker) for marker in PATCH_MARKERS]
    signature_counts = [source.count(signature) for signature in PATCH_SIGNATURES]
    if any(marker_counts) or any(signature_counts):
        if all(count == 1 for count in marker_counts) and all(count == 1 for count in signature_counts):
            return source
        raise ValueError("Partial, duplicated or conflicting USA .xidata thunk patch")
    if verify_pin and git_blob_sha1(source) != PIN:
        raise ValueError("Pinned XEXRecomp analysis.cpp revision changed; refusing an unreviewed patch")
    source = replace_once(source, SEED_ANCHOR, SEED_ANCHOR + SEED_INSERT,
                          "SeedPointers")
    source = replace_once(source, GAP_ANCHOR, GAP_ANCHOR + GAP_INSERT,
                          "GapFill")
    return source


def patch_sdk(root: Path) -> None:
    path = root / SOURCE
    original = path.read_text(encoding="utf-8")
    updated = patch_source(original)
    if patch_source(updated) != updated:
        raise ValueError("USA .xidata thunk patch is not idempotent")
    if updated != original:
        path.write_text(updated, encoding="utf-8", newline="\n")


def main() -> None:
    if len(sys.argv) != 2:
        raise SystemExit("Usage: patch_sdk_xidata_thunks.py SDK_ROOT")
    patch_sdk(Path(sys.argv[1]))
    print("USA .xidata executable thunks and PPC destinations are included in direct dispatch")


if __name__ == "__main__":
    main()
