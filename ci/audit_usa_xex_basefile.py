#!/usr/bin/env python3
"""Authenticate USA XEX base-relative guest addresses, import records and Havok windows.

The Basic-compressed XEX payload is an XEX basefile. Runtime guest VAs are
resolved as basefile[VA - LoadAddress/ImageBase]. PE PointerToRawData is
recorded for comparison only and is never used for guest instruction reads.
"""
from __future__ import annotations

import argparse
import collections
import hashlib
import json
from pathlib import Path
import struct
import sys

XEX_SHA256 = "346a73690303f6633bfdaf9850e78793fe07cdbfb8f849b89fbee320630b11f0"
BASEFILE_SHA256 = "aeb9ff9e6a16f5867b69c0cb626aa8e56d9bd96f820ddd34ab5b25f6faadde29"
IMAGE_BASE = 0x82000000
BASEFILE_SIZE = 21_594_112
XEX_LOAD_SIZE = 0x014A0000
MACHINE = 0x01F2
EXPECTED_IMPORTS = 637
EXPECTED_LIBRARIES = {"xam.xex": 294, "xboxkrnl.exe": 343}
EXPECTED_PDATA = 31_053

WINDOWS = (
    ("worker_dispatcher", 0x82530990, 0x2A0, "b89660da490b4515d3d11e0b5ad017d2387a1e4dbaf895e51591d75faade19cd", 0x82530990, 0x82530C30),
    ("worker_dispatch_table", 0x82530A4C, 15 * 4, "de3d1aeee712e134fa6466c1317a8c879ed8730aaa932dcd7d8820a212719609", 0x82530990, 0x82530C30),
    ("finish_job_dispatcher", 0x8253DF88, 0x728, "da09c5f2933feac62b0047211aca3888b809ec00df65890b8ba2b89639d0811b", 0x8253DF88, 0x8253E6B0),
    ("finish_job_dispatch_table", 0x8253DFDC, 13 * 4, "f0130998b99374afb7a9be1da3b5356de917c60078803f278eeeae1dfd1ccc7a", 0x8253DF88, 0x8253E6B0),
    ("queue_push_front", 0x8253EEE0, 0xB4, "1e7c6ecd5aa3727bde7d43039f0538b20d05c046b435b66e923103d3c4d3f4f6", 0x8253EEE0, 0x8253EF94),
    ("queue_push_back", 0x828E8128, 0xB8, "8b8246b7bc345f05258041ba32e77bc320733a260a76731cb49ec26e396f0647", 0x828E8128, 0x828E81E0),
    ("tt_get_next_job", 0x828E77E0, 0x3A0, "11fcab4ba82192a5ae9ce33157d156124513ebed74eba77f7621756f6d9984c4", 0x828E77E0, 0x828E7B80),
)
EXPECTED_CALLERS = {
    0x82530990: [0x82530CD8],
    0x828E77E0: [
        0x82539844, 0x82539FFC, 0x8253A79C, 0x8253A900, 0x8253AA10,
        0x8253AB28, 0x8253AC54, 0x8253AD30, 0x8253AE00, 0x8253AFB4,
        0x8253B3A8, 0x8253B5A4, 0x8253B688, 0x8253D1C4,
    ],
    0x8253EEE0: [
        0x8253DF74, 0x8253E204, 0x828E778C, 0x828E78AC,
        0x828E7A44, 0x828E7C3C, 0x828E7DC4, 0x828E8384,
    ],
    0x828E8128: [0x828E7794, 0x828E78B4, 0x828E7C44],
}

class AuditError(ValueError):
    pass


def decode_import_source_word(source_word: int) -> tuple[int, int]:
    # Match DecodeBuiltinGuestImage: the top byte selects function/variable,
    # the low 16 bits carry the ordinal, and the middle byte is retained data.
    kind = source_word >> 24
    ordinal = source_word & 0xFFFF
    if kind not in (0, 1):
        raise AuditError(f"invalid XEX import descriptor type: 0x{source_word:08X}")
    return kind, ordinal


def sha256(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def be32(data: bytes, offset: int) -> int:
    if offset < 0 or offset + 4 > len(data):
        raise AuditError(f"32-bit read outside input at 0x{offset:X}")
    return struct.unpack_from(">I", data, offset)[0]


def pe_sections(basefile: bytes) -> tuple[int, int, dict[str, dict[str, int]]]:
    if len(basefile) < 0x40 or basefile[:2] != b"MZ":
        raise AuditError("XEX basefile is missing an MZ header")
    nt = struct.unpack_from("<I", basefile, 0x3C)[0]
    if nt + 24 > len(basefile) or basefile[nt:nt + 4] != b"PE\0\0":
        raise AuditError("XEX basefile PE signature is invalid")
    machine, count = struct.unpack_from("<HH", basefile, nt + 4)
    optional_size = struct.unpack_from("<H", basefile, nt + 20)[0]
    optional = nt + 24
    if machine != MACHINE or struct.unpack_from("<H", basefile, optional)[0] != 0x010B:
        raise AuditError("USA basefile is not PPC32BE PE32")
    image_base = struct.unpack_from("<I", basefile, optional + 28)[0]
    size_of_image = struct.unpack_from("<I", basefile, optional + 56)[0]
    if image_base != IMAGE_BASE or size_of_image != 0x0140E200:
        raise AuditError("USA basefile ImageBase/SizeOfImage mismatch")
    section_table = optional + optional_size
    if count < 1 or section_table + count * 40 > len(basefile):
        raise AuditError("USA PE section table is out of bounds")
    sections: dict[str, dict[str, int]] = {}
    ranges: list[tuple[int, int, str]] = []
    for i in range(count):
        at = section_table + i * 40
        name = basefile[at:at + 8].split(b"\0", 1)[0].decode("ascii")
        vs, rva, raw_size, raw_pointer = struct.unpack_from("<IIII", basefile, at + 8)
        if name in sections:
            raise AuditError(f"duplicate PE section {name}")
        extent = vs or raw_size
        if rva > size_of_image or extent > size_of_image - rva:
            raise AuditError(f"section {name} exceeds SizeOfImage")
        if raw_pointer > len(basefile) or raw_size > len(basefile) - raw_pointer:
            raise AuditError(f"section {name} raw metadata exceeds decompressed basefile")
        sections[name] = {
            "virtual_size": vs, "rva": rva, "raw_size": raw_size,
            "raw_pointer": raw_pointer,
        }
        if extent:
            ranges.append((rva, rva + extent, name))
    ranges.sort()
    for a, b in zip(ranges, ranges[1:]):
        if b[0] < a[1]:
            raise AuditError(f"overlapping PE virtual sections {a[2]} and {b[2]}")
    return image_base, size_of_image, sections


def guest_offset(va: int, base: int, size: int, image_size: int) -> int:
    if va < base:
        raise AuditError(f"guest VA below image base: 0x{va:08X}")
    offset = va - base
    if offset + size > image_size or offset + size > BASEFILE_SIZE:
        raise AuditError(f"guest VA outside authenticated XEX basefile: 0x{va:08X}")
    return offset


def section_for_rva(sections: dict[str, dict[str, int]], rva: int, size: int) -> tuple[str, dict]:
    matches = []
    for name, sec in sections.items():
        extent = sec["virtual_size"] or sec["raw_size"]
        if sec["rva"] <= rva and rva + size <= sec["rva"] + extent:
            matches.append((name, sec))
    if len(matches) != 1:
        raise AuditError(f"RVA 0x{rva:X}+0x{size:X} has no unique PE section")
    return matches[0]


def xex_imports(xex: bytes, basefile: bytes, base: int, image_size: int,
                sections: dict[str, dict[str, int]]) -> tuple[dict, list[dict]]:
    opt_count = be32(xex, 20)
    if opt_count > (len(xex) - 24) // 8:
        raise AuditError("XEX optional-header count exceeds file")
    options = {
        struct.unpack_from(">I", xex, 24 + i * 8)[0]:
        struct.unpack_from(">I", xex, 28 + i * 8)[0]
        for i in range(opt_count)
    }
    import_at = options.get(0x103FF)
    if import_at is None or import_at + 12 > len(xex):
        raise AuditError("XEX import-libraries optional header is missing")
    names_size = be32(xex, import_at + 4)
    lib_count = be32(xex, import_at + 8)
    name_bytes = xex[import_at + 12:import_at + 12 + names_size]
    if len(name_bytes) != names_size:
        raise AuditError("XEX import library names block is truncated")
    names: list[str] = []
    cursor = 0
    while cursor < len(name_bytes):
        end = name_bytes.find(b"\0", cursor)
        if end < 0:
            raise AuditError("unterminated XEX import library name")
        names.append(name_bytes[cursor:end].decode("ascii"))
        cursor = (end + 4) & ~3
    pos = import_at + 12 + names_size
    records: list[dict] = []
    libraries: dict[str, int] = {}
    raw_mismatches = 0
    types = collections.Counter()
    for _ in range(lib_count):
        if pos + 0x28 > len(xex):
            raise AuditError("XEX import library record is truncated")
        lib_size = be32(xex, pos)
        name_index = struct.unpack_from(">H", xex, pos + 0x24)[0] & 0xFF
        count = struct.unpack_from(">H", xex, pos + 0x26)[0]
        if lib_size < 0x28 or pos + lib_size > len(xex):
            raise AuditError("XEX import library extent is invalid")
        if name_index >= len(names):
            raise AuditError("XEX import library name index is invalid")
        name = names[name_index]
        if name in libraries:
            raise AuditError(f"duplicate XEX import library {name}")
        libraries[name] = count
        if 0x28 + count * 4 > lib_size:
            raise AuditError(f"XEX import records exceed {name} library extent")
        for i in range(count):
            record_va = be32(xex, pos + 0x28 + i * 4)
            offset = guest_offset(record_va, base, 4, image_size)
            source_word = be32(basefile, offset)
            try:
                kind, ordinal = decode_import_source_word(source_word)
            except AuditError as error:
                raise AuditError(
                    f"invalid basefile import descriptor at 0x{record_va:08X}: 0x{source_word:08X}"
                ) from error
            types[kind] += 1
            section_name, section = section_for_rva(sections, record_va - base, 4)
            delta = record_va - base - section["rva"]
            raw_word = None
            if delta + 4 <= section["raw_size"]:
                raw_offset = section["raw_pointer"] + delta
                raw_word = be32(basefile, raw_offset)
            else:
                raw_offset = None
            raw_mismatch = raw_word != source_word
            raw_mismatches += int(raw_mismatch)
            records.append({
                "library": name, "record_va": f"0x{record_va:08X}",
                "basefile_offset": f"0x{offset:X}", "source_word": f"0x{source_word:08X}",
                "kind": kind, "ordinal": ordinal, "section": section_name,
                "pe_raw_offset": None if raw_offset is None else f"0x{raw_offset:X}",
                "pe_raw_word": None if raw_word is None else f"0x{raw_word:08X}",
                "pe_raw_mismatch": raw_mismatch,
            })
        pos += lib_size
    if sum(libraries.values()) != EXPECTED_IMPORTS:
        raise AuditError(f"USA XEX import count changed: {sum(libraries.values())}")
    if libraries != EXPECTED_LIBRARIES:
        raise AuditError(f"USA XEX import-library census changed: {libraries}")
    if types != {0: 325, 1: 312}:
        raise AuditError(f"USA XEX import descriptor types changed: {dict(types)}")
    if raw_mismatches != EXPECTED_IMPORTS:
        raise AuditError(f"PE raw-pointer interpretation mismatch census changed: {raw_mismatches}")
    return {
        "libraries": libraries, "record_count": len(records),
        "descriptor_types": {str(k): v for k, v in types.items()},
        "base_relative_descriptors_valid": True,
        "pe_raw_pointer_mismatches": raw_mismatches,
    }, records


def pdata_table(basefile: bytes, base: int, sections: dict[str, dict[str, int]]) -> tuple[list[tuple[int,int]], dict]:
    sec = sections.get(".pdata")
    if sec is None:
        raise AuditError("USA .pdata section is missing")
    extent = sec["virtual_size"] or sec["raw_size"]
    offset = guest_offset(base + sec["rva"], base, extent, BASEFILE_SIZE)
    raw = basefile[offset:offset + extent]
    rows = []
    used = 0
    terminator = False
    for at in range(0, len(raw), 8):
        start, packed = struct.unpack_from(">II", raw, at)
        if start == 0 and packed == 0:
            if any(raw[at:]):
                raise AuditError("non-zero bytes after PData terminator")
            used = at
            terminator = True
            break
        words = (packed >> 8) & 0x003FFFFF
        prolog = packed & 0xFF
        end = start + words * 4
        if not start or not words or prolog > words or start & 3 or end > 0x100000000:
            raise AuditError(f"invalid PData record at basefile offset 0x{offset+at:X}")
        rows.append((start, end))
        used = at + 8
    if len(rows) != EXPECTED_PDATA:
        raise AuditError(f"USA PData function count changed: {len(rows)}")
    rows.sort()
    for first, second in zip(rows, rows[1:]):
        if second[0] < first[1]:
            raise AuditError("overlapping PData function ranges")
    return rows, {
        "basefile_offset": f"0x{offset:X}", "virtual_size": extent,
        "record_count": len(rows), "record_bytes": used,
        "terminator_present": terminator, "basefile_sha256": sha256(raw),
        "records_sha256": sha256(raw[:used]),
    }


def ppc_i_branch_target(pc: int, word: int) -> tuple[int, bool, bool] | None:
    if word >> 26 != 18:
        return None
    displacement = word & 0x03FFFFFC
    if displacement & 0x02000000:
        displacement -= 0x04000000
    target = displacement if word & 2 else pc + displacement
    return target & 0xFFFFFFFF, bool(word & 1), bool(word & 2)


def pdata_owner(pdata: list[tuple[int,int]], va: int) -> tuple[int,int] | None:
    return next(((start, end) for start, end in pdata if start <= va < end), None)


def byte_windows(basefile: bytes, base: int, pdata: list[tuple[int,int]]) -> list[dict]:
    result = []
    for label, va, size, expected_sha, expected_owner_start, expected_owner_end in WINDOWS:
        offset = guest_offset(va, base, size, len(basefile))
        blob = basefile[offset:offset + size]
        actual = sha256(blob)
        owner = pdata_owner(pdata, va)
        if actual != expected_sha:
            raise AuditError(f"USA window SHA mismatch for {label}: {actual}")
        if owner != (expected_owner_start, expected_owner_end):
            raise AuditError(f"USA PData owner mismatch for {label}: {owner}")
        result.append({
            "label": label, "va": f"0x{va:08X}", "basefile_offset": f"0x{offset:X}",
            "bytes": size, "sha256": actual,
            "pdata_owner": [f"0x{owner[0]:08X}", f"0x{owner[1]:08X}"],
        })
    return result


def direct_bl_callers(basefile: bytes, base: int,
                      text: dict[str, int], targets: tuple[int, ...]) -> dict[str, list[str]]:
    start = base + text["rva"]
    extent = text["virtual_size"] or text["raw_size"]
    offset = guest_offset(start, base, extent, len(basefile))
    code = basefile[offset:offset + extent]
    result = {f"0x{target:08X}": [] for target in targets}
    for rel in range(0, len(code) - 3, 4):
        pc = start + rel
        word = be32(code, rel)
        decoded = ppc_i_branch_target(pc, word)
        if decoded is None:
            continue
        target, link, absolute = decoded
        if link and not absolute and target in targets:
            result[f"0x{target:08X}"].append(f"0x{pc:08X}")
    for target, expected in EXPECTED_CALLERS.items():
        if result.get(f"0x{target:08X}") != [f"0x{x:08X}" for x in expected]:
            raise AuditError(f"USA direct BL caller census changed for 0x{target:08X}: {result.get(f'0x{target:08X}')}")
    return result


def audit(xex_path: Path, basefile_path: Path) -> dict:
    xex = xex_path.read_bytes()
    basefile = basefile_path.read_bytes()
    if sha256(xex) != XEX_SHA256:
        raise AuditError("authenticated USA XEX SHA-256 mismatch")
    if sha256(basefile) != BASEFILE_SHA256 or len(basefile) != BASEFILE_SIZE:
        raise AuditError("authenticated USA decompressed XEX basefile identity mismatch")
    if xex[:4] != b"XEX2":
        raise AuditError("input is not an XEX2 image")
    security = be32(xex, 16)
    option_count = be32(xex, 20)
    if option_count > (len(xex) - 24) // 8 or security + 0x114 > len(xex):
        raise AuditError("XEX header/security bounds invalid")
    image_size = be32(xex, security + 4)
    load_address = be32(xex, security + 0x110)
    base, size_of_image, sections = pe_sections(basefile)
    if load_address != base or base != IMAGE_BASE or image_size != XEX_LOAD_SIZE:
        raise AuditError("XEX LoadAddress/ImageSize do not match pinned USA basefile")
    imports, import_records = xex_imports(xex, basefile, base, size_of_image, sections)
    pdata_rows, pdata = pdata_table(basefile, base, sections)
    windows = byte_windows(basefile, base, pdata_rows)
    text = sections[".text"]
    callers = direct_bl_callers(basefile, base, text, tuple(EXPECTED_CALLERS))
    return {
        "status": "VERIFIED_XEX_BASEFILE_GUEST_ADDRESSING",
        "address_model_admission": True,
        "production_admission": False,
        "address_model": {
            "authority": "CP401",
            "guest_addressing": "decompressed_xex_basefile[guest_VA - LoadAddress]",
            "pe_pointer_to_raw_data_role": "section metadata only; not applied as a second runtime byte mapping",
        },
        "source": {
            "usa_xex_sha256": sha256(xex), "basefile_sha256": sha256(basefile),
            "basefile_size": len(basefile), "image_base": f"0x{base:08X}",
            "load_address": f"0x{load_address:08X}", "xex_image_size": f"0x{image_size:X}",
            "pe_size_of_image": f"0x{size_of_image:X}",
        },
        "imports": imports, "pdata": pdata, "windows": windows,
        "direct_bl_callers": callers,
        "implementation_boundary": {
            "native_havok_worker_integrated": False,
            "native_finish_job_integrated": False,
            "world_solver_integrated": False,
            "all_task_bodies_and_transitive_helpers_decompiled": False,
            "candidate_function_semantics_admitted": False,
        },
    }


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--xex", type=Path, required=True)
    parser.add_argument("--basefile", type=Path, required=True)
    parser.add_argument("--json-out", type=Path)
    args = parser.parse_args(argv)
    try:
        result = audit(args.xex, args.basefile)
        output = json.dumps(result, indent=2, sort_keys=True) + "\n"
        if args.json_out:
            args.json_out.parent.mkdir(parents=True, exist_ok=True)
            args.json_out.write_text(output, encoding="utf-8")
        print(output, end="")
        return 0
    except (AuditError, OSError, struct.error, UnicodeError) as error:
        print(f"[HULK/XEX-BASEFILE] FAIL: {error}", file=sys.stderr)
        return 2


if __name__ == "__main__":
    raise SystemExit(main())
