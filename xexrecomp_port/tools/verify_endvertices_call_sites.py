#!/usr/bin/env python3
"""Verify USA 6534 EndVertices helper and post-call capture sites from mapped.bin."""
from __future__ import annotations

import argparse
import hashlib
import json
from pathlib import Path
import struct
import sys

PINNED_SHA256 = "aeb9ff9e6a16f5867b69c0cb626aa8e56d9bd96f820ddd34ab5b25f6faadde29"
EXPECTED_IMAGE_BASE = 0x82000000
HELPER = 0x8288D8F8
HELPER_WORDS = (0x81633484, 0x91630030, 0x4E800020)
EXPECTED_CALLSITES = {
    0x82676340: {"caller": 0x82676328, "words": 16, "post": 0x82676344, "post_word": 0x39600009},
    0x82676514: {"caller": 0x82676508, "words": 9, "post": 0x82676518, "post_word": 0x38600000},
}
IMAGE_FILE_EXECUTE = 0x20000000


def u16le(data: bytes, off: int) -> int:
    return struct.unpack_from("<H", data, off)[0]


def u32le(data: bytes, off: int) -> int:
    return struct.unpack_from("<I", data, off)[0]


def u32be(data: bytes, off: int) -> int:
    return struct.unpack_from(">I", data, off)[0]


def branch_target(va: int, word: int) -> int:
    displacement = word & 0x03FFFFFC
    if displacement & 0x02000000:
        displacement -= 0x04000000
    return (displacement if word & 2 else va + displacement) & 0xFFFFFFFF


def verify(path: Path) -> dict:
    data = path.read_bytes()
    actual_sha = hashlib.sha256(data).hexdigest()
    if actual_sha != PINNED_SHA256:
        raise ValueError(f"mapped.bin SHA-256 mismatch: {actual_sha}")
    if len(data) < 0x100 or data[:2] != b"MZ":
        raise ValueError("mapped image is not a PE image")

    nt = u32le(data, 0x3C)
    if nt + 24 > len(data) or data[nt:nt + 4] != b"PE\\0\\0":
        raise ValueError("invalid PE signature")
    machine = u16le(data, nt + 4)
    section_count = u16le(data, nt + 6)
    optional_size = u16le(data, nt + 20)
    optional = nt + 24
    if machine != 0x01F2 or u16le(data, optional) != 0x010B:
        raise ValueError("unexpected Xbox 360 PE machine or optional-header format")
    image_base = u32le(data, optional + 28)
    size_of_image = u32le(data, optional + 56)
    directories = optional + 96
    if image_base != EXPECTED_IMAGE_BASE:
        raise ValueError(f"image base mismatch: {image_base:#x}")
    pdata_rva = u32le(data, directories + 3 * 8)
    pdata_size = u32le(data, directories + 3 * 8 + 4)
    if not pdata_rva or not pdata_size or pdata_rva + pdata_size > size_of_image:
        raise ValueError("invalid .pdata exception directory")

    section_table = optional + optional_size
    executable_sections = []
    for i in range(section_count):
        off = section_table + i * 40
        name = data[off:off + 8].split(b"\\0", 1)[0].decode("ascii", "replace")
        virtual_size = u32le(data, off + 8)
        rva = u32le(data, off + 12)
        flags = u32le(data, off + 36)
        if flags & IMAGE_FILE_EXECUTE:
            if rva + virtual_size > size_of_image:
                raise ValueError(f"executable section {name} exceeds image")
            executable_sections.append({"name": name, "rva": rva, "size": virtual_size})

    pdata_entries: dict[int, int] = {}
    for off in range(pdata_rva, pdata_rva + pdata_size - 7, 8):
        begin = u32be(data, off)
        packed = u32be(data, off + 4)
        words = (packed >> 8) & 0x3FFFFF
        if words:
            pdata_entries[begin] = words

    helper_offset = HELPER - image_base
    helper_words = tuple(u32be(data, helper_offset + i * 4) for i in range(3))
    if helper_words != HELPER_WORDS:
        raise ValueError(f"EndVertices helper bytes mismatch: {helper_words!r}")
    if HELPER in pdata_entries:
        raise ValueError(f"EndVertices helper unexpectedly has a .pdata entry ({pdata_entries[HELPER]} words)")

    found_calls: list[int] = []
    for section in executable_sections:
        start = section["rva"]
        end = start + section["size"]
        for rva in range(start, end - 3, 4):
            word = u32be(data, rva)
            if (word >> 26) == 18 and (word & 1):
                va = image_base + rva
                if branch_target(va, word) == HELPER:
                    found_calls.append(va)

    actual_calls = sorted(found_calls)
    expected_calls = sorted(EXPECTED_CALLSITES)
    if actual_calls != expected_calls:
        raise ValueError(f"EndVertices call-site mismatch: {[hex(x) for x in actual_calls]}")

    call_sites = []
    for call in actual_calls:
        expected = EXPECTED_CALLSITES[call]
        if pdata_entries.get(expected["caller"]) != expected["words"]:
            raise ValueError(f"caller .pdata length mismatch at {expected['caller']:#x}")
        if not (expected["caller"] <= call < expected["caller"] + expected["words"] * 4):
            raise ValueError(f"call {call:#x} does not lie in its expected .pdata caller")
        post_word = u32be(data, expected["post"] - image_base)
        if post_word != expected["post_word"]:
            raise ValueError(f"post-call instruction mismatch at {expected['post']:#x}: {post_word:#x}")
        call_sites.append({
            "bl": f"0x{call:08X}",
            "target": f"0x{HELPER:08X}",
            "caller": f"0x{expected['caller']:08X}",
            "caller_words": expected["words"],
            "hook_before_instruction": f"0x{expected['post']:08X}",
            "post_instruction": f"0x{post_word:08X}",
        })

    return {
        "status": "PASS",
        "input_sha256": actual_sha,
        "image_base": f"0x{image_base:08X}",
        "image_size": f"0x{size_of_image:X}",
        "machine": f"0x{machine:04X}",
        "pdata_rva": f"0x{pdata_rva:X}",
        "pdata_size": f"0x{pdata_size:X}",
        "executable_sections": executable_sections,
        "helper": {
            "va": f"0x{HELPER:08X}",
            "words": [f"0x{x:08X}" for x in helper_words],
            "pdata_entry": False,
        },
        "call_sites": call_sites,
    }


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("mapped", type=Path, help="SHA-pinned USA 6534 mapped PE image")
    parser.add_argument("--json", type=Path, help="write machine-readable report")
    args = parser.parse_args()
    try:
        report = verify(args.mapped)
    except (OSError, ValueError, struct.error) as error:
        print(f"EndVertices call-site audit failed: {error}", file=sys.stderr)
        return 1
    rendered = json.dumps(report, indent=2) + "\\n"
    print(rendered, end="")
    if args.json:
        args.json.write_text(rendered, encoding="utf-8")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
