#!/usr/bin/env python3
"""USA Havok worker/source-window audit in the decompressed XEX basefile.

XEX guest PCs and data VAs are read at VA - LoadAddress. PE PointerToRawData is
retained only as section metadata and is not used to read runtime instructions.
This tool emits byte-backed candidates and PData/xref relationships; it does
not certify a Havok ABI, scheduler implementation, task semantics or physics.
"""
from __future__ import annotations

import argparse
import bisect
import hashlib
import json
import struct
from importlib.metadata import PackageNotFoundError, version
from pathlib import Path

from capstone import (
    CS_ARCH_PPC,
    CS_GRP_CALL,
    CS_GRP_JUMP,
    CS_GRP_RET,
    CS_MODE_32,
    CS_MODE_BIG_ENDIAN,
    Cs,
)

from hulk_xex_basefile_image import XEXBasefileImage, XEXBasefileError

IMAGE_BASE = 0x82000000
IMAGE_SIZE = 21_594_112
IMAGE_SHA256 = "aeb9ff9e6a16f5867b69c0cb626aa8e56d9bd96f820ddd34ab5b25f6faadde29"
MACHINE = 0x01F2
EXPECTED_TEXT = (0x1B2000, 0xBAF523, 0x1A6600, 0xBAF600)
EXPECTED_PDATA_FUNCTIONS = 31053
EXPECTED_CAPSTONE_VERSION = "5.0.9"
EXPECTED_CAPSTONE = "5.0.9"

# Historical CP335/336/340 addresses only. Names deliberately describe where
# an address came from, not a function's proven identity or semantic role.
FUNCTION_LEADS = (
    ("cp335_worker_entry_lead", 0x82530990),
    ("cp336_context_constructor_lead", 0x8253DD20),
    ("cp336_row_allocator_lead", 0x824CF810),
    ("cp336_row_deallocator_lead", 0x824CF8E8),
    ("cp335_task_body_00_lead", 0x8253CC98),
    ("cp335_task_body_01_lead", 0x8253B5B0),
    ("cp335_task_body_03_lead", 0x8253B3D8),
    ("cp335_task_body_04_lead", 0x8253B1B0),
    ("cp335_task_body_05_lead", 0x8253A820),
    ("cp335_task_body_06_lead", 0x8253AE10),
    ("cp335_task_body_07_lead", 0x8253AA70),
    ("cp335_task_body_08_lead", 0x8253AB38),
    ("cp335_task_body_09_lead", 0x8253AC60),
    ("cp335_task_body_10_lead", 0x8253AD40),
    ("cp335_task_body_11_lead", 0x8253A910),
    ("cp335_task_body_12_lead", 0x8253A3C8),
    ("cp335_task_body_13_lead", 0x82539B08),
    ("cp335_task_body_14_lead", 0x82539670),
    ("cp340_queue_completion_lead", 0x828E77E0),
    ("cp334_job_pop_callback_lead", 0x8253D868),
    ("cp341_finish_job_callback_lead", 0x8253DF88),
    # CP94/CP95 VM instance constructor/query address leads are read from the
    # authenticated XEX basefile. Their semantic labels remain unassigned until
    # corrected caller/dataflow and object-layout audits are complete.
    ("cp94_owner_slot_initializer_lead", 0x826B3A10),
    ("cp94_scope_identifier_lead", 0x826BBDB0),
    ("cp94_bound_instance_constructor_lead", 0x826BC9F8),
    ("cp94_relative_instance_constructor_lead", 0x826BCA68),
    ("cp95_type_equality_lead", 0x826BC068),
    ("cp95_original_instance_formatter_lead", 0x826BBFF8),
    ("cp95_path_identifier_lead", 0x826BC488),
    ("cp95_metadata_size_lead", 0x826BC378),
    ("cp95_metadata_identity_lead", 0x826BC380),
    ("cp95_name_identity_lead", 0x826BC3D0),
    ("cp95_type_tag_lead", 0x826BC3E0),
    ("cp95_instance_query_caller_lead", 0x821B4728),
    ("cp95_context_resolver_caller_lead", 0x821B47EC),
    ("cp95_context_resolver_target_lead", 0x821B3768),
    # CP353 shared 128-byte record-transform helper and selector-1 caller.
    ("cp353_record_transform_helper_lead", 0x8252CD00),
    ("cp353_selector_one_task_caller_lead", 0x8253B5B0),
)

DATA_LEADS = (
    ("cp335_dispatch_table_candidate", 0x82530A4C, 15 * 4),
    ("cp334_job_pop_dispatch_table_candidate", 0x8253D8D8, 15 * 4),
    ("cp353_nested_type_dispatch_table_candidate", 0x8252CE00, 10 * 4),
    ("cp94_constructor_literal_references_candidate", 0x820E60B0, 2 * 4),
    ("cp95_ea_instance_vtable_candidate", 0x82072898, 12 * 4),
)

# CP372 object-copy/copy-primitive address leads. The old PE-raw-view byte
# hashes/caller counts are superseded; these are fresh XEX-basefile guest reads.
# Object-copy semantic roles and caller ABI remain unassigned pending review.
COPY_PIPELINE_WINDOWS = (
    ("cp372_object_copy_helper_candidate", 0x8290E270, 0x120),
    ("cp372_nested_copy_primitive_window", 0x82737FD0, 0x500),
)

DIRECT_CALL_TARGETS = (
    ("cp372_object_copy_helper_target", 0x8290E270),
    ("cp372_nested_copy_primitive_target", 0x82737FD0),
    ("cp94_bound_instance_constructor_target", 0x826BC9F8),
    ("cp94_relative_instance_constructor_target", 0x826BCA68),
    ("cp95_original_instance_formatter_target", 0x826BBFF8),
    ("cp95_type_equality_target", 0x826BC068),
    ("cp353_record_transform_helper_target", 0x8252CD00),
    ("cp340_queue_trace_wrapper_target", 0x828E77E0),
)


class AuditError(ValueError):
    pass


def parse_pdata(pe: XEXBasefileImage) -> tuple[list[dict[str, int]], dict[str, object]]:
    section = pe.section(".pdata")
    extent = section.file_backed_extent
    if not extent or extent % 8:
        raise AuditError("USA .pdata XEX-basefile extent is not a non-empty 8-byte record array")
    raw = pe.read_va(pe.image_base + section.virtual_address, extent)
    rows: list[dict[str, int]] = []
    used = 0
    terminated = False
    for offset in range(0, len(raw), 8):
        start, packed = struct.unpack_from(">II", raw, offset)
        if start == 0 and packed == 0:
            terminated = True
            used = offset
            if any(raw[offset:]):
                raise AuditError("Non-zero USA .pdata bytes after terminator")
            break
        if not start or not packed or start & 3:
            raise AuditError(f"Invalid USA .pdata record at file-backed section offset 0x{offset:X}")
        length_words = (packed >> 8) & 0x003FFFFF
        prolog_words = packed & 0xFF
        if not length_words or prolog_words > length_words:
            raise AuditError(f"Invalid USA .pdata size/prolog at offset 0x{offset:X}")
        end = start + length_words * 4
        if end > 0x1_0000_0000 or end <= start:
            raise AuditError("USA .pdata function extent overflows 32-bit VA")
        rows.append({
            "start": start,
            "end": end,
            "length_words": length_words,
            "prolog_words": prolog_words,
            "flags": packed >> 30,
        })
        used = offset + 8
    if not rows:
        raise AuditError("USA .pdata contains no function intervals")
    rows.sort(key=lambda row: row["start"])
    for previous, current in zip(rows, rows[1:]):
        if current["start"] < previous["end"]:
            raise AuditError("Overlapping USA .pdata intervals")
    return rows, {
        "rva": f"0x{section.virtual_address:X}",
        "virtual_size": f"0x{section.virtual_size:X}",
        "raw_pointer": f"0x{section.raw_pointer:X}",
        "raw_size": section.raw_size,
        "xex_basefile_bytes": extent,
        "records_used_bytes": used,
        "terminated": terminated,
        "function_count": len(rows),
        "xex_basefile_sha256": hashlib.sha256(raw).hexdigest(),
        "records_sha256": hashlib.sha256(raw[:used]).hexdigest(),
    }


def pdata_owner(rows: list[dict[str, int]], va: int) -> dict[str, int] | None:
    starts = [row["start"] for row in rows]
    index = bisect.bisect_right(starts, va) - 1
    if index < 0 or va >= rows[index]["end"]:
        return None
    return rows[index]


def owner_label(row: dict[str, int] | None) -> str | None:
    if row is None:
        return None
    return f"0x{row['start']:08X}..0x{row['end']:08X}"


def basefile_offset_fields(offset: int) -> dict[str, str]:
    value = f"0x{offset:X}"
    # Legacy JSON key retained for compatibility; both values are XEX
    # basefile offsets (VA - LoadAddress), never PE PointerToRawData offsets.
    return {"basefile_offset": value, "file_offset": value}


def decode_direct_branch(pc: int, word: int) -> dict[str, object] | None:
    opcode = word >> 26
    if opcode == 18:
        displacement = word & 0x03FFFFFC
        if displacement & 0x02000000:
            displacement -= 0x04000000
        target = displacement if word & 2 else pc + displacement
        return {
            "form": "I",
            "target": target & 0xFFFFFFFF,
            "link": bool(word & 1),
            "absolute": bool(word & 2),
            "conditional": False,
        }
    if opcode == 16:
        displacement = word & 0x0000FFFC
        if displacement & 0x00008000:
            displacement -= 0x00010000
        target = displacement if word & 2 else pc + displacement
        return {
            "form": "B",
            "target": target & 0xFFFFFFFF,
            "link": bool(word & 1),
            "absolute": bool(word & 2),
            "conditional": True,
        }
    return None


def disassemble_window(pe: XEXBasefileImage, rows: list[dict[str, int]],
                       start: int, end: int, decoder: Cs) -> dict[str, object]:
    if end <= start or (end - start) % 4:
        raise AuditError(f"Invalid PPC function extent: 0x{start:08X}..0x{end:08X}")
    code = pe.read_va(start, end - start)
    basefile_offset = pe.basefile_offset(start, len(code))
    decoded = {
        item.address: item
        for item in decoder.disasm(code, start)
    }
    instructions = []
    calls = []
    direct_branches = []
    indirect_transfers = []
    returns = []
    undecoded = 0

    for offset in range(0, len(code), 4):
        pc = start + offset
        word = struct.unpack_from(">I", code, offset)[0]
        item = decoded.get(pc)
        if item is None or item.size != 4:
            undecoded += 1
            mnemonic = ".long"
            operands = f"0x{word:08X}"
            groups: list[int] = []
            size = 4
        else:
            mnemonic = item.mnemonic.lower()
            operands = item.op_str
            groups = list(item.groups)
            size = item.size
        branch = decode_direct_branch(pc, word)
        row: dict[str, object] = {
            "va": f"0x{pc:08X}",
            **basefile_offset_fields(basefile_offset + offset),
            "word": f"0x{word:08X}",
            "mnemonic": mnemonic,
            "operands": operands,
            "size": size,
            "decoded": item is not None and item.size == 4,
        }
        if branch is not None:
            target = int(branch["target"])
            branch_row = dict(branch)
            branch_row["target"] = f"0x{target:08X}"
            branch_row["site"] = f"0x{pc:08X}"
            branch_row["target_pdata_owner"] = owner_label(pdata_owner(rows, target))
            row["direct_branch"] = branch_row
            direct_branches.append(branch_row)
        is_call = CS_GRP_CALL in groups or bool(branch and branch["link"])
        is_jump = CS_GRP_JUMP in groups or branch is not None
        is_return = CS_GRP_RET in groups or mnemonic == "blr"
        is_indirect = mnemonic in {
            "bctr", "bctrl", "bcctr", "bcctrl",
            "bclr", "bclrl", "blr", "blrl", "rfid", "rfi",
        }
        row["is_call"] = is_call
        row["is_jump"] = is_jump
        row["is_return"] = is_return
        row["is_indirect_transfer"] = is_indirect
        if is_call:
            calls.append(f"0x{pc:08X}")
        if is_return:
            returns.append(f"0x{pc:08X}")
        if is_indirect:
            indirect_transfers.append({
                "site": f"0x{pc:08X}",
                "word": f"0x{word:08X}",
                "mnemonic": mnemonic,
                "operands": operands,
            })
        instructions.append(row)

    return {
        "start": f"0x{start:08X}",
        "end_exclusive": f"0x{end:08X}",
        "bytes": len(code),
        **basefile_offset_fields(basefile_offset),
        "code_sha256": hashlib.sha256(code).hexdigest(),
        "instruction_count": len(instructions),
        "decoded_instruction_count": len(instructions) - undecoded,
        "undecoded_word_count": undecoded,
        "call_sites": calls,
        "return_sites": returns,
        "direct_branch_edges": direct_branches,
        "indirect_control_transfers": indirect_transfers,
        "instructions": instructions,
    }


def scan_direct_bl_callers(
    pe: XEXBasefileImage, rows: list[dict[str, int]], target: int
) -> list[dict[str, object]]:
    """Rescan every file-backed .text instruction for relative PPC I-form BL."""
    section = pe.section(".text")
    start = pe.image_base + section.virtual_address
    raw = pe.read_va(start, section.file_backed_extent)
    callers: list[dict[str, object]] = []
    for offset in range(0, len(raw) - 3, 4):
        pc = start + offset
        word = struct.unpack_from(">I", raw, offset)[0]
        branch = decode_direct_branch(pc, word)
        if branch is None or branch["form"] != "I" or not branch["link"] or branch["absolute"]:
            continue
        if branch["target"] != target:
            continue
        owner = pdata_owner(rows, pc)
        callers.append({
            "site": f"0x{pc:08X}",
            **basefile_offset_fields(pe.basefile_offset(pc, 4)),
            "word": f"0x{word:08X}",
            "target": f"0x{target:08X}",
            "pdata_owner": owner_label(owner),
            "offset_from_pdata_owner": (
                None if owner is None else f"0x{pc - owner['start']:X}"
            ),
            "semantic_role": "UNASSIGNED",
        })
    return callers


def read_candidate_code_window(
    pe: XEXBasefileImage, rows: list[dict[str, int]], decoder: Cs,
    label: str, va: int, size: int,
) -> dict[str, object]:
    """Fresh PPC disassembly of a section-backed lead window, not a function claim."""
    offset = pe.basefile_offset(va, size)
    section = next((
        item for item in pe.sections
        if item.virtual_address <= va - pe.image_base
        and va - pe.image_base + size <= item.virtual_address + item.mapped_extent
    ), None)
    if section is None or section.name != ".text":
        raise AuditError(f"candidate code window is not backed by .text: {label}")
    owner = pdata_owner(rows, va)
    text_end = pe.image_base + section.virtual_address + section.file_backed_extent
    if owner is not None:
        if va + size > owner["end"]:
            raise AuditError(
                f"candidate code window crosses its PData owner boundary: {label} "
                f"0x{va:08X}+0x{size:X} > 0x{owner['end']:08X}"
            )
        owner_end = owner["end"]
    else:
        next_starts = [row["start"] for row in rows if row["start"] > va]
        owner_end = min(next_starts[0] if next_starts else text_end, text_end)
        if va + size > owner_end:
            raise AuditError(
                f"unowned candidate window crosses the next PData/.text boundary: {label}"
            )
    return {
        "label": label,
        "va": f"0x{va:08X}",
        **basefile_offset_fields(offset),
        "bytes": size,
        "section": section.name,
        "pdata_owner": owner_label(owner),
        "function_window_end": f"0x{owner_end:08X}",
        "disassembly": disassemble_window(pe, rows, va, va + size, decoder),
        "semantic_role": "UNASSIGNED",
    }


def read_candidate_lead(
    pe: XEXBasefileImage, rows: list[dict[str, int]], label: str, va: int
) -> dict[str, object]:
    """Read one guest-VA lead from XEX basefile[VA - LoadAddress] and its PData owner."""
    offset = pe.basefile_offset(va, 4)
    word = struct.unpack_from(">I", pe.data, offset)[0]
    section = next((
        item for item in pe.sections
        if item.virtual_address <= va - pe.image_base
        and va - pe.image_base + 4 <= item.virtual_address + item.mapped_extent
    ), None)
    if section is None or section.name != ".text":
        raise AuditError(f"candidate lead is not in .text: {label} 0x{va:08X}")
    owner = pdata_owner(rows, va)
    return {
        "label": label,
        "va": f"0x{va:08X}",
        **basefile_offset_fields(offset),
        "word": f"0x{word:08X}",
        "section": section.name,
        "pdata_owner": owner_label(owner),
        "offset_from_pdata_owner": (
            None if owner is None else f"0x{va - owner['start']:X}"
        ),
        "semantic_role": "UNASSIGNED",
    }


def read_candidate_data(
    pe: XEXBasefileImage, rows: list[dict[str, int]], label: str, va: int, size: int
) -> dict[str, object]:
    """Read a data candidate from XEX basefile[VA - LoadAddress]; PE raw offsets are metadata only."""
    offset = pe.basefile_offset(va, size)
    payload = pe.data[offset:offset + size]
    if len(payload) != size or size % 4:
        raise AuditError(f"invalid candidate data window: {label}")
    section = next((
        item for item in pe.sections
        if item.virtual_address <= va - pe.image_base
        and va - pe.image_base + size <= item.virtual_address + item.mapped_extent
    ), None)
    if section is None:
        raise AuditError(f"candidate data window is outside a PE section: {label}")
    words = struct.unpack(">" + "I" * (size // 4), payload)
    return {
        "label": label,
        "va": f"0x{va:08X}",
        **basefile_offset_fields(offset),
        "section": section.name,
        "bytes": size,
        "sha256": hashlib.sha256(payload).hexdigest(),
        "words": [f"0x{word:08X}" for word in words],
        "pdata_owner": owner_label(pdata_owner(rows, va)),
        "semantic_role": "UNASSIGNED",
    }


def audit(path: Path) -> dict[str, object]:
    raw = path.read_bytes()
    digest = hashlib.sha256(raw).hexdigest()
    if digest != IMAGE_SHA256:
        raise AuditError(f"USA XEX basefile SHA-256 mismatch: {digest}")
    if len(raw) != IMAGE_SIZE:
        raise AuditError(f"USA PE file-image size mismatch: {len(raw)} != {IMAGE_SIZE}")
    try:
        pe = XEXBasefileImage.parse(raw, expected_base=IMAGE_BASE, expected_machine=MACHINE)
        text = pe.section(".text")
        geometry = (text.virtual_address, text.virtual_size, text.raw_pointer, text.raw_size)
        if geometry != EXPECTED_TEXT:
            raise AuditError("Pinned USA .text section geometry changed")
        pdata_rows, pdata = parse_pdata(pe)
        if len(pdata_rows) != EXPECTED_PDATA_FUNCTIONS:
            raise AuditError(
                f"USA .pdata count changed: {len(pdata_rows)} != {EXPECTED_PDATA_FUNCTIONS}"
            )
    except XEXBasefileError as exc:
        raise AuditError(str(exc)) from exc

    try:
        installed_capstone = version("capstone")
    except PackageNotFoundError as exc:
        raise AuditError("Capstone distribution metadata is unavailable") from exc
    if installed_capstone != EXPECTED_CAPSTONE_VERSION:
        raise AuditError(
            f"Capstone version mismatch: expected {EXPECTED_CAPSTONE_VERSION}, "
            f"got {installed_capstone}"
        )
    decoder = Cs(CS_ARCH_PPC, CS_MODE_32 | CS_MODE_BIG_ENDIAN)
    decoder.detail = True

    candidate_rows = []
    owner_ranges: dict[tuple[int, int], list[dict[str, object]]] = {}
    for label, va in FUNCTION_LEADS:
        try:
            lead = read_candidate_lead(pe, pdata_rows, label, va)
        except XEXBasefileError as exc:
            raise AuditError(f"Candidate lead is outside XEX basefile: {label} 0x{va:08X}") from exc
        candidate_rows.append(lead)
        owner = pdata_owner(pdata_rows, va)
        if owner is not None:
            owner_ranges.setdefault((owner["start"], owner["end"]), []).append(lead)

    windows = [
        {
            "pdata_owner": f"0x{start:08X}..0x{end:08X}",
            "leads": aliases,
            "disassembly": disassemble_window(pe, pdata_rows, start, end, decoder),
        }
        for (start, end), aliases in sorted(owner_ranges.items())
    ]

    data_ranges = [
        read_candidate_data(pe, pdata_rows, label, va, size)
        for label, va, size in DATA_LEADS
    ]
    code_windows = [
        read_candidate_code_window(pe,pdata_rows,decoder,label,va,size)
        for label,va,size in COPY_PIPELINE_WINDOWS
    ]
    direct_callers = []
    for label,target in DIRECT_CALL_TARGETS:
        callers=scan_direct_bl_callers(pe,pdata_rows,target)
        direct_callers.append({
            "label":label,
            "target":f"0x{target:08X}",
            "count":len(callers),
            "unique_pdata_owners":len({
                item["pdata_owner"] for item in callers if item["pdata_owner"] is not None
            }),
            "callers":callers,
            "semantic_role":"UNASSIGNED",
        })

    return {
        "schema": "hulk_usa_havok_worker_candidate_reaudit_v2",
        "status": "STATIC_XEX_BASEFILE_CANDIDATE_DISASSEMBLY",
        "source": {
            "xex_basefile_sha256": digest,
            "pe_file_image_sha256": digest,  # Legacy field name; bytes are the decompressed XEX basefile.
            "size_bytes": len(raw),
            "image_base": f"0x{IMAGE_BASE:08X}",
            "machine": f"0x{MACHINE:04X}",
            "guest_addressing": "decompressed_xex_basefile[VA-LoadAddress]",
            "text_geometry": {
                "rva": f"0x{text.virtual_address:X}",
                "virtual_size": f"0x{text.virtual_size:X}",
                "raw_pointer": f"0x{text.raw_pointer:X}",
                "raw_size": f"0x{text.raw_size:X}",
            },
            "pdata": pdata,
        },
        "candidate_count": len(candidate_rows),
        "candidates": candidate_rows,
        "candidate_function_windows": windows,
        "candidate_data_windows": data_ranges,
        "candidate_code_windows": code_windows,
        "candidate_direct_call_targets": direct_callers,
        "offset_semantics": {
            "basefile_offset": "decompressed_xex_basefile[guest_VA - LoadAddress]",
            "file_offset_legacy_alias": "same basefile offset; not PE PointerToRawData",
        },
        "addressing_evidence": {
            "guest_addressing": "decompressed_xex_basefile[VA-LoadAddress]",
            "address_model_authority": "CP401",
            "cp398_cp399_pe_raw_pointer_interpretation_superseded": True,
            "candidate_semantic_roles_assigned": False,
            "reason": "The XEX Basic loader decompresses directly into guest memory at LoadAddress; PE section PointerToRawData is retained as metadata and is not a second runtime byte mapping."
        },
        "unverified_evidence": {
            "cp372_object_copy_pipeline_semantics": True,
            "cp94_vm_instance_constructor_semantics": True,
            "cp95_vm_instance_query_semantics": True,
            "cp353_havok_record_transform_semantics": True,
            "cp335_336_340_task_handler_transitive_semantics": True
        },
        "implementation_boundary": {
            "havok_worker_runtime_integrated": False,
            "cp372_copy_helper_semantics_admitted": False,
            "cp372_copy_caller_abi_admitted": False,
            "cp94_instance_constructor_abi_admitted": False,
            "cp95_instance_query_abi_admitted": False,
            "cp353_record_transform_semantics_admitted": False,
            "task_handler_semantics_source_admitted": False,
            "native_physics_behavior_verified": False,
            "gameplay_verified": False,
        },
    }


def main(argv=None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--xex-basefile", "--pe-file-image", dest="xex_basefile", type=Path, required=True)
    parser.add_argument("--json-out", type=Path, required=True)
    args = parser.parse_args(argv)
    try:
        report = audit(args.xex_basefile)
    except (AuditError, OSError, XEXBasefileError) as exc:
        print(f"FAIL: {exc}")
        return 1
    args.json_out.parent.mkdir(parents=True, exist_ok=True)
    args.json_out.write_text(json.dumps(report, indent=2, sort_keys=True) + "\n", encoding="utf-8")
    print(json.dumps({
        "status": report["status"],
        "xex_basefile_sha256": digest if (digest := report["source"]["xex_basefile_sha256"]) else "",
        "pdata_functions": pdata["function_count"] if (pdata := report["source"]["pdata"]) else 0,
        "candidate_leads": report["candidate_count"],
        "candidate_windows": len(report["candidate_function_windows"]),
        "disassembled_instructions": sum(
            window["disassembly"]["instruction_count"]
            for window in report["candidate_function_windows"]
        ),
        "semantic_roles_assigned": sum(
            candidate["semantic_role"] != "UNASSIGNED"
            for candidate in report["candidates"]
        ),
    }, indent=2))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
