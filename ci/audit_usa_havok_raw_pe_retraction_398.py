#!/usr/bin/env python3
"""Reproduce CP398 wrong-RVA versus correct PE section reads for USA Havok leads."""
from __future__ import annotations
import argparse
import hashlib
import json
import struct
from pathlib import Path

PE_SHA = "aeb9ff9e6a16f5867b69c0cb626aa8e56d9bd96f820ddd34ab5b25f6faadde29"
PE_SIZE = 21_594_112
LOADED_SHA = "26a3e4fdf913e09c0b58b847b9104e6a3a3bf769ab7d7374d1812b4924952e05"
BASE = 0x82000000
SIZE_OF_IMAGE = 0x0140E200
TEXT_GEOMETRY = (0x1B2000, 0xBAF523, 0x1A6600, 0xBAF600)
PDATA_GEOMETRY = (0x0C1800, 0x042C38, 0x0C1800, 0x042E00)

WINDOWS = [
    ("CP335", "worker loop", 0x82530990, 0x2A0, "b89660da490b4515d3d11e0b5ad017d2387a1e4dbaf895e51591d75faade19cd"),
    ("CP335", "15-entry worker switch table", 0x82530A4C, 60, "de3d1aeee712e134fa6466c1317a8c879ed8730aaa932dcd7d8820a212719609"),
    ("CP340", "common completion helper", 0x828E77E0, 0x3A0, "11fcab4ba82192a5ae9ce33157d156124513ebed74eba77f7621756f6d9984c4"),
    ("CP341/342/343/356-359", "FinishJobFunc / tag switch", 0x8253DF88, 0x728, "da09c5f2933feac62b0047211aca3888b809ec00df65890b8ba2b89639d0811b"),
    ("CP342/343/356-359", "FinishJobFunc switch table", 0x8253DFDC, 52, "f0130998b99374afb7a9be1da3b5356de917c60078803f278eeeae1dfd1ccc7a"),
    ("CP341/343/348/350", "push-front queue helper", 0x8253EEE0, 0xB4, "1e7c6ecd5aa3727bde7d43039f0538b20d05c046b435b66e923103d3c4d3f4f6"),
    ("CP341/343/348/350", "push-back queue helper", 0x828E8128, 0xB8, "8b8246b7bc345f05258041ba32e77bc320733a260a76731cb49ec26e396f0647"),
]

def sha(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()

def parse_pe(data: bytes) -> dict:
    if len(data) != PE_SIZE or sha(data) != PE_SHA:
        raise ValueError("USA PE file-image identity mismatch")
    if data[:2] != b"MZ":
        raise ValueError("missing MZ signature")
    nt = struct.unpack_from("<I", data, 0x3C)[0]
    if data[nt:nt+4] != b"PE\0\0":
        raise ValueError("missing PE signature")
    coff = nt + 4
    machine, count = struct.unpack_from("<HH", data, coff)
    opt_size = struct.unpack_from("<H", data, coff + 16)[0]
    opt = coff + 20
    if machine != 0x01F2 or struct.unpack_from("<H", data, opt)[0] != 0x10B:
        raise ValueError("not the pinned PPC32BE PE32 image")
    image_base = struct.unpack_from("<I", data, opt + 28)[0]
    size_image, size_headers = struct.unpack_from("<II", data, opt + 56)
    if image_base != BASE or size_image != SIZE_OF_IMAGE:
        raise ValueError("unexpected ImageBase/SizeOfImage")
    sections = {}
    st = opt + opt_size
    for i in range(count):
        p = st + 40*i
        name = data[p:p+8].split(b"\0", 1)[0].decode("ascii")
        vs, rva, rs, rp = struct.unpack_from("<IIII", data, p+8)
        sections[name] = (vs, rva, rs, rp)
    text = sections[".text"]
    pdata = sections[".pdata"]
    if (text[1], text[0], text[3], text[2]) != TEXT_GEOMETRY:
        raise ValueError(".text geometry mismatch")
    if (pdata[1], pdata[0], pdata[3], pdata[2]) != PDATA_GEOMETRY:
        raise ValueError(".pdata geometry mismatch")
    return {"image_base": image_base, "size_image": size_image,
            "size_headers": size_headers, "sections": sections}

def file_read_va(data: bytes, pe: dict, va: int, size: int) -> tuple[bytes, int]:
    rva = va - pe["image_base"]
    candidates = []
    for name, (vs, srva, rs, rp) in pe["sections"].items():
        extent = vs or rs
        if srva <= rva and rva + size <= srva + extent:
            delta = rva - srva
            if delta + size <= rs:
                candidates.append((rp + delta, name))
    if rva < pe["size_headers"] and rva + size <= pe["size_headers"]:
        candidates.append((rva, "<headers>"))
    if len(candidates) != 1:
        raise ValueError(f"not one unique file-backed section for {va:#x}+{size:#x}")
    off, _ = candidates[0]
    return data[off:off+size], off

def reconstruct(data: bytes, pe: dict) -> bytes:
    loaded = bytearray(pe["size_image"])
    h = pe["size_headers"]
    loaded[:h] = data[:h]
    for vs, rva, rs, rp in pe["sections"].values():
        n = min(vs or rs, rs)
        loaded[rva:rva+n] = data[rp:rp+n]
    return bytes(loaded)

def parse_pdata(data: bytes, pe: dict) -> list[tuple[int, int]]:
    _, rva, size_raw, ptr = pe["sections"][".pdata"]
    rows = []
    for off in range(ptr, ptr + size_raw, 8):
        start, packed = struct.unpack_from(">II", data, off)
        if start == 0 and packed == 0:
            continue
        extent = ((packed >> 8) & 0x3FFFFF) * 4
        if extent:
            rows.append((start, start + extent))
    return rows

def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("usa_pe_file_image", type=Path)
    ap.add_argument("--json-out", type=Path, required=True)
    args = ap.parse_args()
    raw = args.usa_pe_file_image.read_bytes()
    pe = parse_pe(raw)
    loaded = reconstruct(raw, pe)
    loaded_sha = sha(loaded)
    if loaded_sha != LOADED_SHA:
        raise ValueError("reconstructed loaded-image identity mismatch")
    pdata = parse_pdata(raw, pe)
    if len(pdata) != 31_053:
        raise ValueError(f"PData interval count mismatch: {len(pdata)}")

    results = []
    for checkpoint, claim, va, size, legacy_hash in WINDOWS:
        correct, offset = file_read_va(raw, pe, va, size)
        mapped = loaded[va-BASE:va-BASE+size]
        wrong = raw[va-BASE:va-BASE+size]
        if len(correct) != size or correct != mapped or len(wrong) != size:
            raise ValueError(f"range length/mapping mismatch at {va:#x}")
        if sha(wrong) != legacy_hash:
            raise ValueError(f"historical wrong-RVA hash did not reproduce at {va:#x}")
        if sha(correct) == legacy_hash:
            raise ValueError(f"legacy hash unexpectedly matches correct bytes at {va:#x}")
        owners = [r for r in pdata if r[0] <= va < r[1]]
        if len(owners) != 1:
            raise ValueError(f"PData owner not unique at {va:#x}")
        words = struct.unpack_from(">4I", mapped)
        results.append({
            "checkpoint": checkpoint, "historical_role_claim": claim,
            "va": f"0x{va:08X}", "size_bytes": size,
            "pdata_owner_start": f"0x{owners[0][0]:08X}",
            "pdata_owner_end_exclusive": f"0x{owners[0][1]:08X}",
            "correct_pe_file_offset": f"0x{offset:X}",
            "historical_expected_sha256": legacy_hash,
            "wrong_flat_rva_sha256": sha(wrong),
            "correct_section_mapped_sha256": sha(correct),
            "correct_loaded_image_sha256": sha(mapped),
            "wrong_flat_hash_matches_legacy": True,
            "correct_hash_matches_legacy": False,
            "first_four_be_words": [f"0x{x:08X}" for x in words],
        })
    report = {
        "checkpoint": "CP398",
        "status": "CONFIRMED_RETRACTION_OF_SELECTED_LEGACY_HAVOK_BYTE_MATCHES",
        "production_admission": False,
        "source": {
            "pe_file_image_sha256": sha(raw),
            "pe_file_image_size_bytes": len(raw),
            "reconstructed_loaded_image_sha256": loaded_sha,
            "reconstructed_loaded_image_size_bytes": len(loaded),
            "image_base": f"0x{BASE:08X}",
            "size_of_image": f"0x{SIZE_OF_IMAGE:X}",
            "pdata_interval_count": len(pdata),
            "text_section": {"rva": "0x001B2000", "virtual_size": "0x00BAF523",
                             "pointer_to_raw_data": "0x001A6600", "size_of_raw_data": "0x00BAF600"},
            "address_rule": "PointerToRawData + (VA - ImageBase - Section.VirtualAddress)",
        },
        "counts": {"sampled_windows": len(results),
                   "legacy_hashes_reproduced_at_wrong_flat_rva": len(results),
                   "legacy_hashes_matching_correct_bytes": 0},
        "findings": results,
        "limits": [
            "This verifier withdraws old claims; it does not identify the true FinishJobFunc or JobPopFunc.",
            "PData proves candidate extent/ownership only, not source name, role, ABI or object layout.",
            "No native Havok world, solver or game-playability acceptance is claimed.",
        ],
    }
    args.json_out.parent.mkdir(parents=True, exist_ok=True)
    args.json_out.write_text(json.dumps(report, indent=2, sort_keys=True) + "\n", encoding="utf-8")
    print(json.dumps({"checkpoint": "CP398", "status": report["status"],
                      "wrong_flat_hashes": len(results), "correct_hash_matches": 0,
                      "loaded_image_sha256": loaded_sha}, indent=2))
    return 0

if __name__ == "__main__":
    raise SystemExit(main())
