#!/usr/bin/env python3
"""Verify USA 6534 EndVertices helper/call sites in the decrypted PE file image.

The authenticated XEX restore output is a PE file image: section bytes remain
at PointerToRawData. This audit maps VAs through section VirtualAddress and
PointerToRawData explicitly. It must never treat an RVA as a file offset.
"""
from __future__ import annotations

import argparse
import hashlib
import json
from pathlib import Path
import struct
import sys

PINNED_SHA256 = "aeb9ff9e6a16f5867b69c0cb626aa8e56d9bd96f820ddd34ab5b25f6faadde29"
EXPECTED_IMAGE_BASE = 0x82000000
EXPECTED_MACHINE = 0x01F2
EXPECTED_PE32_MAGIC = 0x010B
HELPER = 0x8288D8F8
HELPER_WORDS = (0x81633484, 0x91630030, 0x4E800020)
EXPECTED_CALLSITES = {
    0x82676340: {"caller": 0x82676328, "words": 16, "post": 0x82676344, "post_word": 0x39600009},
    0x82676514: {"caller": 0x82676508, "words": 9, "post": 0x82676518, "post_word": 0x38600000},
}
IMAGE_SCN_MEM_EXECUTE = 0x20000000
PE32_DATA_DIRECTORY_OFFSET = 96
IMAGE_DIRECTORY_ENTRY_EXCEPTION = 3


def u16le(data: bytes, off: int) -> int:
    if off < 0 or off > len(data) - 2:
        raise ValueError("truncated PE16 field")
    return struct.unpack_from("<H", data, off)[0]


def u32le(data: bytes, off: int) -> int:
    if off < 0 or off > len(data) - 4:
        raise ValueError("truncated PE32 field")
    return struct.unpack_from("<I", data, off)[0]


def u32be(data: bytes, off: int) -> int:
    if off < 0 or off > len(data) - 4:
        raise ValueError("truncated PPC instruction/PData word")
    return struct.unpack_from(">I", data, off)[0]


def branch_target(va: int, word: int) -> int:
    displacement = word & 0x03FFFFFC
    if displacement & 0x02000000:
        displacement -= 0x04000000
    return (displacement if word & 2 else va + displacement) & 0xFFFFFFFF


def parse_pe_file_image(data: bytes) -> dict:
    if len(data) < 0x40 or data[:2] != b"MZ":
        raise ValueError("input is not a PE file image")
    nt = u32le(data, 0x3C)
    if nt > len(data) or len(data) - nt < 24 or data[nt:nt + 4] != b"PE\0\0":
        raise ValueError("invalid PE signature/offset")

    coff = nt + 4
    machine = u16le(data, coff)
    section_count = u16le(data, coff + 2)
    optional_size = u16le(data, coff + 16)
    optional = coff + 20
    if machine != EXPECTED_MACHINE or u16le(data, optional) != EXPECTED_PE32_MAGIC:
        raise ValueError("unexpected Xbox 360 PE machine or optional-header format")
    if not 1 <= section_count <= 96:
        raise ValueError("invalid PE section count")
    if optional_size < PE32_DATA_DIRECTORY_OFFSET + (IMAGE_DIRECTORY_ENTRY_EXCEPTION + 1) * 8:
        raise ValueError("PE32 optional header has no exception directory")
    if optional > len(data) or optional_size > len(data) - optional:
        raise ValueError("truncated PE optional header")

    image_base = u32le(data, optional + 28)
    size_of_image = u32le(data, optional + 56)
    if image_base != EXPECTED_IMAGE_BASE or not size_of_image:
        raise ValueError("unexpected PE image base/size")
    directories = optional + PE32_DATA_DIRECTORY_OFFSET
    pdata_rva = u32le(data, directories + IMAGE_DIRECTORY_ENTRY_EXCEPTION * 8)
    pdata_size = u32le(data, directories + IMAGE_DIRECTORY_ENTRY_EXCEPTION * 8 + 4)
    if not pdata_rva or not pdata_size or pdata_rva + pdata_size > size_of_image:
        raise ValueError("invalid .pdata exception directory")
    if pdata_size % 8:
        raise ValueError(".pdata exception directory size is not a sequence of 8-byte records")

    section_table = optional + optional_size
    if section_table > len(data) or section_count * 40 > len(data) - section_table:
        raise ValueError("truncated PE section table")

    sections = []
    names = set()
    for index in range(section_count):
        off = section_table + index * 40
        name = data[off:off + 8].split(b"\0", 1)[0].decode("ascii", "strict")
        virtual_size = u32le(data, off + 8)
        rva = u32le(data, off + 12)
        raw_size = u32le(data, off + 16)
        raw_pointer = u32le(data, off + 20)
        characteristics = u32le(data, off + 36)
        virtual_extent = virtual_size or raw_size
        if not name or name in names:
            raise ValueError("empty or duplicate PE section name")
        names.add(name)
        if not rva or not virtual_extent or rva + virtual_extent > size_of_image:
            raise ValueError(f"invalid virtual extent for PE section {name}")
        if raw_size:
            if not raw_pointer or raw_pointer > len(data) or raw_size > len(data) - raw_pointer:
                raise ValueError(f"invalid file extent for PE section {name}")
        elif raw_pointer:
            raise ValueError(f"zero-sized PE section {name} has a raw pointer")
        sections.append({
            "name": name,
            "rva": rva,
            "virtual_size": virtual_extent,
            "raw_size": raw_size,
            "raw_pointer": raw_pointer,
            "file_size": min(virtual_extent, raw_size),
            "characteristics": characteristics,
        })

    ordered = sorted(sections, key=lambda section: section["rva"])
    for previous, current in zip(ordered, ordered[1:]):
        if previous["rva"] + previous["virtual_size"] > current["rva"]:
            raise ValueError("overlapping PE section virtual ranges")

    by_name = {section["name"]: section for section in sections}
    if ".text" not in by_name or ".pdata" not in by_name:
        raise ValueError("required .text/.pdata section is missing")
    if not by_name[".text"]["characteristics"] & IMAGE_SCN_MEM_EXECUTE:
        raise ValueError(".text is not marked executable")
    if not by_name[".pdata"]["file_size"]:
        raise ValueError(".pdata has no file-backed bytes")

    pdata_end = pdata_rva + pdata_size
    pdata_section = by_name[".pdata"]
    pdata_section_end = pdata_section["rva"] + pdata_section["file_size"]
    if pdata_rva < pdata_section["rva"] or pdata_end > pdata_section_end:
        raise ValueError("exception directory is not file-backed by the .pdata section")

    return {
        "machine": machine,
        "image_base": image_base,
        "size_of_image": size_of_image,
        "pdata_rva": pdata_rva,
        "pdata_size": pdata_size,
        "sections": sections,
    }


def file_offset_for_rva(pe: dict, rva: int, size: int) -> int:
    if size < 0:
        raise ValueError("negative PE read size")
    matches = [
        section for section in pe["sections"]
        if section["rva"] <= rva and
        rva - section["rva"] <= section["file_size"] and
        size <= section["file_size"] - (rva - section["rva"])
    ]
    if len(matches) != 1:
        raise ValueError(f"RVA range is not uniquely file-backed: 0x{rva:X}+0x{size:X}")
    section = matches[0]
    return section["raw_pointer"] + (rva - section["rva"])


def read_va(data: bytes, pe: dict, va: int, size: int) -> bytes:
    rva = va - pe["image_base"]
    if rva < 0 or rva > pe["size_of_image"] or size > pe["size_of_image"] - rva:
        raise ValueError(f"VA outside PE SizeOfImage: 0x{va:08X}+0x{size:X}")
    off = file_offset_for_rva(pe, rva, size)
    return data[off:off + size]


def function_entries(data: bytes, pe: dict) -> dict[int, int]:
    """Read BE USA .pdata entries from the file-backed exception directory."""
    offset = file_offset_for_rva(pe, pe["pdata_rva"], pe["pdata_size"])
    entries: dict[int, int] = {}
    for pos in range(offset, offset + pe["pdata_size"], 8):
        begin = u32be(data, pos)
        packed = u32be(data, pos + 4)
        words = (packed >> 8) & 0x3FFFFF
        if not words:
            continue
        if begin in entries:
            raise ValueError(f"duplicate .pdata function entry at 0x{begin:08X}")
        entries[begin] = words
    return entries


def owner_for_pc(entries: dict[int, int], address: int):
    candidates = [
        (begin, words) for begin, words in entries.items()
        if begin <= address < begin + words * 4
    ]
    if len(candidates) > 1:
        raise ValueError(f"overlapping .pdata owners at 0x{address:08X}")
    return candidates[0] if candidates else None


def executable_sections(pe: dict):
    return [
        section for section in pe["sections"]
        if section["characteristics"] & IMAGE_SCN_MEM_EXECUTE
        and section["file_size"] >= 4
    ]


def discover_helper(data: bytes, pe: dict) -> list[int]:
    """Find the exact 3-instruction EndVertices leaf in executable file bytes."""
    signature = b"".join(struct.pack(">I", word) for word in HELPER_WORDS)
    matches = []
    for section in executable_sections(pe):
        raw = section["raw_pointer"]
        size = section["file_size"]
        for relative in range(0, size - len(signature) + 1, 4):
            if data[raw + relative:raw + relative + len(signature)] == signature:
                matches.append(pe["image_base"] + section["rva"] + relative)
    return matches


def direct_callers(data: bytes, pe: dict, target: int) -> list[int]:
    """Scan file-backed executable sections for direct relative PPC I-form BLs."""
    callers = []
    for section in executable_sections(pe):
        raw = section["raw_pointer"]
        start = pe["image_base"] + section["rva"]
        for relative in range(0, section["file_size"] - 3, 4):
            word = u32be(data, raw + relative)
            if (word >> 26) != 18 or not (word & 1) or (word & 2):
                continue
            pc = start + relative
            if branch_target(pc, word) == target:
                callers.append(pc)
    return sorted(callers)


def verify_image(
    data: bytes,
    expected_sha256: str | None = PINNED_SHA256,
    expected_callsites: dict[int, dict] | None = None,
) -> dict:
    """Report EndVertices-like leaves without inventing a unique guest API identity.

    Production mode discovers every executable-section match and its direct BL
    callers. A single byte signature is not, by itself, proof of an XDK API.
    Strict PASS is reserved for fixtures/known maps supplied explicitly through
    expected_callsites.
    """
    actual_sha = hashlib.sha256(data).hexdigest()
    if expected_sha256 is not None and actual_sha != expected_sha256:
        raise ValueError(f"restored USA PE SHA-256 mismatch: {actual_sha}")

    pe = parse_pe_file_image(data)
    entries = function_entries(data, pe)
    candidates = discover_helper(data, pe)
    candidate_reports = []
    all_call_sites = []

    for helper in candidates:
        helper_words = tuple(
            u32be(read_va(data, pe, helper + index * 4, 4), 0)
            for index in range(len(HELPER_WORDS))
        )
        helper_owner = owner_for_pc(entries, helper)
        callers = direct_callers(data, pe, helper)
        call_sites = []
        for call in callers:
            caller_owner = owner_for_pc(entries, call)
            post_word = u32be(read_va(data, pe, call + 4, 4), 0)
            row = {
                "bl": f"0x{call:08X}",
                "instruction_word": f"0x{u32be(read_va(data, pe, call, 4), 0):08X}",
                "target": f"0x{helper:08X}",
                "caller": None if caller_owner is None else f"0x{caller_owner[0]:08X}",
                "caller_words": None if caller_owner is None else caller_owner[1],
                "caller_end": None if caller_owner is None else
                    f"0x{caller_owner[0] + caller_owner[1] * 4:08X}",
                "hook_before_instruction": f"0x{call + 4:08X}",
                "post_instruction": f"0x{post_word:08X}",
            }
            call_sites.append(row)
            all_call_sites.append(row.copy())

        candidate_reports.append({
            "va": f"0x{helper:08X}",
            "words": [f"0x{x:08X}" for x in helper_words],
            "pdata_owner": None if helper_owner is None else {
                "start": f"0x{helper_owner[0]:08X}",
                "end": f"0x{helper_owner[0] + helper_owner[1] * 4:08X}",
                "words": helper_owner[1],
            },
            "direct_bl_callers": len(callers),
            "call_sites": call_sites,
        })

    if expected_callsites is not None:
        if len(candidates) != 1:
            raise ValueError(
                "strict EndVertices fixture expected one helper signature; "
                f"found {[f'0x{x:08X}' for x in candidates]}"
            )
        helper = candidates[0]
        helper_owner = owner_for_pc(entries, helper)
        if helper_owner is not None:
            raise ValueError("strict EndVertices helper unexpectedly has a .pdata owner")
        actual_calls = sorted(call["bl"] for call in all_call_sites)
        expected_calls = [f"0x{x:08X}" for x in sorted(expected_callsites)]
        if actual_calls != expected_calls:
            raise ValueError(
                f"direct-BL call-site mismatch: actual={actual_calls}, expected={expected_calls}"
            )
        for call in all_call_sites:
            pc = int(call["bl"], 16)
            expected = expected_callsites[pc]
            if call["caller"] != f"0x{expected['caller']:08X}" or call["caller_words"] != expected["words"]:
                raise ValueError(f"caller .pdata mismatch at 0x{pc:08X}")
            if call["hook_before_instruction"] != f"0x{expected['post']:08X}" or call["post_instruction"] != f"0x{expected['post_word']:08X}":
                raise ValueError(f"post-call instruction mismatch at 0x{pc + 4:08X}")
        status = "PASS"
    elif not candidates:
        status = "UNMAPPED"
    elif len(candidates) != 1:
        status = "INCONCLUSIVE"
    elif not all_call_sites:
        status = "INCONCLUSIVE"
    else:
        # This only certifies a unique byte pattern and a call graph candidate;
        # it does not prove the method's ABI or ownership.
        status = "CANDIDATE"

    executable = [
        {
            "name": section["name"],
            "rva": f"0x{section['rva']:X}",
            "virtual_size": f"0x{section['virtual_size']:X}",
            "raw_pointer": f"0x{section['raw_pointer']:X}",
            "file_size": f"0x{section['file_size']:X}",
        }
        for section in executable_sections(pe)
    ]
    helper = candidate_reports[0] if len(candidate_reports) == 1 else None
    return {
        "status": status,
        "source_layout": "decrypted_pe_file_image_pointer_to_raw_data",
        "input_sha256": actual_sha,
        "image_base": f"0x{pe['image_base']:08X}",
        "image_size": f"0x{pe['size_of_image']:X}",
        "machine": f"0x{pe['machine']:04X}",
        "pdata_rva": f"0x{pe['pdata_rva']:X}",
        "pdata_size": f"0x{pe['pdata_size']:X}",
        "executable_sections": executable,
        "signature_words": [f"0x{x:08X}" for x in HELPER_WORDS],
        "candidate_count": len(candidate_reports),
        "candidates": candidate_reports,
        "helper": helper,
        "call_sites": all_call_sites,
        "identity_proven": status == "PASS",
    }

def verify(path: Path) -> dict:
    return verify_image(path.read_bytes())


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("usa_pe", type=Path, help="SHA-pinned decrypted USA PE file image")
    parser.add_argument("--json", type=Path, help="write machine-readable report")
    args = parser.parse_args()
    try:
        report = verify(args.usa_pe)
    except (OSError, ValueError, struct.error) as error:
        print(f"EndVertices call-site audit failed: {error}", file=sys.stderr)
        return 1
    rendered = json.dumps(report, indent=2) + "\n"
    print(rendered, end="")
    if args.json:
        args.json.write_text(rendered, encoding="utf-8")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
