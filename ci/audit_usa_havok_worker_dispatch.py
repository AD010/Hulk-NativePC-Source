#!/usr/bin/env python3
"""Re-fingerprint CP334-340 worker candidate ranges using correct USA PE mapping.

CP377/CP378 retracted prior PPC body hashes and dispatch conclusions because
the original reader treated a decrypted PE file image as a loaded image.
This audit emits corrected source-byte fingerprints only; it does not confirm
worker dispatch semantics, task identities, an ABI, or native gameplay.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import struct
import sys
from pathlib import Path

from hulk_pe_file_image import PEFileImage, PEFormatError

IMAGE_BASE = 0x82000000
IMAGE_SIZE = 21_594_112
IMAGE_SHA256 = "aeb9ff9e6a16f5867b69c0cb626aa8e56d9bd96f820ddd34ab5b25f6faadde29"

WORKER = (
    0x82530990, 0x82530C30,
    "b89660da490b4515d3d11e0b5ad017d2387a1e4dbaf895e51591d75faade19cd",
)
TABLE_VA = 0x82530A4C
TABLE_SHA256 = "de3d1aeee712e134fa6466c1317a8c879ed8730aaa932dcd7d8820a212719609"
QUEUE_COMPLETION = (
    0x828E77E0, 0x828E7B80,
    "11fcab4ba82192a5ae9ce33157d156124513ebed74eba77f7621756f6d9984c4",
)

# Legacy CP335 address leads only. Their dispatch meaning is quarantined
# until each range is re-derived from correctly addressed PE bytes.
STUBS = (
    0x82530A88, 0x82530AA0, 0x82530BD8, 0x82530AB8, 0x82530AD0,
    0x82530B78, 0x82530AE8, 0x82530B00, 0x82530B18, 0x82530B30,
    0x82530B48, 0x82530B60, 0x82530B90, 0x82530BA8, 0x82530BC0,
)

# Legacy CP335 candidate ranges: subtype label, old callsite lead, body start/end,
# and retracted hash from the invalid RVA-direct reader. No semantics are asserted.
TASKS = (
    (0,  0x82530A94, 0x8253CC98, 0x8253D1D0, "84d21475ce2487122e69bb8306c61aa712de083a45960b33acb8ef26c4077a58"),
    (1,  0x82530AAC, 0x8253B5B0, 0x8253B694, "7e1d629d2bfa7145567447970e88d534823db3c209d5312ae00e874ec9baf4d4"),
    (3,  0x82530AC4, 0x8253B3D8, 0x8253B5B0, "893f82ee435e484ecaf8e24b65dc15648a8e7747761e61aeb0cb02ca437d2be3"),
    (4,  0x82530ADC, 0x8253B1B0, 0x8253B3B4, "079fec255284f616ffc6a7e36437b9ef5304cea26eaf5b1a7bb23b90273a65ea"),
    (5,  0x82530B84, 0x8253A820, 0x8253A90C, "3dc4235d34514dea99850fbf7c9b8b4852003bc3cbfebc33df29e043e2943005"),
    (6,  0x82530AF4, 0x8253AE10, 0x8253AFC0, "752dcff32e5a2c46d17055fb067dde52012023df812429f4c4294f08f87936fc"),
    (7,  0x82530B0C, 0x8253AA70, 0x8253AB34, "9e9c6e6535be35f1768749211eec526531658e0049b9e292ca0af7b21883a705"),
    (8,  0x82530B24, 0x8253AB38, 0x8253AC60, "a20bf5cb69d1ec0fad4dd536511a18009b7282d7bcd974f250be252f89530ced"),
    (9,  0x82530B3C, 0x8253AC60, 0x8253AD3C, "b730489ee091a5c957eebaa0061e03f91e3d06a8da7ed1983c6729e88a026bf6"),
    (10, 0x82530B54, 0x8253AD40, 0x8253AE0C, "de339ee006027ba93a480ab01015d4c3bef1546551fd6490f63f75e9e1441e39"),
    (11, 0x82530B6C, 0x8253A910, 0x8253AA1C, "739948b5026f34535a2ef501e94a3508f5bd3a3d5759c29f881a4ff297490dec"),
    (12, 0x82530B9C, 0x8253A3C8, 0x8253A7A8, "f1eb267b106807ab5c4e7e50de7fc5479adfccd6d1c02f1022a0608e0e4f49db"),
    (13, 0x82530BB4, 0x82539B08, 0x8253A00C, "c4be454b041c66ef4ea812da52a77eed7d2e5b6468b1108143ac7659d861f837"),
    (14, 0x82530BCC, 0x82539670, 0x82539850, "c5fa86bdbeedfdae8721559401783a4159ed5329df34e4bc30a2cabbfe0167f5"),
)

INSTRUCTIONS = {
    0x82530990: 0x7D8802A6,  # worker-loop entry
    0x825309A4: 0x3BBF0180,  # queue = owner + 0x180
    0x825309A8: 0x38A10050,  # stack-local 128-byte job entry at +0x50
    0x825309AC: 0x7FA3EB78,  # r3 = queue
    0x825309B4: 0x483B7545,  # BL 0x828E7EF8 (queue get-next)
    0x82530A28: 0xA1610050,  # load 16-bit job subtype
    0x82530A2C: 0x2B0B000E,  # subtype <= 14
    0x82530A34: 0x3D808253,  # table-base high half
    0x82530A38: 0x398C0A4C,  # table-base low half
    0x82530A3C: 0x5560103A,  # index * 4
    0x82530A40: 0x7C0C002E,  # indexed table load
    0x82530A44: 0x7C0903A6,  # mtctr
    0x82530A48: 0x4E800420,  # bctr
    0x82530BDC: 0x419AFE4C,  # subtype-2/default path loops to queue acquisition
}

class AuditError(ValueError):
    pass


RETRACTED_EVIDENCE_STATUS = "RETRACTED_BY_CP377_CP378"


def va_slice(image: bytes | PEFileImage, va: int, size: int) -> bytes:
    if not isinstance(image, PEFileImage):
        try:
            image = PEFileImage.parse(
                image, expected_base=IMAGE_BASE, expected_machine=0x01F2
            )
        except PEFormatError as exc:
            raise AuditError(str(exc)) from exc
    try:
        return image.read_va(va, size)
    except PEFormatError as exc:
        raise AuditError(str(exc)) from exc


def decode_relative_bl(site: int, instruction: int) -> int:
    if instruction >> 26 != 18 or not (instruction & 1) or (instruction & 2):
        raise AuditError(
            f"not a relative PPC BL at 0x{site:08X}: 0x{instruction:08X}"
        )
    displacement = instruction & 0x03FFFFFC
    if displacement & 0x02000000:
        displacement -= 0x04000000
    return (site + displacement) & 0xFFFFFFFF


def _direct_bl_edges(code: bytes, start_va: int) -> list[dict[str, str]]:
    edges = []
    for offset in range(0, len(code) - 3, 4):
        word = struct.unpack_from(">I", code, offset)[0]
        if word >> 26 != 18 or not (word & 1):
            continue
        displacement = word & 0x03FFFFFC
        if displacement & 0x02000000:
            displacement -= 0x04000000
        target = displacement if (word & 2) else (start_va + offset + displacement)
        edges.append({
            "site": f"0x{start_va + offset:08X}",
            "target": f"0x{target & 0xFFFFFFFF:08X}",
        })
    return edges


def verify_image(image: bytes) -> dict:
    if len(image) != IMAGE_SIZE:
        raise AuditError(
            f"USA PE file-image size mismatch: {len(image)} != {IMAGE_SIZE}"
        )
    digest = hashlib.sha256(image).hexdigest()
    if digest != IMAGE_SHA256:
        raise AuditError(f"USA PE file-image SHA-256 mismatch: {digest}")

    try:
        pe = PEFileImage.parse(
            image, expected_base=IMAGE_BASE, expected_machine=0x01F2
        )
        text = pe.section(".text")
        expected_text = (0x1B2000, 0xBAF523, 0x1A6600, 0xBAF600)
        actual_text = (
            text.virtual_address, text.virtual_size, text.raw_pointer, text.raw_size
        )
        if actual_text != expected_text:
            raise AuditError(
                f"Pinned USA .text raw-section geometry changed: {actual_text!r}"
            )
        loaded = pe.reconstruct_loaded_image()
    except PEFormatError as exc:
        raise AuditError(str(exc)) from exc

    candidate_ranges = [
        {
            "name": "prior_worker_extent",
            "kind": "code",
            "start": WORKER[0],
            "end": WORKER[1],
            "legacy_sha256_retracted": WORKER[2],
        },
        {
            "name": "prior_dispatch_table_extent",
            "kind": "data",
            "start": TABLE_VA,
            "end": TABLE_VA + 4 * len(STUBS),
            "legacy_sha256_retracted": TABLE_SHA256,
        },
    ]
    candidate_ranges.extend(
        {
            "name": f"prior_task_subtype_{subtype}",
            "kind": "code",
            "start": target,
            "end": end,
            "legacy_sha256_retracted": old_hash,
        }
        for subtype, _callsite, target, end, old_hash in TASKS
    )
    candidate_ranges.append({
        "name": "prior_queue_completion_extent",
        "kind": "code",
        "start": QUEUE_COMPLETION[0],
        "end": QUEUE_COMPLETION[1],
        "legacy_sha256_retracted": QUEUE_COMPLETION[2],
    })

    text_start = IMAGE_BASE + text.virtual_address
    text_raw_end = text_start + text.raw_size
    fingerprints = []
    for candidate in candidate_ranges:
        start_va = candidate["start"]
        end_va = candidate["end"]
        if end_va <= start_va or start_va < text_start or end_va > text_raw_end:
            raise AuditError(
                f"{candidate['name']} is not fully contained in file-backed .text"
            )
        code = va_slice(pe, start_va, end_va - start_va)
        edges = (
            _direct_bl_edges(code, start_va)
            if candidate["kind"] == "code"
            else []
        )
        fingerprints.append({
            "candidate": candidate["name"],
            "kind": candidate["kind"],
            "start": f"0x{start_va:08X}",
            "end_exclusive": f"0x{end_va:08X}",
            "bytes": end_va - start_va,
            "corrected_file_offset": f"0x{pe.file_offset(start_va, end_va-start_va):X}",
            "corrected_sha256": hashlib.sha256(code).hexdigest(),
            "direct_bl_edges": edges,
            "direct_bl_edge_count": len(edges),
            "legacy_sha256_retracted": candidate["legacy_sha256_retracted"],
            "semantic_status": "UNVERIFIED_REVALIDATION_REQUIRED",
        })

    return {
        "format": "Hulk-USA-Havok-Worker-Dispatch-Audit-v2",
        "source": {
            "pe_file_image_sha256": digest,
            "pe_file_image_size_bytes": len(image),
            "image_base": f"0x{pe.image_base:08X}",
            "size_of_image": f"0x{pe.size_of_image:X}",
            "source_layout": "decrypted_pe_file_image",
            "reconstructed_loaded_image_sha256": hashlib.sha256(loaded).hexdigest(),
            "reconstructed_loaded_image_size_bytes": len(loaded),
            "sections": pe.section_manifest(),
        },
        "retracted_legacy_claims": {
            "status": RETRACTED_EVIDENCE_STATUS,
            "legacy_reader": "file_image[VA - IMAGE_BASE]",
            "reason": (
                "USA .text PointerToRawData 0x1A6600 differs from RVA 0x1B2000; "
                "legacy reads selected the wrong bytes."
            ),
            "quarantined_claims": [
                "worker-loop body identity and hash",
                "15-slot dispatch table and subtype mapping",
                "14 task-body identities and call targets",
                "queue completion helper identity",
                "worker/task ABI and caller-graph conclusions",
            ],
        },
        "corrected_candidate_fingerprints": fingerprints,
        "verification": {
            "status": "REVALIDATION_REQUIRED",
            "pe_file_image_identity": True,
            "section_offset_mapping": True,
            "loaded_image_reconstruction": True,
            "candidate_windows_fingerprinted": len(fingerprints),
            "legacy_dispatch_semantics_confirmed": False,
            "all_checks_passed": False,
        },
        "implementation_boundary": {
            "native_worker_loop_integrated": False,
            "task_bodies_ported": False,
            "native_world_and_solver_verified": False,
            "gameplay_verified": False,
        },
    }


def main(argv=None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--mapped-image", required=True, type=Path)
    parser.add_argument("--output", type=Path)
    args = parser.parse_args(argv)
    try:
        result = verify_image(args.mapped_image.read_bytes())
    except (AuditError, OSError) as exc:
        print(f"FAIL: {exc}", file=sys.stderr)
        return 1
    encoded = json.dumps(result, indent=2, sort_keys=True) + "\n"
    if args.output:
        args.output.parent.mkdir(parents=True, exist_ok=True)
        args.output.write_text(encoded, encoding="utf-8")
    else:
        sys.stdout.write(encoded)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
