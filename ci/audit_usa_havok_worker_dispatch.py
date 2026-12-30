#!/usr/bin/env python3
"""Pin the USA Havok CPU worker loop, dispatch table, task bodies and completion helper.

The input is the already restored/mapped USA PE image. This verifies reverse-
engineering identities only; it does not implement or certify the native
worker scheduler, task handlers, Havok world, or gameplay physics.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import struct
import sys
from pathlib import Path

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

# Subtype -> branch-stub VA. The table stores internal branch stubs, not
# function pointers; the executable BLs in those stubs identify task bodies.
STUBS = (
    0x82530A88, 0x82530AA0, 0x82530BD8, 0x82530AB8, 0x82530AD0,
    0x82530B78, 0x82530AE8, 0x82530B00, 0x82530B18, 0x82530B30,
    0x82530B48, 0x82530B60, 0x82530B90, 0x82530BA8, 0x82530BC0,
)

# subtype, direct BL site, exact USA CPU task body target, body end, full body SHA-256.
# Subtype 2 deliberately has no entry: the source worker returns to queue acquisition.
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
    (11, 0x82530B6C, 0x8253A910, 0x8253AA1C, "739948b502f5e34535a2ef501e94a3508f5bd3a3d5759c29f881a4ff297490dec"),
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


def va_slice(image: bytes, va: int, size: int) -> bytes:
    offset = va - IMAGE_BASE
    if offset < 0 or size < 0 or offset + size > len(image):
        raise AuditError(f"VA range outside mapped image: 0x{va:08X}+{size}")
    return image[offset:offset + size]


def read_word(image: bytes, va: int) -> int:
    return struct.unpack(">I", va_slice(image, va, 4))[0]


def decode_relative_bl(site: int, instruction: int) -> int:
    if instruction >> 26 != 18 or not (instruction & 1) or (instruction & 2):
        raise AuditError(
            f"not a relative PPC BL at 0x{site:08X}: 0x{instruction:08X}"
        )
    displacement = instruction & 0x03FFFFFC
    if displacement & 0x02000000:
        displacement -= 0x04000000
    return site + displacement


def verify_image(image: bytes) -> dict:
    if len(image) != IMAGE_SIZE:
        raise AuditError(f"mapped image size mismatch: {len(image)} != {IMAGE_SIZE}")
    digest = hashlib.sha256(image).hexdigest()
    if digest != IMAGE_SHA256:
        raise AuditError(f"mapped USA SHA-256 mismatch: {digest}")

    worker_start, worker_end, worker_sha = WORKER
    worker_bytes = va_slice(image, worker_start, worker_end-worker_start)
    if hashlib.sha256(worker_bytes).hexdigest() != worker_sha:
        raise AuditError("worker-loop function extent/hash mismatch")

    for va, expected in INSTRUCTIONS.items():
        actual = read_word(image, va)
        if actual != expected:
            raise AuditError(
                f"instruction mismatch at 0x{va:08X}: "
                f"0x{actual:08X} != 0x{expected:08X}"
            )
    if decode_relative_bl(0x825309B4, read_word(image, 0x825309B4)) != 0x828E7EF8:
        raise AuditError("worker queue get-next call target mismatch")

    table = va_slice(image, TABLE_VA, 4*len(STUBS))
    if hashlib.sha256(table).hexdigest() != TABLE_SHA256:
        raise AuditError("worker-loop 15-slot jump-table hash mismatch")
    actual_stubs = struct.unpack(">15I", table)
    if actual_stubs != STUBS:
        raise AuditError("worker-loop 15-slot jump-table entries mismatch")

    if STUBS[2] != 0x82530BD8 or read_word(image, 0x82530BD8) != 0x2F1E0000:
        raise AuditError("subtype-2 no-executor/default stub mismatch")
    if read_word(image, 0x82530BDC) != INSTRUCTIONS[0x82530BDC]:
        raise AuditError("subtype-2 path no longer returns to queue loop")

    checked_tasks = []
    for subtype, callsite, target, end, expected_sha in TASKS:
        actual_target = decode_relative_bl(callsite, read_word(image, callsite))
        if actual_target != target:
            raise AuditError(
                f"subtype {subtype} BL mismatch at 0x{callsite:08X}: "
                f"0x{actual_target:08X} != 0x{target:08X}"
            )
        body = va_slice(image, target, end-target)
        body_sha = hashlib.sha256(body).hexdigest()
        if body_sha != expected_sha:
            raise AuditError(f"subtype {subtype} task-body extent/hash mismatch")
        checked_tasks.append({
            "subtype": subtype,
            "entry": f"0x{target:08X}",
            "end_exclusive": f"0x{end:08X}",
            "bytes": end-target,
            "sha256": body_sha,
        })

    queue_start, queue_end, queue_sha = QUEUE_COMPLETION
    queue_bytes = va_slice(image, queue_start, queue_end-queue_start)
    actual_queue_sha = hashlib.sha256(queue_bytes).hexdigest()
    if actual_queue_sha != queue_sha:
        raise AuditError("common queue completion helper extent/hash mismatch")

    return {
        "format": "Hulk-USA-Havok-Worker-Dispatch-Audit-v1",
        "source": {"mapped_image_sha256": digest, "size_bytes": len(image)},
        "worker_loop": {
            "entry": f"0x{worker_start:08X}",
            "end_exclusive": f"0x{worker_end:08X}",
            "bytes": worker_end-worker_start,
            "sha256": worker_sha,
            "queue_offset": "0x180",
            "queue_get_next": "0x828E7EF8",
            "thread_context_builder": "0x8253DD20",
            "dispatch_table": f"0x{TABLE_VA:08X}",
            "dispatch_slots": len(STUBS),
        },
        "tasks": checked_tasks,
        "subtype_2": {
            "executor": None,
            "stub": f"0x{STUBS[2]:08X}",
            "behavior": "returns to next queue acquisition; no direct CPU executor",
        },
        "queue_completion": {
            "entry": f"0x{queue_start:08X}",
            "end_exclusive": f"0x{queue_end:08X}",
            "bytes": queue_end-queue_start,
            "sha256": actual_queue_sha,
            "finish_callback_offset": "+0x48",
            "job_pop_callback_offset": "+0x44",
            "entry_bytes": 128,
        },
        "verification": {
            "worker_instruction_words": len(INSTRUCTIONS),
            "dispatch_slots": len(STUBS),
            "direct_task_bl_edges": len(TASKS),
            "task_body_hashes": len(checked_tasks),
            "queue_completion_hash": True,
            "all_checks_passed": True,
        },
        "implementation_boundary": {
            "native_worker_loop_integrated": False,
            "all_14_task_bodies_ported": False,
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
