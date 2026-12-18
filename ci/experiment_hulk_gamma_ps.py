#!/usr/bin/env python3
"""Build validation-only Gamma-style variants of the matched Hulk AOT pixel shader.

The variants are emitted to a private output directory and are never inserted
into the production HEORSPV1 bank. One variant reproduces Gamma's floor after
inverse resolution scaling; another zeros the source coordinate phase, as in
Gamma's native-color experimental branch. Both require explicit scales and
are only candidates for differential rendering tests.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import math
from pathlib import Path
import subprocess
import struct
import tempfile

SOURCE_SHA = "9189f057a672211f8ff13b22c99f5c4a18b52699b8914f3e698a33a885cd9f8c"
EXPECTED_SPV_SHA = "86ce38b8dc8ab65c904d6ab367f9f195c2f18a50d6695577bdea6441e6f7c946"
EXPECTED_WORDS = 952


def sha256(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def extract_pixel_module(bank_path: Path) -> bytes:
    data = bank_path.read_bytes()
    if len(data) < 16 or data[:8] != b"HEORSPV1":
        raise ValueError("Invalid private HEORSPV1 bank")
    expected, compiled = struct.unpack_from("<II", data, 8)
    if not expected or compiled != expected:
        raise ValueError("AOT bank is incomplete")
    offset = 16
    match = None
    for _ in range(compiled):
        if offset + 40 > len(data):
            raise ValueError("Truncated AOT record")
        source_sha = data[offset:offset + 32].hex()
        stage, words = struct.unpack_from("<II", data, offset + 32)
        end = offset + 40 + words * 4
        if stage not in (1, 2) or words < 5 or end > len(data):
            raise ValueError("Invalid AOT record")
        if source_sha == SOURCE_SHA:
            if match is not None:
                raise ValueError("Duplicate source identity in AOT bank")
            if stage != 2 or words != EXPECTED_WORDS:
                raise ValueError("Matched source identity has wrong stage/word count")
            match = data[offset + 40:end]
        offset = end
    if offset != len(data):
        raise ValueError("Trailing AOT bank bytes")
    if match is None or sha256(match) != EXPECTED_SPV_SHA:
        raise ValueError("Matched AOT pixel module absent or changed")
    return match


def run_checked(argv: list[str]) -> None:
    try:
        p = subprocess.run(argv, capture_output=True, text=True, timeout=60)
    except (OSError, subprocess.TimeoutExpired) as exc:
        raise RuntimeError(f"Tool unavailable or timed out: {Path(argv[0]).name}") from exc
    if p.returncode:
        raise RuntimeError(f"{Path(argv[0]).name} failed ({p.returncode}): {p.stderr[-1000:]}")


def floor_scaled_variant(assembly: str, scale_x: float, scale_y: float) -> str:
    if not (math.isfinite(scale_x) and math.isfinite(scale_y) and scale_x >= 1.0 and scale_y >= 1.0):
        raise ValueError("Both explicit scale factors must be finite and >= 1")
    source_line = "%68 = OpFSub %24 %67 %25"
    consumer_line = "%71 = OpFMul %24 %68 %70"
    if assembly.count(source_line) != 1 or assembly.count(consumer_line) != 1:
        raise ValueError("SPIR-V coordinate source pattern changed; refusing an unreviewed patch")
    function_line = "%2 = OpFunction %47 None %48"
    if assembly.count(function_line) != 1:
        raise ValueError("SPIR-V entry function signature changed")
    sx, sy = format(1.0 / scale_x, ".9g"), format(1.0 / scale_y, ".9g")
    constants = (
        f"%124 = OpConstant %22 {sx}\n"
        f"%125 = OpConstant %22 {sy}\n"
        "%126 = OpConstantComposite %24 %124 %125\n"
    )
    assembly = assembly.replace(function_line, constants + function_line, 1)
    replacement = (
        source_line + "\n"
        "%127 = OpFMul %24 %68 %126\n"
        "%128 = OpExtInst %24 %1 Floor %127"
    )
    assembly = assembly.replace(source_line, replacement, 1)
    assembly = assembly.replace(consumer_line, "%71 = OpFMul %24 %128 %70", 1)
    return assembly


def zero_phase_variant(assembly: str) -> str:
    source_line = "%68 = OpFSub %24 %67 %25"
    if assembly.count(source_line) != 1:
        raise ValueError("SPIR-V coordinate source pattern changed; refusing an unreviewed patch")
    return assembly.replace(source_line, "%68 = OpCopyObject %24 %34", 1)


def main() -> int:
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--bank", type=Path, required=True)
    p.add_argument("--spirv-dis", type=Path, required=True)
    p.add_argument("--spirv-as", type=Path, required=True)
    p.add_argument("--spirv-val", type=Path, required=True)
    p.add_argument("--output-dir", type=Path, required=True)
    p.add_argument("--scale-x", type=float, required=True)
    p.add_argument("--scale-y", type=float, required=True)
    args = p.parse_args()

    original = extract_pixel_module(args.bank)
    args.output_dir.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix="hulk_gamma_spv_") as td:
        td = Path(td)
        source_spv = td / "matched_original.spv"
        source_asm = td / "matched_original.spvasm"
        source_spv.write_bytes(original)
        run_checked([str(args.spirv_dis), "--raw-id", str(source_spv), "-o", str(source_asm)])
        assembly = source_asm.read_text(encoding="utf-8")

        variants = {
            "gamma_floor_after_scale": floor_scaled_variant(assembly, args.scale_x, args.scale_y),
            "gamma_zero_phase": zero_phase_variant(assembly),
        }
        records = []
        for name, source in variants.items():
            asm = args.output_dir / f"{name}.spvasm"
            spv = args.output_dir / f"{name}.spv"
            asm.write_text(source, encoding="utf-8")
            run_checked([str(args.spirv_as), "--preserve-numeric-ids", "--target-env", "spv1.0", str(asm), "-o", str(spv)])
            run_checked([str(args.spirv_val), "--target-env", "vulkan1.2", str(spv)])
            payload = spv.read_bytes()
            records.append({"name": name, "bytes": len(payload), "sha256": sha256(payload), "validated": True})

    report = {
        "schema": 1,
        "source_container_sha256": SOURCE_SHA,
        "source_spirv_sha256": EXPECTED_SPV_SHA,
        "source_spirv_words": EXPECTED_WORDS,
        "scale_x": args.scale_x,
        "scale_y": args.scale_y,
        "variants": records,
        "runtime_integration": "not_performed",
        "visual_differential": "not_performed",
        "warning": "Research-only SPIR-V variants; do not add to the runtime bank without a captured native Vulkan frame comparison.",
    }
    print(json.dumps(report, indent=2, sort_keys=True))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
