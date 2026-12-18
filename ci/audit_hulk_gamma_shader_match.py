#!/usr/bin/env python3
"""Match Project GAMMA's Xenia ucode_data_hash to private original Hulk USA shaders.

Input is the private manifest.json + Xenos/*.xenos.bin output produced by
ci/hulk_shader_effect_bank.py --extract-xenos. This tool emits metadata only:
it never writes or prints game microcode, shader binaries, guest pointers or
private source files.

Hash contract recovered from Xenia/ReXGlue:
  PipelineCache::LoadShader(host_address, dword_count) hashes
  XXH3_64bits(host_address, dword_count * sizeof(uint32_t)).
  ShaderContainer stores instruction words as big-endian be<uint32_t>.
  Shader::physicalOffset and Shader::size identify the physical microcode
  range. The input is therefore converted word-by-word to host little-endian
  before XXH3-64 is calculated. The virtual header and other container
  metadata are deliberately excluded.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import re
import struct
import sys
from collections import defaultdict
from pathlib import Path
from typing import Any

GAMMA_PIXEL_SHADER_HASH = 0x5C116C0F3A34DE24
HEX_SHA256 = re.compile(r"^[0-9a-f]{64}$")
HEX_PRIVATE_FILE = re.compile(r"^Xenos/([0-9a-f]{64})\.xenos\.bin$")


class AuditError(ValueError):
    """Invalid or incomplete private shader source input."""


def _xxh3_64(data: bytes) -> int:
    try:
        import xxhash  # type: ignore[import-not-found]
    except ImportError as exc:
        raise AuditError(
            "missing dependency: install ci/requirements-gamma-shader-audit.txt"
        ) from exc
    return int(xxhash.xxh3_64_intdigest(data))


def decode_container(container: bytes) -> tuple[str, bytes, bytes]:
    """Return stage, original BE microcode bytes, and host-native LE dword bytes."""
    if len(container) < 36:
        raise AuditError("truncated ShaderContainer header")

    (
        flags,
        virtual_size,
        physical_size,
        _field_c,
        constant_table_offset,
        definition_table_offset,
        shader_offset,
        field_1c,
        field_20,
    ) = struct.unpack_from(">9I", container, 0)

    if (flags & 0xFFFFFF00) != 0x102A1100:
        raise AuditError("unknown Xenos ShaderContainer signature")
    if virtual_size < 36 or physical_size == 0:
        raise AuditError("invalid virtual/physical container sizes")
    if virtual_size + physical_size != len(container):
        raise AuditError("container length does not equal virtualSize + physicalSize")
    if not (36 <= constant_table_offset < virtual_size):
        raise AuditError("constant table offset outside virtual section")
    if definition_table_offset and not (36 <= definition_table_offset < virtual_size):
        raise AuditError("definition table offset outside virtual section")
    if not (36 <= shader_offset <= virtual_size - 24):
        raise AuditError("Shader record outside virtual section")
    if field_1c or field_20:
        raise AuditError("unsupported nonzero ShaderContainer reserved fields")

    # XenosRecomp's Shader record begins with:
    #   BE32 physicalOffset; BE32 size; then four more BE32 fields.
    physical_offset, code_size = struct.unpack_from(">2I", container, shader_offset)
    if code_size == 0 or (code_size & 3):
        raise AuditError("microcode size must be a nonzero multiple of four bytes")
    if physical_offset > physical_size or code_size > physical_size - physical_offset:
        raise AuditError("Shader physicalOffset/size exceeds physical section")

    begin = virtual_size + physical_offset
    end = begin + code_size
    code_be = container[begin:end]
    if len(code_be) != code_size:
        raise AuditError("truncated physical shader microcode")

    # Xenia keeps ucode_dwords in host-native form. On the supported Windows
    # NativePC host this is little-endian; the Xenos container stores BE words.
    code_host = bytearray(code_size)
    for offset in range(0, code_size, 4):
        code_host[offset : offset + 4] = code_be[offset : offset + 4][::-1]

    stage = "VS" if (flags & 1) else "PS"
    return stage, code_be, bytes(code_host)


def load_manifest(manifest_path: Path) -> tuple[Path, list[dict[str, Any]]]:
    manifest_path = manifest_path.resolve()
    try:
        manifest = json.loads(manifest_path.read_text(encoding="utf-8"))
    except (OSError, UnicodeError, json.JSONDecodeError) as exc:
        raise AuditError(f"cannot read private shader manifest: {type(exc).__name__}") from exc

    rows = manifest.get("shader_containers") if isinstance(manifest, dict) else None
    if not isinstance(rows, list) or not rows:
        raise AuditError("manifest has no shader_containers list")
    return manifest_path.parent, rows


def scan_manifest(manifest_path: Path, target_hash: int = GAMMA_PIXEL_SHADER_HASH) -> dict[str, Any]:
    root, rows = load_manifest(manifest_path)
    matches: list[dict[str, Any]] = []
    seen_sources: set[tuple[str, str, int]] = set()
    scanned = 0

    for index, row in enumerate(rows):
        if not isinstance(row, dict):
            raise AuditError(f"shader_containers[{index}] is not an object")
        source_sha = row.get("sha256")
        stage_claim = row.get("stage")
        length_claim = row.get("bytes")
        private_file = row.get("private_file")

        if not isinstance(source_sha, str) or not HEX_SHA256.fullmatch(source_sha):
            raise AuditError(f"shader_containers[{index}] has an invalid SHA-256")
        if stage_claim not in ("VS", "PS"):
            raise AuditError(f"shader_containers[{index}] has an invalid stage")
        if not isinstance(length_claim, int) or length_claim < 36:
            raise AuditError(f"shader_containers[{index}] has an invalid byte length")
        if not isinstance(private_file, str):
            raise AuditError(f"shader_containers[{index}] has no private_file")
        file_match = HEX_PRIVATE_FILE.fullmatch(private_file)
        if not file_match or file_match.group(1) != source_sha:
            raise AuditError(f"shader_containers[{index}] has an unsafe/mismatched private_file")

        path = (root / private_file).resolve()
        if root not in path.parents:
            raise AuditError(f"shader_containers[{index}] escapes the private source directory")
        try:
            container = path.read_bytes()
        except OSError as exc:
            raise AuditError(
                f"missing private shader source for SHA-256 {source_sha}"
            ) from exc

        if len(container) != length_claim:
            raise AuditError(f"source size mismatch for {source_sha}")
        if hashlib.sha256(container).hexdigest() != source_sha:
            raise AuditError(f"source SHA-256 mismatch for {source_sha}")

        stage, code_be, code_host = decode_container(container)
        if stage != stage_claim:
            raise AuditError(f"stage mismatch for {source_sha}: manifest={stage_claim} container={stage}")

        scanned += 1
        observed_hash = _xxh3_64(code_host)
        if observed_hash != target_hash:
            continue

        source_key = (source_sha, stage, observed_hash)
        if source_key in seen_sources:
            continue
        seen_sources.add(source_key)
        matches.append(
            {
                "source_container_sha256": source_sha,
                "microcode_be_sha256": hashlib.sha256(code_be).hexdigest(),
                "stage": stage,
                "microcode_bytes": len(code_be),
                "xxh3_64_host_dwords": f"0x{observed_hash:016X}",
                "effect": row.get("effect"),
                "relative_offset": row.get("relative_offset"),
            }
        )

    unique_code = {(item["stage"], item["microcode_be_sha256"]) for item in matches}
    unique_stages = {item["stage"] for item in matches}

    if not matches:
        status = "no_match"
    elif len(unique_code) == 1 and unique_stages == {"PS"}:
        status = "exact_pixel_microcode_match"
    elif len(unique_code) == 1:
        status = "exact_microcode_match_wrong_or_mixed_stage"
    else:
        status = "xxh3_collision_or_ambiguous_microcode"

    return {
        "schema": 1,
        "status": status,
        "target_xxh3_64": f"0x{target_hash:016X}",
        "hash_algorithm": "XXH3-64, seed=0",
        "hash_input": (
            "physical shader instruction bytes only; BE Xenos dwords converted "
            "to host-native LE uint32 dwords; excludes ShaderContainer virtual header"
        ),
        "scanned_shader_containers": scanned,
        "matching_container_records": len(matches),
        "unique_matching_microcode": len(unique_code),
        "matches": matches,
        "runtime_patch_admission": "not_authorized_by_this_offline_match",
    }


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--manifest", type=Path, required=True,
                        help="private manifest.json from hulk_shader_effect_bank.py")
    parser.add_argument("--target-hash", default=f"0x{GAMMA_PIXEL_SHADER_HASH:016X}",
                        help="XXH3-64 ucode_data_hash (default: Project GAMMA pixel shader)")
    parser.add_argument("--self-test", action="store_true",
                        help="check the installed XXH3 implementation against known vectors")
    args = parser.parse_args()

    try:
        target = int(args.target_hash, 0)
        if not 0 <= target <= 0xFFFFFFFFFFFFFFFF:
            raise AuditError("target hash must be an unsigned 64-bit value")
        if args.self_test:
            if _xxh3_64(b"") != 0x2D06800538D394C2:
                raise AuditError("XXH3 empty-input known-answer test failed")
            if _xxh3_64(b"abc") != 0x78AF5F94892F3950:
                raise AuditError("XXH3 'abc' known-answer test failed")
            print("[HULK/GAMMA-SHADER] XXH3-64 known-answer tests passed", file=sys.stderr)

        result = scan_manifest(args.manifest, target)
        print(json.dumps(result, indent=2, sort_keys=True))
        return 0 if result["status"] == "exact_pixel_microcode_match" else 2
    except (AuditError, OSError, ValueError) as exc:
        print(f"[HULK/GAMMA-SHADER] rejected: {exc}", file=sys.stderr)
        return 1


if __name__ == "__main__":
    raise SystemExit(main())
