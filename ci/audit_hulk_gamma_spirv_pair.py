#!/usr/bin/env python3
"""Authenticate Project GAMMA's matched Hulk USA shader and its native AOT pair.

Reads private local source files/banks and emits metadata only. No shader bytes,
private archive bytes, or compiled modules are copied to the public repository.
"""
from __future__ import annotations

import argparse
import ctypes
import ctypes.util
import hashlib
import json
import struct
import sys
from pathlib import Path
from typing import Any

TARGET_XXH3 = 0x5C116C0F3A34DE24
TARGET_PS_SHA = "9189f057a672211f8ff13b22c99f5c4a18b52699b8914f3e698a33a885cd9f8c"
TARGET_VS_SHA = "2bcad7c5b33a78c80433c4eb386ce0b619510f0c81f005afe70b1f15ea20073e"
USA_ARCHIVE_SHA = "c335e0ad39be455e34dcf6e02dfbcac74d17184c6a39ceb38411cf9be42e89dd"
USA_INDEX_SHA = "46e6c6ec9f7428ba3a1737ab7ebad564c1b027b006c3e35156d2e036ab8b2820"

_xxhash_module = None
_xxhash_checked = False
_xxhash_library = None
_xxhash_function = None


class AuditError(RuntimeError):
    pass


def xxh3_64(data: bytes) -> int:
    global _xxhash_module, _xxhash_checked, _xxhash_library, _xxhash_function
    if not _xxhash_checked:
        _xxhash_checked = True
        try:
            import xxhash as module  # type: ignore[import-not-found]
            _xxhash_module = module
        except ImportError:
            libname = ctypes.util.find_library("xxhash")
            if libname:
                _xxhash_library = ctypes.CDLL(libname)
                _xxhash_function = _xxhash_library.XXH3_64bits
                _xxhash_function.argtypes = (ctypes.c_void_p, ctypes.c_size_t)
                _xxhash_function.restype = ctypes.c_uint64
    if _xxhash_module is not None:
        return int(_xxhash_module.xxh3_64_intdigest(data))
    if _xxhash_function is None:
        raise AuditError("Install xxhash or provide libxxhash to verify the Gamma hash")
    if not data:
        return int(_xxhash_function(None, 0))
    buf = ctypes.create_string_buffer(data)
    return int(_xxhash_function(ctypes.cast(buf, ctypes.c_void_p), len(data)))


def sha256(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def read_json(path: Path) -> dict[str, Any]:
    try:
        value = json.loads(path.read_text(encoding="utf-8"))
    except (OSError, UnicodeError, json.JSONDecodeError) as exc:
        raise AuditError(f"Cannot read source manifest ({type(exc).__name__})") from exc
    if not isinstance(value, dict):
        raise AuditError("Source manifest is not an object")
    return value


def read_container(path: Path, expected_sha: str, expected_bytes: int,
                   expected_stage: str) -> dict[str, Any]:
    blob = path.read_bytes()
    if len(blob) != expected_bytes or sha256(blob) != expected_sha:
        raise AuditError(f"Original ShaderContainer integrity failure: {expected_sha}")
    if len(blob) < 36:
        raise AuditError("Truncated Xenos ShaderContainer")
    (flags, virtual_size, physical_size, _field_c, constant_table,
     definition_table, shader_offset, reserved_1c, reserved_20) = struct.unpack_from(">9I", blob, 0)
    if (flags & 0xFFFFFF00) != 0x102A1100:
        raise AuditError("Unknown Xenos ShaderContainer signature")
    if virtual_size < 36 or physical_size == 0 or virtual_size + physical_size != len(blob):
        raise AuditError("Invalid ShaderContainer section extents")
    if not 36 <= constant_table < virtual_size:
        raise AuditError("Invalid ShaderContainer constant-table offset")
    if definition_table and not 36 <= definition_table < virtual_size:
        raise AuditError("Invalid ShaderContainer definition-table offset")
    if not 36 <= shader_offset <= virtual_size - 24 or reserved_1c or reserved_20:
        raise AuditError("Invalid ShaderContainer shader record or reserved fields")
    physical_offset, code_size = struct.unpack_from(">2I", blob, shader_offset)
    if not code_size or code_size & 3 or physical_offset > physical_size or code_size > physical_size - physical_offset:
        raise AuditError("Invalid original physical microcode extent")
    stage = "VS" if flags & 1 else "PS"
    if stage != expected_stage:
        raise AuditError("Manifest stage disagrees with original ShaderContainer")
    code = blob[virtual_size + physical_offset:virtual_size + physical_offset + code_size]
    return {
        "container_sha256": expected_sha,
        "virtual_header_sha256": sha256(blob[:virtual_size]),
        "virtual_header_bytes": virtual_size,
        "physical_microcode_bytes": code_size,
        "physical_microcode_sha256": sha256(code),
        "stage": stage,
        "xxh3_64": xxh3_64(code),
    }


def parse_fixed_bank(path: Path, magic: bytes, record_size: int,
                     expected_version: int) -> list[bytes]:
    data = path.read_bytes()
    if len(data) < 16 or data[:8] != magic:
        raise AuditError(f"Invalid {magic.decode('ascii')} header")
    count, version = struct.unpack_from("<II", data, 8)
    if version != expected_version or not count or len(data) != 16 + count * record_size:
        raise AuditError(f"Invalid {magic.decode('ascii')} record count/version")
    return [data[16 + i * record_size:16 + (i + 1) * record_size] for i in range(count)]


def parse_spirv_bank(path: Path) -> dict[str, dict[str, Any]]:
    data = path.read_bytes()
    if len(data) < 16 or data[:8] != b"HEORSPV1":
        raise AuditError("Invalid HEORSPV1 header")
    expected, compiled = struct.unpack_from("<II", data, 8)
    if not expected or compiled != expected:
        raise AuditError("AOT SPIR-V bank is not complete")
    entries: dict[str, dict[str, Any]] = {}
    offset = 16
    for index in range(compiled):
        if offset + 40 > len(data):
            raise AuditError("Truncated HEORSPV1 record header")
        source_sha = data[offset:offset + 32].hex()
        stage, word_count = struct.unpack_from("<II", data, offset + 32)
        byte_count = word_count * 4
        begin = offset + 40
        end = begin + byte_count
        if stage not in (1, 2) or word_count < 5 or end > len(data):
            raise AuditError("Invalid HEORSPV1 shader record")
        module = data[begin:end]
        if module[:4] != b"\x03\x02#\x07":
            raise AuditError("AOT record does not contain SPIR-V")
        if source_sha in entries:
            raise AuditError("Duplicate source SHA in SPIR-V bank")
        entries[source_sha] = {
            "record_index": index,
            "stage": "VS" if stage == 1 else "PS",
            "word_count": word_count,
            "module_bytes": byte_count,
            "module_sha256": sha256(module),
        }
        offset = end
    if offset != len(data):
        raise AuditError("Trailing bytes after HEORSPV1 records")
    return entries


def run(args: argparse.Namespace) -> dict[str, Any]:
    archive = args.archive.read_bytes()
    if len(archive) != 5_913_920 or sha256(archive) != USA_ARCHIVE_SHA:
        raise AuditError("SHADEREF.ARC is not the authenticated USA source archive")
    manifest = read_json(args.manifest)
    expected_manifest = {
        "platform": "Xbox360", "bank_version": 1,
        "archive_sha256": USA_ARCHIVE_SHA, "index_sha256": USA_INDEX_SHA,
        "original_effects": 233, "xenos_containers": 5194,
        "xenos_vertex_shaders": 2597, "xenos_pixel_shaders": 2597,
    }
    for key, expected_value in expected_manifest.items():
        if manifest.get(key) != expected_value:
            raise AuditError(f"USA manifest {key} does not match the authenticated source")
    rows = manifest.get("shader_containers")
    if not isinstance(rows, list) or len(rows) != 5194:
        raise AuditError("USA manifest does not contain all 5,194 source containers")

    matches = []
    stages = {"VS": 0, "PS": 0}
    for row in rows:
        if not isinstance(row, dict):
            raise AuditError("Invalid USA shader manifest row")
        digest, stage, length, private_file = (
            row.get("sha256"), row.get("stage"), row.get("bytes"), row.get("private_file")
        )
        if (not isinstance(digest, str) or len(digest) != 64 or stage not in stages or
                not isinstance(length, int) or not isinstance(private_file, str) or
                private_file != f"Xenos/{digest}.xenos.bin"):
            raise AuditError("Invalid USA shader manifest identity")
        container_path = (args.manifest.parent / private_file).resolve()
        if args.manifest.parent.resolve() not in container_path.parents:
            raise AuditError("USA shader source path escaped manifest root")
        result = read_container(container_path, digest, length, stage)
        stages[stage] += 1
        if result["xxh3_64"] == TARGET_XXH3:
            result.update({"effect": row.get("effect"), "relative_offset": row.get("relative_offset")})
            matches.append(result)

    if stages != {"VS": 2597, "PS": 2597}:
        raise AuditError("USA source stage census does not match 2,597 VS + 2,597 PS")
    if len(matches) != 1 or matches[0]["stage"] != "PS":
        raise AuditError("Gamma hash is not a unique original USA pixel shader")
    match = matches[0]
    if match["container_sha256"] != TARGET_PS_SHA or match["physical_microcode_bytes"] != 168:
        raise AuditError("Gamma hash matched an unexpected physical source program")

    vrt = parse_fixed_bank(args.virtual_index, b"HEORVRT1", 72, 1)
    vrt_by_source = {}
    for i, record in enumerate(vrt):
        virtual_sha, source_sha = record[:32].hex(), record[32:64].hex()
        stage, virtual_size = struct.unpack_from("<II", record, 64)
        if source_sha in vrt_by_source:
            raise AuditError("Duplicate original source SHA in HEORVRT1")
        vrt_by_source[source_sha] = {"record_index": i, "virtual_header_sha256": virtual_sha,
                                     "stage": stage, "virtual_header_bytes": virtual_size}
    for digest, expected_stage, expected_size in ((TARGET_VS_SHA, 1, 260), (TARGET_PS_SHA, 2, 416)):
        entry = vrt_by_source.get(digest)
        if not entry or entry["stage"] != expected_stage or entry["virtual_header_bytes"] != expected_size:
            raise AuditError("Original virtual-shader identity index does not corroborate the source pair")
        if entry["virtual_header_sha256"] != sha256((args.manifest.parent / f"Xenos/{digest}.xenos.bin").read_bytes()[:expected_size]):
            raise AuditError("HEORVRT1 virtual header SHA does not match the original container")

    mat = parse_fixed_bank(args.effect_catalog, b"HEORMAT2", 72, 2)
    pairs = []
    for i, record in enumerate(mat):
        effect, pass_index = struct.unpack_from("<II", record, 0)
        vs_sha, ps_sha = record[8:40].hex(), record[40:72].hex()
        if ps_sha == TARGET_PS_SHA:
            pairs.append({"record_index": i, "effect": effect, "pass_index": pass_index,
                          "vertex_source_sha256": vs_sha, "pixel_source_sha256": ps_sha})
    if len(pairs) != 1 or pairs[0]["vertex_source_sha256"] != TARGET_VS_SHA:
        raise AuditError("HEORMAT2 does not resolve Gamma pixel shader to one unique VS/pass")
    pair = pairs[0]
    if pair["effect"] != 0x4EB3ED3C or pair["pass_index"] != 0:
        raise AuditError("Gamma shader's original EoR effect/pass identity changed")

    spv = parse_spirv_bank(args.spirv_bank)
    for digest, expected_stage, expected_words, expected_module_sha in (
        (TARGET_VS_SHA, "VS", 446, "2410efce18136b57f2f7bc30b5468974ff93e3c2ea8f1ddd1fc848dfce13f688"),
        (TARGET_PS_SHA, "PS", 952, "86ce38b8dc8ab65c904d6ab367f9f195c2f18a50d6695577bdea6441e6f7c946"),
    ):
        entry = spv.get(digest)
        if not entry or entry["stage"] != expected_stage or entry["word_count"] != expected_words or entry["module_sha256"] != expected_module_sha:
            raise AuditError("Exact original shader pair is missing or changed in the AOT SPIR-V bank")

    return {
        "schema": 1,
        "status": "exact_usa_gamma_shader_and_native_aot_pair_confirmed",
        "usa_archive_sha256": USA_ARCHIVE_SHA,
        "usa_index_sha256": USA_INDEX_SHA,
        "source_census": {"effects": 233, "shader_containers": 5194, "VS": 2597, "PS": 2597},
        "gamma": {"xxh3_64": f"0x{TARGET_XXH3:016X}", **match},
        "original_effect_pair": pair,
        "virtual_shader_identity": {
            "VS": vrt_by_source[TARGET_VS_SHA],
            "PS": vrt_by_source[TARGET_PS_SHA],
        },
        "native_aot_spirv": {
            "VS": spv[TARGET_VS_SHA],
            "PS": spv[TARGET_PS_SHA],
            "bank_expected": len(spv),
            "bank_compiled": len(spv),
        },
        "runtime_patch_admission": "not_authorized_without_native_frame_differential",
    }


def main() -> int:
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--archive", type=Path, required=True)
    p.add_argument("--manifest", type=Path, required=True)
    p.add_argument("--virtual-index", type=Path, required=True)
    p.add_argument("--effect-catalog", type=Path, required=True)
    p.add_argument("--spirv-bank", type=Path, required=True)
    args = p.parse_args()
    try:
        if xxh3_64(b"") != 0x2D06800538D394C2 or xxh3_64(b"abc") != 0x78AF5F94892F3950:
            raise AuditError("XXH3-64 known-answer tests failed")
        print(json.dumps(run(args), indent=2, sort_keys=True))
        return 0
    except (AuditError, OSError, ValueError, struct.error) as exc:
        print(f"[HULK/GAMMA-PAIR-AUDIT] rejected: {exc}", file=sys.stderr)
        return 1


if __name__ == "__main__":
    raise SystemExit(main())
