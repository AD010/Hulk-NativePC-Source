#!/usr/bin/env python3
"""Compare GAMMA jump-stub metadata with NativePC's pinned mapped USA image.

Instruction bytes are compared only when the GAMMA source XEX SHA-256 equals
the pinned NativePC source XEX SHA-256. If those images differ, this tool emits
a metadata-only compatibility result and explicitly skips branch decoding;
numeric PPC address overlap is not proof that two builds share code.

For compatible images, the tool decodes big-endian PPC unconditional immediate
branches (opcode 18 with LK=0). An edge is accepted only when the decoded
target matches GAMMA metadata. BL/call instructions, bctr veneers, mismatches,
cycles, interiors and missing targets fail closed.

No instruction words or game bytes are written to reports. Codegen TOMLs are
read-only and never changed automatically. Requires the owner's private mapped
image locally; this tool does not download or package it.
"""
from __future__ import annotations

import argparse
import collections
import hashlib
import json
from pathlib import Path
import struct
import sys
import tomllib

from hulk_xex_basefile_image import XEXBasefileImage

from crosswalk_gamma_decomp import FunctionIndex, load_repository_sets
from import_gamma_decomp_archive import (
    EXPECTED_SHA256 as EXPECTED_ARCHIVE_SHA256,
    GAME_CATEGORIES,
    ImportError,
    load_archive,
)

XEX_BASEFILE_SHA256 = "aeb9ff9e6a16f5867b69c0cb626aa8e56d9bd96f820ddd34ab5b25f6faadde29"
# Compatibility aliases for the historical command/API names.
MAPPED_IMAGE_SHA256 = XEX_BASEFILE_SHA256
IMAGE_BASE = 0x82000000
EXPECTED_SIZE_OF_IMAGE = 0x0140E200
MAX_XEX_BASEFILE_BYTES = 128 * 1024 * 1024
MAX_MAPPED_IMAGE_BYTES = MAX_XEX_BASEFILE_BYTES


def decode_immediate_branch_target(va: int, word: int) -> int | None:
    """Return target of PPC b/ba; reject calls bl/bla and every other opcode."""
    if (word >> 26) != 18 or (word & 1):
        return None
    displacement = word & 0x03FFFFFC
    if displacement & 0x02000000:
        displacement -= 0x04000000
    target = displacement if (word & 2) else (va + displacement)
    return target & 0xFFFFFFFF


def read_be32_at(
    image: bytes, image_base: int, address: int, mapped_size: int | None = None
) -> int | None:
    if address < image_base or address & 3:
        return None
    offset = address - image_base
    limit = len(image) if mapped_size is None else min(len(image), mapped_size)
    if offset < 0 or offset + 4 > limit:
        return None
    return struct.unpack_from(">I", image, offset)[0]


def verify_mapped_pe_identity(image: bytes, expected_base: int = IMAGE_BASE) -> int:
    """Compatibility name: validate the XEX guest-layout basefile and return SizeOfImage."""
    basefile = XEXBasefileImage.parse(
        image, expected_base=expected_base, expected_machine=0x01F2
    )
    if len(basefile.data) < basefile.size_of_image:
        raise ValueError("XEX basefile is shorter than PE SizeOfImage")
    return basefile.size_of_image


def load_mapped_image(
    path: Path,
    expected_sha256: str = MAPPED_IMAGE_SHA256,
    expected_base: int = IMAGE_BASE,
) -> tuple[bytes, int]:
    """Compatibility name: authenticate and return the XEX guest-layout basefile.

    The bytes already occupy guest RVA positions. Reconstructing a PE image by
    PointerToRawData would apply a second, incorrect mapping.
    """
    path = path.expanduser().resolve()
    if not path.is_file():
        raise ValueError(f"XEX basefile does not exist: {path}")
    size = path.stat().st_size
    if size < 0x100 or size > MAX_XEX_BASEFILE_BYTES:
        raise ValueError(f"XEX basefile size outside supported bounds: {size} bytes")
    data = path.read_bytes()
    actual = hashlib.sha256(data).hexdigest()
    if actual != expected_sha256.lower():
        raise ValueError(
            f"XEX basefile SHA-256 mismatch: expected {expected_sha256}, got {actual}"
        )
    basefile = XEXBasefileImage.parse(
        data, expected_sha256=expected_sha256, expected_base=expected_base,
        expected_machine=0x01F2,
    )
    if len(basefile.data) < basefile.size_of_image:
        raise ValueError("XEX basefile is shorter than PE SizeOfImage")
    if expected_sha256.lower() == XEX_BASEFILE_SHA256 and basefile.size_of_image != EXPECTED_SIZE_OF_IMAGE:
        raise ValueError(
            f"Pinned USA XEX SizeOfImage mismatch: expected "
            f"{EXPECTED_SIZE_OF_IMAGE:#x}, got {basefile.size_of_image:#x}"
        )
    return basefile.data, basefile.size_of_image

def verify_stub_edges(
    records: list[dict], image: bytes, image_base: int, mapped_size: int
) -> tuple[dict[int, int], dict]:
    verified_edges: dict[int, int] = {}
    outcomes = collections.Counter()
    mismatches = []
    unmapped_examples = []
    stubs = sorted(
        (record for record in records if record["category"] == "jump_stub"),
        key=lambda record: int(record["ppc_address"], 16),
    )
    for record in stubs:
        stub_address = int(record["ppc_address"], 16)
        target_text = record.get("jump_target")
        if not target_text:
            outcomes["missing_claimed_target"] += 1
            continue
        claimed_target = int(target_text, 16)
        word = read_be32_at(image, image_base, stub_address, mapped_size)
        if word is None:
            outcomes["unmapped_or_unaligned_address"] += 1
            if len(unmapped_examples) < 16:
                unmapped_examples.append(f"0x{stub_address:08X}")
            continue
        decoded = decode_immediate_branch_target(stub_address, word)
        if decoded is None:
            outcomes["not_unlinked_immediate_b_branch"] += 1
            continue
        if decoded != claimed_target:
            outcomes["target_mismatch"] += 1
            if len(mismatches) < 64:
                mismatches.append({
                    "stub": f"0x{stub_address:08X}",
                    "claimed_target": f"0x{claimed_target:08X}",
                    "observed_target": f"0x{decoded:08X}",
                })
            continue
        verified_edges[stub_address] = claimed_target
        outcomes["verified"] += 1
    return verified_edges, {
        "gamma_jump_stub_rows": len(stubs),
        "verified_stub_edges": len(verified_edges),
        "outcome_counts": dict(sorted(outcomes.items())),
        "target_mismatch_examples_limited_to_64": mismatches,
        "unmapped_address_examples_limited_to_16": unmapped_examples,
    }


def resolve_verified_chain(
    index: FunctionIndex, verified_edges: dict[int, int],
    start_address: int, max_hops: int = 32,
) -> dict:
    """Follow only instruction-verified unconditional branch edges."""
    if max_hops < 0:
        raise ValueError("max_hops must be non-negative")
    start_address = int(start_address)
    if start_address not in verified_edges:
        location = index.locate(start_address)
        if location["kind"] == "exact":
            entry = location["entry"]
            if entry["category"] != "jump_stub":
                return {"outcome": "terminal_function", "hops": 0, "terminal": entry}
            return {"outcome": "initial_unverified_stub", "hops": 0, "terminal": None}
        return {
            "outcome": "initial_interior" if location["kind"] == "interior" else "initial_absent",
            "hops": 0, "terminal": None,
        }
    seen: set[int] = set()
    current = start_address
    hops = 0
    while True:
        if current in seen:
            return {
                "outcome": "cycle", "hops": hops, "terminal": None,
                "cycle_address": f"0x{current:08X}",
            }
        seen.add(current)
        next_address = verified_edges[current]
        hops += 1
        if hops > max_hops:
            return {"outcome": "max_hops_exceeded", "hops": hops, "terminal": None}
        location = index.locate(next_address)
        if location["kind"] != "exact":
            return {
                "outcome": "interior_target" if location["kind"] == "interior" else "absent_target",
                "hops": hops, "terminal": None,
            }
        entry = location["entry"]
        if entry["category"] != "jump_stub":
            return {"outcome": "terminal_function", "hops": hops, "terminal": entry}
        if next_address not in verified_edges:
            return {"outcome": "unverified_stub_chain_hop", "hops": hops, "terminal": None}
        current = next_address


def _address_of(value: int) -> int:
    if isinstance(value, bool) or not isinstance(value, int) or not 0 <= value <= 0xFFFFFFFF:
        raise ValueError(f"Invalid address value: {value!r}")
    return value


def summarize_repository_sets(records: list[dict], verified_edges: dict[int, int], root: Path) -> dict:
    index = FunctionIndex(records)
    repo_sets = load_repository_sets(root)
    report = {}
    for name in ("missing_funcs_toml", "indirect_funcs_toml"):
        addresses = sorted({_address_of(value) for value in repo_sets[name].values()})
        outcomes = collections.Counter()
        terminal_game: set[int] = set()
        terminal_open: set[int] = set()
        initial_stubs = sum(
            1 for address in addresses
            if index.locate(address)["kind"] == "exact"
            and index.locate(address)["entry"]["category"] == "jump_stub"
        )
        verified_initial = sum(1 for address in addresses if address in verified_edges)
        for address in addresses:
            result = resolve_verified_chain(index, verified_edges, address)
            outcomes[result["outcome"]] += 1
            terminal = result.get("terminal")
            if terminal and terminal["category"] in GAME_CATEGORIES:
                target = int(terminal["ppc_address"], 16)
                terminal_game.add(target)
                if terminal["category"] in ("draft", "open"):
                    terminal_open.add(target)
        report[name] = {
            "address_count": len(addresses),
            "initial_jump_stubs": initial_stubs,
            "verified_initial_jump_stubs": verified_initial,
            "verified_chain_outcome_counts": dict(sorted(outcomes.items())),
            "unique_instruction_proven_terminal_game_targets": len(terminal_game),
            "terminal_draft_or_open_targets": len(terminal_open),
        }
    return report


def _target_lists(index: FunctionIndex, verified_edges: dict[int, int], root: Path) -> dict:
    repo_sets = load_repository_sets(root)
    output = {}
    for name in ("missing_funcs_toml", "indirect_funcs_toml"):
        targets = set()
        for value in repo_sets[name].values():
            result = resolve_verified_chain(index, verified_edges, _address_of(value))
            terminal = result.get("terminal")
            if terminal and terminal["category"] in GAME_CATEGORIES:
                targets.add(terminal["ppc_address"])
        output[name] = sorted(targets)
    return output


def source_image_compatibility(source: dict) -> dict:
    """Return whether GAMMA metadata and the mapped NativePC image share a source XEX."""
    gamma_hash = str(source.get("gamma_source_xex_sha256", "")).strip().lower()
    native_hash = str(source.get("pinned_nativepc_xex_sha256", "")).strip().lower()
    hexadecimal = set("0123456789abcdef")
    gamma_valid = len(gamma_hash) == 64 and set(gamma_hash) <= hexadecimal
    native_valid = len(native_hash) == 64 and set(native_hash) <= hexadecimal
    compatible = gamma_valid and native_valid and gamma_hash == native_hash
    if compatible:
        reason = None
        status = "compatible_source_xex"
    elif not gamma_valid or not native_valid:
        reason = "required_source_xex_sha256_missing_or_invalid"
        status = "skipped_missing_or_invalid_source_hash"
    else:
        reason = "gamma_and_nativepc_source_xex_sha256_differ"
        status = "skipped_incompatible_source_image"
    return {
        "compatible": bool(compatible),
        "status": status,
        "reason": reason,
        "gamma_source_xex_sha256": gamma_hash or None,
        "pinned_nativepc_xex_sha256": native_hash or None,
        "instruction_comparison_permitted": bool(compatible),
    }


def run_verification(
    archive_path: Path, image_path: Path, root: Path,
    expected_archive_sha256: str = EXPECTED_ARCHIVE_SHA256,
    expected_image_sha256: str = MAPPED_IMAGE_SHA256,
    image_base: int = IMAGE_BASE,
) -> dict:
    archive = load_archive(archive_path, expected_archive_sha256)
    image, mapped_size = load_mapped_image(image_path, expected_image_sha256, image_base)
    compatibility = source_image_compatibility(archive["source"])
    source_report = {
        **archive["source"],
        "xex_basefile_sha256": expected_image_sha256.lower(),
        # Legacy names retained for existing metadata consumers; the bytes are
        # not a PE raw-file image and have not been reconstructed from raw sections.
        "pe_file_image_sha256": expected_image_sha256.lower(),
        "guest_basefile_sha256": hashlib.sha256(image).hexdigest(),
        "mapped_image_base": f"0x{image_base:08X}",
        "guest_basefile_size_bytes": len(image),
        "reconstructed_loaded_image_sha256": hashlib.sha256(image).hexdigest(),
        "reconstructed_loaded_image_size_bytes": len(image),
        "pe_size_of_image": mapped_size,
        "guest_addressing": "decompressed_xex_basefile[VA - LoadAddress]",
        "source_layout": "decompressed_xex_basefile_guest_rva_layout",
    }
    if not compatibility["compatible"]:
        jump_stub_rows = sum(
            1 for record in archive["functions"]
            if record["category"] == "jump_stub"
        )
        summary = {
            "verification_status": compatibility["status"],
            "reason": compatibility["reason"],
            "gamma_jump_stub_rows": jump_stub_rows,
            "verified_stub_edges": None,
            "instruction_comparison_performed": False,
            "outcome_counts": {},
        }
        return {
            "format": "hulk-gamma-verified-stub-targets-v3",
            "source": source_report,
            "source_compatibility": compatibility,
            "stub_verification": summary,
            "repository_sets_on_verified_edges": None,
            "verified_unique_terminal_targets": {
                "status": "not_evaluated",
                "note": (
                    "GAMMA and NativePC source XEX hashes differ. Function addresses "
                    "are metadata leads only; no cross-image PPC branch chain was decoded."
                ),
                "sets": None,
            },
            "policy": {
                "auto_edits_codegen_lists": False,
                "no_instruction_words_in_report": True,
                "only_unlinked_immediate_b_edges": True,
                "note": (
                    "Instruction-level stub verification is skipped until the GAMMA "
                    "and NativePC source XEX SHA-256 values match."
                ),
            },
        }

    edges, summary = verify_stub_edges(archive["functions"], image, image_base, mapped_size)
    summary["verification_status"] = "verified_compatible_source_image"
    summary["instruction_comparison_performed"] = True
    index = FunctionIndex(archive["functions"])
    return {
        "format": "hulk-gamma-verified-stub-targets-v3",
        "source": source_report,
        "source_compatibility": compatibility,
        "stub_verification": summary,
        "repository_sets_on_verified_edges": summarize_repository_sets(
            archive["functions"], edges, root
        ),
        "verified_unique_terminal_targets": {
            "status": "verified_compatible_source_image",
            "note": "Only terminal game targets reached through verified unconditional branch edges.",
            "sets": _target_lists(index, edges, root),
        },
        "policy": {
            "auto_edits_codegen_lists": False,
            "no_instruction_words_in_report": True,
            "only_unlinked_immediate_b_edges": True,
            "note": (
                "Only unconditional b/ba edges matching GAMMA's jump_target are followed. "
                "bl/bla calls, bctr veneers, mismatches and unverified hops are excluded."
            ),
        },
    }


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("archive", type=Path, help="SHA-pinned GAMMA metadata ZIP")
    parser.add_argument("--xex-basefile", "--mapped-image", dest="xex_basefile", type=Path, required=True,
                        help="Owner-local SHA-pinned decompressed USA XEX guest-layout basefile")
    parser.add_argument("--root", type=Path, default=Path(__file__).resolve().parents[1])
    parser.add_argument("--expected-archive-sha256", default=EXPECTED_ARCHIVE_SHA256)
    parser.add_argument("--expected-image-sha256", default=MAPPED_IMAGE_SHA256)
    parser.add_argument("--image-base", type=lambda value: int(value, 16), default=IMAGE_BASE)
    parser.add_argument("--json-out", type=Path)
    parser.add_argument("--replace", action="store_true")
    args = parser.parse_args(argv)
    try:
        report = run_verification(
            args.archive, args.xex_basefile, args.root,
            args.expected_archive_sha256, args.expected_image_sha256, args.image_base,
        )
        if args.json_out:
            output = args.json_out.expanduser().resolve()
            if output in {
                args.archive.expanduser().resolve(),
                args.xex_basefile.expanduser().resolve(),
            }:
                raise ValueError("JSON output must not overwrite input archive or mapped image")
            if output.exists() and not args.replace:
                raise FileExistsError(f"{output} exists; pass --replace")
            output.parent.mkdir(parents=True, exist_ok=True)
            output.write_text(
                json.dumps(report, indent=2, ensure_ascii=False) + "\n", encoding="utf-8"
            )
            print(f"json_out={output}")
        summary = {
            key: value for key, value in report.items()
            if key != "verified_unique_terminal_targets"
        }
        print(json.dumps(summary, indent=2, ensure_ascii=False))
        return 0
    except (OSError, ValueError, ImportError, struct.error, tomllib.TOMLDecodeError) as exc:
        print(f"error: {exc}", file=sys.stderr)
        return 2


if __name__ == "__main__":
    raise SystemExit(main())
