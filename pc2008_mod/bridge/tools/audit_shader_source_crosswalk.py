#!/usr/bin/env python3
"""Audit the original PC D3D9 shader archive against the X360 ShaderEffects archive.

This is a metadata-only crosswalk. It authenticates the original source inputs,
validates the distinct PC/X360 index and ARC directory layouts, scans bounded
PC SM2/SM3 programs, and recognizes only Xenos PS containers accepted by the
existing bounded Xenos CTAB reader. It never writes or exports shader bytes and
does not claim semantic equivalence or a live D3D9 runtime.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import struct
import zlib
from collections import Counter
from pathlib import Path

from d3d9_programs import scan_programs, VERSIONS
from port_xenos_ps import xenos_reflection

PC_INDEX_SHA256 = "3309ac7650c53c7bf64f797f962f6c5961c33774718347a2a0999fc04b04a33a"
PC_SHADEREF_SHA256 = "6ff289280581ac91ad4db3e702197afb7e78f38fb1869e3a7adc52d19e692396"
XBOX_INDEX_SHA256 = "46e6c6ec9f7428ba3a1737ab7ebad564c1b027b006c3e35156d2e036ab8b2820"
XBOX_SHADEREF_SHA256 = "c335e0ad39be455e34dcf6e02dfbcac74d17184c6a39ceb38411cf9be42e89dd"
MAX_INDEX_BYTES = 8 << 20
MAX_ARC_BYTES = 512 << 20
MAX_GROUP_RECORDS = 100_000


def sha256(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def resource_crc(name: str) -> int:
    return zlib.crc32(name.upper().encode("ascii")) & 0xFFFFFFFF


def parse_index(data: bytes, byte_order: str) -> dict[str, dict[int, tuple[int, int, int]]]:
    if byte_order not in ("<", ">") or not 24 <= len(data) <= MAX_INDEX_BYTES:
        raise ValueError("invalid index extent or byte order")
    count = struct.unpack_from(byte_order + "I", data, 0)[0]
    if count != 52:
        raise ValueError("unexpected EoR index category count")
    offsets = struct.unpack_from(byte_order + f"{count + 1}I", data, 4)
    header_end = 4 + 4 * (count + 1)
    if (offsets[0] < header_end or offsets[-1] != len(data) - 4 or
            any(a >= b for a, b in zip(offsets, offsets[1:])) or
            struct.unpack_from(byte_order + "I", data, len(data) - 4)[0] != 1000):
        raise ValueError("invalid index offset table/footer")
    groups: dict[str, dict[int, tuple[int, int, int]]] = {}
    for j in range(0, count, 2):
        name_start, table_start, table_end = offsets[j:j + 3]
        raw_name = data[name_start:table_start].split(b"\0", 1)[0]
        try:
            name = raw_name.decode("ascii")
        except UnicodeDecodeError as exc:
            raise ValueError("non-ASCII index group") from exc
        if not name or name in groups or b"/" in raw_name or b"\\" in raw_name:
            raise ValueError("unsafe or duplicate index group")
        if table_end - table_start < 4:
            raise ValueError("truncated index resource table")
        n = struct.unpack_from(byte_order + "I", data, table_start)[0]
        if n > MAX_GROUP_RECORDS or table_end - table_start != 4 + 16 * n:
            raise ValueError("index resource table extent mismatch")
        ids = struct.unpack_from(byte_order + f"{n}I", data, table_start + 4) if n else ()
        if any(a >= b for a, b in zip(ids, ids[1:])):
            raise ValueError("index resource IDs are not strictly increasing")
        values = [struct.unpack_from(byte_order + "III", data, table_start + 4 + 4 * n + 12 * i)
                  for i in range(n)]
        groups[name] = dict(zip(ids, values))
    return groups


def parse_arc_footer(archive: bytes, index_entries: dict[int, tuple[int, int, int]],
                     byte_order: str, timestamp_bytes: int) -> tuple[int, dict[int, tuple[str, bytes]]]:
    if len(archive) < 8 or len(archive) > MAX_ARC_BYTES or timestamp_bytes not in (8, 12):
        raise ValueError("invalid ARC extent or timestamp size")
    # Both source formats store the leading directory pointer little-endian;
    # entry count and directory records use platform-specific byte order.
    directory = struct.unpack_from("<I", archive, 0)[0]
    if not 4 <= directory <= len(archive) - 4 or len(archive) - directory > (8 << 20):
        raise ValueError("invalid ARC footer offset")
    count = struct.unpack_from(byte_order + "I", archive, directory)[0]
    if count != len(index_entries) or count > MAX_GROUP_RECORDS:
        raise ValueError("ARC footer and index record counts disagree")
    previous_end = 4
    for offset, size, reserved in sorted(index_entries.values()):
        if reserved or not size or offset < previous_end or offset + size > directory:
            raise ValueError("overlapping or invalid indexed ARC resource extent")
        previous_end = offset + size
    if previous_end != directory:
        raise ValueError("indexed ARC payload end does not equal directory start")
    at = directory + 4
    rows: dict[int, tuple[str, bytes]] = {}
    previous_key = -1
    for _ in range(count):
        if at + 12 > len(archive):
            raise ValueError("truncated ARC directory record")
        key, offset, size = struct.unpack_from(byte_order + "III", archive, at)
        at += 12
        end = archive.find(b"\0", at, min(len(archive), at + 241))
        if end <= at:
            raise ValueError("invalid ARC resource name")
        try:
            name = archive[at:end].decode("ascii")
        except UnicodeDecodeError as exc:
            raise ValueError("non-ASCII ARC resource name") from exc
        at = end + 1
        if at + timestamp_bytes > len(archive):
            raise ValueError("truncated ARC timestamp")
        timestamp = archive[at:at + timestamp_bytes]
        at += timestamp_bytes
        if (key <= previous_key or index_entries.get(key) != (offset, size, 0) or
                resource_crc(name) != key):
            raise ValueError("ARC directory, index, or resource-name CRC disagree")
        previous_key = key
        rows[key] = (name, timestamp)
    if any(archive[at:]):
        raise ValueError("unexpected nonzero ARC footer padding")
    if len(archive) % 32 or len(archive) - at >= 32:
        raise ValueError("unexpected ARC alignment")
    return directory, rows


def scan_xenos_ps_containers(effect: bytes) -> tuple[int, list[dict[str, object]]]:
    """Return raw marker count and non-overlapping validated Xenos PS containers."""
    marker = b"\x10\x2a\x11\x00"
    raw_count = effect.count(marker)
    found: list[dict[str, object]] = []
    cursor = 0
    while True:
        pos = effect.find(marker, cursor)
        if pos < 0:
            break
        cursor = pos + 1
        if pos + 36 > len(effect):
            continue
        try:
            flags, virtual, physical, _, ct, defs, shader, reserved1, reserved2 = struct.unpack_from(">9I", effect, pos)
            extent = virtual + physical
            if (flags != 0x102A1100 or extent < 36 or extent > len(effect) - pos or
                    virtual < 36 or physical <= 0 or ct < 36 or ct > virtual - 4 or
                    shader < 36 or shader >= virtual or (defs and not 36 <= defs < virtual) or
                    reserved1 or reserved2):
                continue
            # Existing bounded reader validates CTAB extent and constant bindings.
            bindings = xenos_reflection(effect[pos:pos + extent])
        except (ValueError, struct.error):
            continue
        found.append({"relative_offset": pos, "container_bytes": extent,
                      "ctab_binding_count": len(bindings)})
        cursor = pos + extent
    return raw_count, found


def audit(pc_index: bytes, pc_archive: bytes, xbox_index: bytes, xbox_archive: bytes,
          require_pinned_sources: bool = True) -> dict[str, object]:
    source_hashes = {
        "pc_index": sha256(pc_index), "pc_shaderef": sha256(pc_archive),
        "xbox_index": sha256(xbox_index), "xbox_shaderef": sha256(xbox_archive),
    }
    expected = {
        "pc_index": PC_INDEX_SHA256, "pc_shaderef": PC_SHADEREF_SHA256,
        "xbox_index": XBOX_INDEX_SHA256, "xbox_shaderef": XBOX_SHADEREF_SHA256,
    }
    if require_pinned_sources and source_hashes != expected:
        raise ValueError("one or more original shader source identities do not match their pins")

    pc_groups = parse_index(pc_index, "<")
    xbox_groups = parse_index(xbox_index, ">")
    if "ShaderEffects" not in pc_groups or "ShaderEffects" not in xbox_groups:
        raise ValueError("ShaderEffects group missing from source index")
    pc_entries, xbox_entries = pc_groups["ShaderEffects"], xbox_groups["ShaderEffects"]
    pc_directory, pc_footer = parse_arc_footer(pc_archive, pc_entries, "<", 8)
    xbox_directory, xbox_footer = parse_arc_footer(xbox_archive, xbox_entries, ">", 12)

    pc_effects: dict[str, dict[str, object]] = {}
    pc_program_totals = Counter()
    for key, (offset, size, reserved) in sorted(pc_entries.items()):
        if reserved or offset + size > pc_directory:
            raise ValueError("PC ShaderEffect extent outside original ARC")
        chunk = pc_archive[offset:offset + size]
        terminator = chunk.find(b"\0", 0, 128)
        if terminator <= 0:
            raise ValueError("PC ShaderEffect name missing")
        name = chunk[:terminator].decode("ascii")
        if pc_footer[key][0].lower() != name.lower():
            raise ValueError("PC index/ARC ShaderEffect name mismatch")
        stages = Counter()
        model_counts = Counter()
        for start, end, version in scan_programs(chunk):
            stage = VERSIONS[version]
            stages[stage] += 1
            model_counts["SM2" if (version & 0xFFFF) == 0x0200 else "SM3"] += 1
            pc_program_totals[stage] += 1
        if stages and stages["VS"] != stages["PS"]:
            raise ValueError("original PC effect has unpaired VS/PS program count")
        key_name = name.lower()
        if key_name in pc_effects:
            raise ValueError("duplicate normalized PC ShaderEffect name")
        pc_effects[key_name] = {"name": name, "resource_hash": f"{key:08X}",
                                "resource_bytes": size, "vs_programs": stages["VS"],
                                "ps_programs": stages["PS"], "sm2_programs": model_counts["SM2"],
                                "sm3_programs": model_counts["SM3"]}

    xbox_effects: dict[str, dict[str, object]] = {}
    xbox_totals = Counter()
    for key, (offset, size, reserved) in sorted(xbox_entries.items()):
        if reserved or offset + size > xbox_directory:
            raise ValueError("Xbox ShaderEffect extent outside original ARC")
        name = xbox_footer[key][0]
        raw_count, containers = scan_xenos_ps_containers(xbox_archive[offset:offset + size])
        key_name = name.lower()
        if key_name in xbox_effects:
            raise ValueError("duplicate normalized Xbox ShaderEffect name")
        xbox_totals["raw_xenos_marker_occurrences"] += raw_count
        xbox_totals["validated_xenos_ps_containers"] += len(containers)
        xbox_effects[key_name] = {"name": name, "resource_hash": f"{key:08X}",
                                  "resource_bytes": size, "raw_xenos_marker_occurrences": raw_count,
                                  "validated_xenos_ps_containers": len(containers)}

    shared = []
    for name in sorted(set(pc_effects) & set(xbox_effects)):
        pc, xbox = pc_effects[name], xbox_effects[name]
        crc_match = pc["resource_hash"] == xbox["resource_hash"]
        ps_count_match = pc["ps_programs"] == xbox["validated_xenos_ps_containers"]
        if crc_match and ps_count_match:
            status = ("name_crc_match_no_shader_programs" if
                      not pc["ps_programs"] and not xbox["validated_xenos_ps_containers"] else
                      "name_crc_and_ps_count_match")
        else:
            status = "metadata_mismatch_review_required"
        shared.append({"name": pc["name"], "resource_hash": pc["resource_hash"],
                       "pc_vs_programs": pc["vs_programs"], "pc_ps_programs": pc["ps_programs"],
                       "xbox_validated_ps_containers": xbox["validated_xenos_ps_containers"],
                       "resource_crc_matches": crc_match, "ps_count_matches": ps_count_match,
                       "metadata_status": status})

    return {
        "format": "HulkPCShaderSourceCrosswalk-v1",
        "source_hashes": source_hashes,
        "pc": {"index_shader_effect_records": len(pc_effects),
               "vs_programs": pc_program_totals["VS"], "ps_programs": pc_program_totals["PS"],
               "sm2_programs": sum(int(x["sm2_programs"]) for x in pc_effects.values()),
               "sm3_programs": sum(int(x["sm3_programs"]) for x in pc_effects.values()),
               "effect_records": list(pc_effects.values())},
        "xbox": {"index_shader_effect_records": len(xbox_effects),
                 **dict(xbox_totals), "effect_records": list(xbox_effects.values())},
        "crosswalk": {"shared_effect_names": len(shared),
                      "shared_shader_program_effect_names": sum(
                          bool(x["pc_ps_programs"] or x["xbox_validated_ps_containers"]) for x in shared),
                      "matched_pc_ps_programs": sum(int(x["pc_ps_programs"]) for x in shared),
                      "matched_xbox_validated_ps_containers": sum(
                          int(x["xbox_validated_ps_containers"]) for x in shared),
                      "pc_only_effect_names": len(set(pc_effects) - set(xbox_effects)),
                      "xbox_only_effect_names": len(set(xbox_effects) - set(pc_effects)),
                      "shared": shared},
        "interpretation_limits": [
            "Name and CRC correspondence is not proof of identical shader semantics.",
            "Xenos counts include only pixel containers accepted by the bounded CTAB reader.",
            "No Xenos vertex-program mapping is established by this report.",
            "No D3D9 device creation, shader compilation, material binding, draw, or gameplay validation is performed.",
            "Original PC SM2 bytecode is identified and preserved; it is not converted or modified."
        ]
    }


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--pc-index", type=Path, required=True)
    parser.add_argument("--pc-shaderef", type=Path, required=True)
    parser.add_argument("--xbox-index", type=Path, required=True)
    parser.add_argument("--xbox-shaderef", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    report = audit(args.pc_index.read_bytes(), args.pc_shaderef.read_bytes(),
                   args.xbox_index.read_bytes(), args.xbox_shaderef.read_bytes())
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    cross = report["crosswalk"]
    pc, xbox = report["pc"], report["xbox"]
    print(f"PC D3D9: {pc['index_shader_effect_records']} effects; {pc['vs_programs']} VS/{pc['ps_programs']} PS; SM2={pc['sm2_programs']}")
    print(f"Xbox: {xbox['index_shader_effect_records']} effects; {xbox.get('validated_xenos_ps_containers', 0)} validated Xenos PS containers")
    print(f"Name crosswalk: {cross['shared_effect_names']} shared, {cross['pc_only_effect_names']} PC-only, {cross['xbox_only_effect_names']} Xbox-only")


if __name__ == "__main__":
    main()
