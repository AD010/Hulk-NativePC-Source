#!/usr/bin/env python3
"""Verify candidate TU1 guest PCs in the decrypted USA PE file image.

All guest VA reads use PEFileImage's section-aware PointerToRawData mapping.
The decompressed XEX basefile is not a loaded image; RVA-direct reads are invalid.
"""
from __future__ import annotations

import argparse
import hashlib
import json
from pathlib import Path
import re
import struct
import tomllib

from hulk_pe_file_image import PEFileImage, PEFormatError
import patch_hulk_tu1_water_origin as origin
import patch_hulk_tu1_water_trajectory as trajectory
import patch_hulk_tu1_water_exit as water_exit
import patch_hulk_tu1_ledge_region as ledge

USA_PE_SHA256 = "aeb9ff9e6a16f5867b69c0cb626aa8e56d9bd96f820ddd34ab5b25f6faadde29"
IMAGE_BASE = 0x82000000
MACHINE = 0x01F2
EXPECTED_TEXT = (0x1B2000, 0xBAF523, 0x1A6600, 0xBAF600)
EXPECTED_PDATA_COUNT = 31053

HOOKS = (
    ("HulkTUWaterOrigin", 0x822991A8, 0x822991AC, origin.OWNER),
    ("HulkTUWaterScale", 0x82299C64, 0x82299C68, trajectory.OWNER),
    ("HulkTUWaterTarget", 0x82299CF0, 0x82299CF4, trajectory.OWNER),
    ("HulkTUWaterActor", 0x82299CF4, 0x82299CF8, trajectory.OWNER),
    ("HulkTUWaterHeight", 0x82299D04, 0x82299D08, trajectory.OWNER),
    ("HulkTUWaterExit", 0x82299DC0, None, water_exit.OWNER),
    ("HulkTULedgeRegion", 0x82293FBC, 0x8229410C, ledge.OWNER),
)

GROUPS = (
    ("water_origin", origin.OWNER, origin.EXPECTED),
    ("water_trajectory", trajectory.OWNER, trajectory.EXPECTED),
    ("water_exit", water_exit.OWNER, water_exit.EXPECTED),
    ("ledge_region", ledge.OWNER, ledge.EXPECTED),
)


class AuditError(ValueError):
    pass


def normalize_instruction(text: str) -> str:
    """Normalize Capstone/fixture text without changing registers or operands."""
    value = text.strip().lower()
    value = re.sub(
        r"(?<![a-z0-9_])-?0x([0-9a-f]+)",
        lambda match: str(-int(match.group(1), 16) if match.group(0).startswith("-") else int(match.group(1), 16)),
        value,
    )
    return re.sub(r"\s+", "", value)



def parse_pdata_bytes(raw: bytes) -> list[dict[str, int]]:
    if not raw or len(raw) % 8:
        raise AuditError(".pdata must be a non-empty array of 8-byte records")
    rows: list[dict[str, int]] = []
    used = 0
    for offset in range(0, len(raw), 8):
        start, packed = struct.unpack_from(">II", raw, offset)
        if start == 0 and packed == 0:
            if any(raw[offset:]):
                raise AuditError("Non-zero .pdata bytes after terminator")
            break
        if not start or not packed or start & 3:
            raise AuditError(f"Invalid .pdata record at raw offset 0x{offset:X}")
        length_words = (packed >> 8) & 0x003FFFFF
        prolog_words = packed & 0xFF
        if not length_words or prolog_words > length_words:
            raise AuditError(f"Invalid .pdata size/prolog at raw offset 0x{offset:X}")
        end = start + length_words * 4
        if end > 0x100000000 or end <= start:
            raise AuditError("PData function interval overflow")
        rows.append({
            "start": start,
            "end": end,
            "length_words": length_words,
            "prolog_words": prolog_words,
            "flags": packed >> 30,
        })
        used = offset + 8
    if not rows:
        raise AuditError(".pdata contains no function intervals")
    if used and any(raw[used:]):
        raise AuditError("Unexpected non-zero .pdata trailing bytes")
    rows.sort(key=lambda row: row["start"])
    for previous, current in zip(rows, rows[1:]):
        if current["start"] < previous["end"]:
            raise AuditError("Overlapping .pdata function intervals")
    return rows


def pdata_owner(rows: list[dict[str, int]], address: int) -> dict[str, int] | None:
    lo, hi = 0, len(rows)
    while lo < hi:
        mid = (lo + hi) // 2
        if rows[mid]["start"] <= address:
            lo = mid + 1
        else:
            hi = mid
    index = lo - 1
    if index < 0 or address >= rows[index]["end"]:
        return None
    return rows[index]


def describe_pdata_context(rows: list[dict[str, int]], address: int) -> str:
    """Summarize the owner and adjacent intervals without inventing an owner."""
    starts = [row["start"] for row in rows]
    lo = 0
    hi = len(starts)
    while lo < hi:
        mid = (lo + hi) // 2
        if starts[mid] <= address:
            lo = mid + 1
        else:
            hi = mid
    owner = pdata_owner(rows, address)
    previous = rows[max(0, lo - 2):lo - 1]
    following = rows[lo:lo + 2]

    def label(row: dict[str, int]) -> str:
        return f"0x{row['start']:08X}..0x{row['end']:08X}"

    owner_text = "none" if owner is None else label(owner)
    previous_text = ",".join(label(row) for row in previous) or "none"
    following_text = ",".join(label(row) for row in following) or "none"
    return (
        f"pc=0x{address:08X} owner={owner_text} "
        f"previous={previous_text} next={following_text}"
    )


def describe_pc_bytes(pe: PEFileImage, decoder, address: int) -> str:
    try:
        offset = pe.file_offset(address, 4)
        raw = pe.read_va(address, 4)
        decoded = list(decoder.disasm(raw, address, count=1))
        instruction = (
            f"{decoded[0].mnemonic} {decoded[0].op_str}".strip()
            if len(decoded) == 1 and decoded[0].size == 4
            else "undecodable"
        )
        return (
            f"pc=0x{address:08X} pe_file_offset=0x{offset:X} "
            f"raw={raw.hex().upper()} decoded='{instruction}'"
        )
    except (AuditError, PEFormatError) as exc:
        return f"pc=0x{address:08X} bytes-unavailable={exc}"


def _decode_one(decoder, pe: PEFileImage, address: int) -> tuple[str, str]:
    pe_file_offset = pe.file_offset(address, 4)
    raw = pe.read_va(address, 4)
    decoded = list(decoder.disasm(raw, address, count=1))
    if len(decoded) != 1 or decoded[0].size != 4:
        raise AuditError(
            f"PPC instruction did not decode at 0x{address:08X}: "
            f"pe_file_offset=0x{pe_file_offset:X} raw={raw.hex().upper()}"
        )
    item = decoded[0]
    return item.mnemonic.lower(), item.op_str


def required_hook_pcs() -> set[int]:
    """Return only original guest VAs where the runtime redirects execution."""
    return {
        address
        for _name, site, resume, _owner in HOOKS
        for address in (site, resume)
        if address is not None
    }


def _read_config_hooks(path: Path) -> list[dict]:
    try:
        config = tomllib.loads(path.read_text(encoding="utf-8"))
    except (OSError, tomllib.TOMLDecodeError) as exc:
        raise AuditError(f"Cannot parse game.toml: {exc}") from exc
    hooks = config.get("hook", [])
    if not isinstance(hooks, list):
        raise AuditError("game.toml hook table is not an array")
    return hooks



def direct_bl_callers(pe: PEFileImage, target: int) -> list[int]:
    """Find section-correct PPC I-form BL callers of a guest VA."""
    text = pe.section(".text")
    start = pe.image_base + text.virtual_address
    raw = pe.read_va(start, text.file_backed_extent)
    callers = []
    for offset in range(0, len(raw) - 3, 4):
        word = int.from_bytes(raw[offset:offset + 4], "big")
        if (word >> 26) != 18 or not (word & 1) or (word & 2):
            continue
        displacement = word & 0x03FFFFFC
        if displacement & 0x02000000:
            displacement -= 0x04000000
        pc = start + offset
        if pc + displacement == target:
            callers.append(pc)
    return callers


def data_pointer_references(pe: PEFileImage, target: int) -> list[dict[str, str]]:
    """Find absolute-VA and RVA pointer words in every file-backed PE section."""
    references = []
    values = {
        ("big", target): "big_endian_va",
        ("little", target): "little_endian_va",
        ("big", target - pe.image_base): "big_endian_rva",
        ("little", target - pe.image_base): "little_endian_rva",
    }
    for section in pe.sections:
        if not section.file_backed_extent:
            continue
        start = pe.image_base + section.virtual_address
        raw = pe.read_va(start, section.file_backed_extent)
        for offset in range(0, len(raw) - 3, 4):
            word = raw[offset:offset + 4]
            for (byte_order, value), encoding in values.items():
                if int.from_bytes(word, byte_order) == value:
                    references.append({
                        "section": section.name,
                        "va": f"0x{start + offset:08X}",
                        "encoding": encoding,
                    })
    return references


def direct_branch_references(pe: PEFileImage, target: int) -> list[dict[str, object]]:
    """Find direct PPC I-form and B-form branches to a guest VA."""
    text = pe.section(".text")
    start = pe.image_base + text.virtual_address
    raw = pe.read_va(start, text.file_backed_extent)
    references = []
    for offset in range(0, len(raw) - 3, 4):
        word = int.from_bytes(raw[offset:offset + 4], "big")
        opcode = word >> 26
        pc = start + offset
        if opcode == 18:
            displacement = word & 0x03FFFFFC
            if displacement & 0x02000000:
                displacement -= 0x04000000
            destination = displacement if word & 2 else pc + displacement
            form = "I"
            conditional = False
        elif opcode == 16:
            displacement = word & 0x0000FFFC
            if displacement & 0x00008000:
                displacement -= 0x00010000
            destination = displacement if word & 2 else pc + displacement
            form = "B"
            conditional = True
        else:
            continue
        if destination == target:
            references.append({
                "pc": f"0x{pc:08X}",
                "word": f"0x{word:08X}",
                "form": form,
                "link": bool(word & 1),
                "conditional": conditional,
                "branch_options": (word >> 21) & 0x1F if form == "B" else None,
                "branch_condition": (word >> 16) & 0x1F if form == "B" else None,
            })
    return references


def diagnose_required_pc(
    decoder, pe: PEFileImage, rows: list[dict[str, int]], target: int
) -> dict[str, object]:
    """Describe raw-backed instruction, PData and independent xref evidence."""
    try:
        raw = pe.read_va(target, 4)
        instruction = list(decoder.disasm(raw, target, count=1))
        decoded = (
            None if not instruction else
            f"{instruction[0].mnemonic} {instruction[0].op_str}".strip()
        )
        file_offset = pe.file_offset(target, 4)
    except PEFormatError as exc:
        return {"pc": f"0x{target:08X}", "read_error": str(exc)}
    text = pe.section(".text")
    text_start = pe.image_base + text.virtual_address
    lower = max(text_start, target - 0x1000)
    window_start = max(text_start, target - 0x80)
    window_end = min(text_start + text.file_backed_extent, target + 0x100)
    window_raw = pe.read_va(window_start, window_end - window_start)
    surrounding_instructions = [
        {
            "pc": f"0x{item.address:08X}",
            "word": f"0x{int.from_bytes(window_raw[item.address-window_start:item.address-window_start+4],'big'):08X}",
            "instruction": f"{item.mnemonic} {item.op_str}".strip(),
        }
        for item in decoder.disasm(window_raw, window_start)
        if item.size == 4
    ]
    prologue_candidates = []
    for candidate in range(lower & ~3, target, 4):
        if candidate < text_start:
            continue
        try:
            first = list(decoder.disasm(pe.read_va(candidate, 8), candidate))
            if len(first) < 2:
                continue
            has_lr = any(item.mnemonic.lower() == "mflr" for item in first[:3])
            has_stack = any(
                item.mnemonic.lower() == "stwu"
                and item.op_str.startswith("r1, -")
                and "(r1)" in item.op_str
                for item in first[:6]
            )
            if has_lr and has_stack:
                prologue_candidates.append(candidate)
        except PEFormatError:
            continue
    prologue_candidates = prologue_candidates[-16:]
    return {
        "pc": f"0x{target:08X}",
        "file_offset": f"0x{file_offset:X}",
        "instruction_word": f"0x{int.from_bytes(raw,'big'):08X}",
        "decoded": decoded,
        "pdata_owner": (
            None if pdata_owner(rows,target) is None
            else f"0x{pdata_owner(rows,target)['start']:08X}..0x{pdata_owner(rows,target)['end']:08X}"
        ),
        "direct_bl_callers": [
            f"0x{pc:08X}" for pc in direct_bl_callers(pe,target)
        ],
        "direct_branch_references": direct_branch_references(pe,target),
        "data_pointer_references": data_pointer_references(pe,target),
        "surrounding_instruction_window": surrounding_instructions,
        "nearby_lr_stack_prologue_candidates": [
            f"0x{pc:08X}" for pc in prologue_candidates
        ],
    }


def has_lr_stack_prologue(decoder, pe: PEFileImage, address: int) -> bool:
    """Identify a real function entry, not just a PData fragment boundary."""
    try:
        raw = pe.read_va(address, 0x30)
    except PEFormatError:
        return False
    instructions = list(decoder.disasm(raw,address))
    prefix = instructions[:12]
    has_lr = any(item.mnemonic.lower()=="mflr" for item in prefix)
    has_stack = any(
        item.mnemonic.lower()=="stwu"
        and item.op_str.startswith("r1, -")
        and "(r1)" in item.op_str
        for item in prefix
    )
    return has_lr and has_stack



def pdata_interior_entry_candidate(
    decoder, pe: PEFileImage, rows: list[dict[str, int]], address: int,
) -> bool:
    """Accept an interior PC as a function entry only with its own LR/frame prologue.

    PData can contain a wider code envelope with multiple callable entrypoints.
    An interior entry is never accepted because of range membership alone: its
    first instructions must establish a real PPC link-register save and stack
    frame. The subsequent CFG audit still has to reach every required hook PC.
    """
    row = pdata_owner(rows, address)
    if row is None or row["start"] == address:
        return False
    return has_lr_stack_prologue(decoder, pe, address)


def candidate_contains_address(
    owner_start: int,
    owner_end: int,
    address: int,
    row: dict[str, int] | None,
    split_pdata_fragments: list[dict[str, object]],
) -> bool:
    """Check membership using the same CFG-admitted PData fragment set.

    A non-PData PC is owned by the unwindless CFG candidate when it lies in
    its reachable span. A PC covered by PData is accepted only when its exact
    owner interval was reached as a split fragment without an independent
    LR/stack prologue. Merely being adjacent or inside the numeric span is
    never sufficient for a separate PData function.
    """
    if not owner_start <= address < owner_end:
        return False
    if row is None:
        return True
    def fragment_address(value: object) -> int:
        if isinstance(value, bool):
            raise AuditError("Boolean is not a valid PData boundary")
        if isinstance(value, int):
            return value
        if isinstance(value, str):
            try:
                return int(value, 0)
            except ValueError as exc:
                raise AuditError(f"Invalid PData boundary in CFG report: {value!r}") from exc
        raise AuditError(f"Unsupported PData boundary type in CFG report: {type(value).__name__}")

    return any(
        fragment_address(fragment["start"]) == row["start"]
        and fragment_address(fragment["end"]) == row["end"]
        and row["start"] <= address < row["end"]
        for fragment in split_pdata_fragments
    )


def analyze_unwindless_function_candidate(
    decoder, pe: PEFileImage, rows: list[dict[str, int]], owner: int,
    required_pcs: set[int],
) -> dict[str, object]:
    """Recover a bounded non-PData function from its PPC control-flow graph.

    A function is not assumed to be a leaf and is not truncated at the first
    BLR. Direct conditional edges, local unconditional edges, calls, all
    reachable BLR exits and out-of-function tail transfers are recorded.
    The result remains a candidate until its ABI/callers/semantics are admitted.
    """
    text = pe.section(".text")
    text_start = pe.image_base + text.virtual_address
    text_end = text_start + text.file_backed_extent
    if owner < text_start or owner >= text_end or owner & 3:
        raise AuditError(f"unwindless owner 0x{owner:08X} is outside aligned .text")

    code_limit = min(text_end, owner + 0x1000)
    decoded: dict[int, object] = {}
    pending = [owner]
    calls: list[dict[str, str]] = []
    returns: set[int] = set()
    tail_transfers: list[dict[str, str]] = []
    branch_edges: list[dict[str, str]] = []
    local_edges: list[dict[str, str]] = []
    split_fragments: dict[tuple[int,int],dict[str,object]] = {}
    fallthrough_edges: list[dict[str,str]] = []

    def schedule_fallthrough(source: int, target: int) -> None:
        """Follow the real sequential edge, joining only non-prologue PData splits."""
        target_in_bound = (
            owner <= target < code_limit
            and text_start <= target < text_end
        )
        if not target_in_bound:
            tail_transfers.append({
                "pc": f"0x{source:08X}",
                "target": f"0x{target:08X}",
                "reason": "fallthrough_leaves_bounded_function_window",
            })
            fallthrough_edges.append({
                "pc": f"0x{source:08X}",
                "target": f"0x{target:08X}",
                "local": "false",
                "crosses_pdata_fragment": "false",
            })
            return

        target_row = pdata_owner(rows, target)
        split_fragment = False
        if target_row is not None and target_row["start"] != owner:
            key = (target_row["start"], target_row["end"])
            already_admitted = key in split_fragments
            # Inspect the actual PData entry, not just the fall-through PC.
            # A new LR/stack prologue marks an independent function even
            # when its first instructions are reached linearly in a malformed
            # or split metadata layout.
            split_fragment = already_admitted or not has_lr_stack_prologue(
                decoder, pe, target_row["start"]
            )
            if split_fragment:
                split_fragments[key] = {
                    "start": target_row["start"],
                    "end": target_row["end"],
                    "flags": target_row["flags"],
                    "prolog_words": target_row["prolog_words"],
                }

        fallthrough_edges.append({
            "pc": f"0x{source:08X}",
            "target": f"0x{target:08X}",
            "local": "true" if split_fragment or target_row is None or target_row["start"] == owner else "false",
            "crosses_pdata_fragment": "true" if split_fragment else "false",
        })
        if target_row is not None and target_row["start"] != owner and not split_fragment:
            tail_transfers.append({
                "pc": f"0x{source:08X}",
                "target": f"0x{target:08X}",
                "reason": "fallthrough_enters_independent_PData_function",
            })
            return
        pending.append(target)

    while pending:
        pc = pending.pop()
        if pc in decoded:
            continue
        if pc < owner or pc >= code_limit or pc & 3:
            tail_transfers.append({
                "pc": f"0x{pc:08X}",
                "target": f"0x{pc:08X}",
                "reason": "outside_bounded_function_window",
            })
            continue
        try:
            raw = pe.read_va(pc, 4)
        except PEFormatError as exc:
            raise AuditError(
                f"reachable instruction at 0x{pc:08X} is not file-backed: {exc}"
            ) from exc
        instruction_list = list(decoder.disasm(raw, pc, count=1))
        if len(instruction_list) != 1 or instruction_list[0].size != 4:
            raise AuditError(
                f"reachable PPC instruction did not decode at 0x{pc:08X}: "
                f"raw={raw.hex().upper()}"
            )
        instruction = instruction_list[0]
        decoded[pc] = instruction
        mnemonic = instruction.mnemonic.lower()
        next_pc = pc + 4

        if mnemonic == "blr":
            returns.add(pc)
            continue
        if mnemonic in {"bctrl", "bclrl"}:
            calls.append({
                "pc": f"0x{pc:08X}",
                "instruction": f"{mnemonic} {instruction.op_str}".strip(),
                "target": "indirect",
            })
            schedule_fallthrough(pc, next_pc)
            continue
        if mnemonic in {"bl", "bla", "bcl", "bcla"}:
            targets = re.findall(r"0x([0-9a-fA-F]+)", instruction.op_str)
            calls.append({
                "pc": f"0x{pc:08X}",
                "instruction": f"{mnemonic} {instruction.op_str}".strip(),
                "target": f"0x{int(targets[-1], 16):08X}" if targets else "indirect",
            })
            schedule_fallthrough(pc, next_pc)
            continue
        if mnemonic in {"bctr", "bclr"}:
            tail_transfers.append({
                "pc": f"0x{pc:08X}",
                "target": "indirect",
                "reason": "indirect_tail_transfer",
            })
            continue

        if mnemonic.startswith("b"):
            targets = re.findall(r"0x([0-9a-fA-F]+)", instruction.op_str)
            target = int(targets[-1], 16) if targets else None
            if target is None:
                tail_transfers.append({
                    "pc": f"0x{pc:08X}",
                    "target": "indirect",
                    "reason": "unresolved_branch_target",
                })
                continue
            target_row = pdata_owner(rows,target)
            target_in_bound = (
                owner <= target < code_limit
                and text_start <= target < text_end
            )
            same_owner = target_row is None or target_row["start"] == owner
            split_fragment = False
            if target_in_bound and target_row is not None and target_row["start"] != owner:
                split_fragment = not has_lr_stack_prologue(decoder,pe,target_row["start"])
                if split_fragment:
                    split_fragments[(target_row["start"],target_row["end"])] = {
                        "start":target_row["start"],
                        "end":target_row["end"],
                        "flags":target_row["flags"],
                        "prolog_words":target_row["prolog_words"],
                    }
            local_target = target_in_bound and (same_owner or split_fragment)
            branch_edges.append({
                "pc": f"0x{pc:08X}",
                "target": f"0x{target:08X}",
                "instruction": f"{mnemonic} {instruction.op_str}".strip(),
                "local": "true" if local_target else "false",
                "crosses_pdata_fragment": "true" if split_fragment else "false",
            })
            if local_target:
                pending.append(target)
                local_edges.append({
                    "pc":f"0x{pc:08X}",
                    "target":f"0x{target:08X}",
                })
            else:
                tail_transfers.append({
                    "pc": f"0x{pc:08X}",
                    "target": f"0x{target:08X}",
                    "reason": "branch_leaves_candidate_or_enters_other_PData",
                })
            # The PPC b/bla form has no fallthrough; conditional branches
            # do. Capstone reports both as b-prefixed mnemonics.
            if mnemonic not in {"b", "ba"}:
                schedule_fallthrough(pc, next_pc)
            continue

        schedule_fallthrough(pc, next_pc)

    ordered = [decoded[address] for address in sorted(decoded)]
    prologue_window = ordered[:12]
    has_link_save = any(item.mnemonic.lower() == "mflr" for item in prologue_window)
    has_stack_frame = any(
        item.mnemonic.lower() == "stwu"
        and item.op_str.startswith("r1, -")
        and "(r1)" in item.op_str
        for item in prologue_window
    )
    if not has_link_save or not has_stack_frame:
        preview = " | ".join(
            f"0x{item.address:08X}:{item.mnemonic} {item.op_str}".rstrip()
            for item in ordered[:32]
        )
        raise AuditError(
            f"unwindless owner 0x{owner:08X} lacks a PPC LR/stack prologue; "
            f"disassembly={preview}"
        )
    missing = sorted(pc for pc in required_pcs if pc not in decoded)
    if missing:
        reached = sorted(decoded)
        branch_summary = [
            f"{edge['pc']}->{edge['target']} local={edge['local']}"
            for edge in branch_edges[:96]
        ]
        tail_summary = [
            f"{edge['pc']}->{edge['target']}:{edge['reason']}"
            for edge in tail_transfers[:32]
        ]
        xref_summary = [
            diagnose_required_pc(decoder,pe,rows,pc) for pc in missing
        ]
        raise AuditError(
            f"unwindless owner 0x{owner:08X} does not reach required hook PCs: "
            + ",".join(f"0x{pc:08X}" for pc in missing)
            + f"; decoded_range=0x{min(reached):08X}..0x{max(reached)+4:08X}"
            + f"; decoded_instructions={len(decoded)}"
            + "; branches=" + ",".join(branch_summary)
            + "; indirect_transfers=" + ",".join(tail_summary)
            + "; missing_pc_evidence=" + json.dumps(xref_summary,separators=(",",":"))
        )
    if not returns and not tail_transfers:
        raise AuditError(
            f"unwindless owner 0x{owner:08X} has no reachable return or tail transfer"
        )

    reachable_end = max(decoded) + 4
    calls.sort(key=lambda item: int(item["pc"], 16))
    branch_edges.sort(key=lambda item: int(item["pc"], 16))
    tail_transfers.sort(key=lambda item: int(item["pc"], 16))
    callers = direct_bl_callers(pe, owner)
    external_branches = direct_branch_references(pe, owner)
    references = data_pointer_references(pe, owner)
    intersecting_pdata = [
        {
            "start": f"0x{row['start']:08X}",
            "end": f"0x{row['end']:08X}",
            "flags": row["flags"],
            "prolog_words": row["prolog_words"],
        }
        for row in rows if row["start"] < reachable_end and row["end"] > owner
    ]
    return {
        "owner_kind": "unwindless_nonleaf_candidate" if calls else "unwindless_leaf_candidate",
        "end": reachable_end,
        "return_sites": [f"0x{pc:08X}" for pc in sorted(returns)],
        "tail_transfers": tail_transfers,
        "branch_edges": branch_edges,
        "local_branch_edges": local_edges,
        "split_pdata_fragments": [
            {
                "start":f"0x{start:08X}",
                "end":f"0x{end:08X}",
                "flags":item["flags"],
                "prolog_words":item["prolog_words"],
            }
            for (start,end),item in sorted(split_fragments.items())
        ],
        "fallthrough_edges": sorted(
            fallthrough_edges,
            key=lambda item: int(item["pc"],16),
        ),
        "instruction_count": len(decoded),
        "prologue": {
            "link_register_saved": has_link_save,
            "stack_frame_allocated": has_stack_frame,
        },
        "calls": calls,
        "direct_bl_callers": [f"0x{pc:08X}" for pc in callers],
        "direct_branch_references": external_branches,
        "data_pointer_references": references,
        "intersecting_pdata_rows": intersecting_pdata,
        "instruction_addresses": set(decoded),
    }


def audit(mapped_image: Path, config_path: Path) -> dict:
    image = mapped_image.read_bytes()
    image_sha = hashlib.sha256(image).hexdigest()
    if image_sha != USA_PE_SHA256:
        raise AuditError(f"USA PE file-image SHA mismatch: {image_sha}")

    try:
        pe = PEFileImage.parse(
            image, expected_base=IMAGE_BASE, expected_machine=MACHINE
        )
        text = pe.section(".text")
        actual_text = (
            text.virtual_address, text.virtual_size, text.raw_pointer, text.raw_size
        )
        if actual_text != EXPECTED_TEXT:
            raise AuditError(f"Unexpected USA .text geometry: {actual_text!r}")
        pdata_section = pe.section(".pdata")
        pdata_raw = pe.read_va(
            pe.image_base + pdata_section.virtual_address,
            pdata_section.file_backed_extent,
        )
        rows = parse_pdata_bytes(pdata_raw)
    except PEFormatError as exc:
        raise AuditError(str(exc)) from exc

    if len(rows) != EXPECTED_PDATA_COUNT:
        raise AuditError(f"USA .pdata function count changed: {len(rows)}")
    from capstone import CS_ARCH_PPC, CS_MODE_32, CS_MODE_BIG_ENDIAN, Cs
    decoder = Cs(CS_ARCH_PPC, CS_MODE_32 | CS_MODE_BIG_ENDIAN)
    decoder.detail = True
    decoded_sites: dict[int, dict] = {}
    context_anomalies: list[dict[str, str]] = []
    required_pcs = required_hook_pcs()
    group_reports = []

    for group_name, owner_address, expected in GROUPS:
        owner_row = pdata_owner(rows, owner_address)
        leaf = None
        interior_pdata_entry = (
            owner_row is not None and owner_row["start"] != owner_address
        )
        if interior_pdata_entry and not pdata_interior_entry_candidate(
            decoder, pe, rows, owner_address
        ):
            raise AuditError(
                f"{group_name} interior owner 0x{owner_address:08X} lies inside "
                f"PData 0x{owner_row['start']:08X}..0x{owner_row['end']:08X} "
                "but has no independent PPC LR/stack prologue"
            )
        if owner_row is None or interior_pdata_entry:
            required_group_pcs = {pc for pc in expected if pc in required_pcs}
            leaf = analyze_unwindless_function_candidate(
                decoder, pe, rows, owner_address, required_group_pcs
            )
            owner_end = int(leaf["end"])
            if interior_pdata_entry:
                if owner_end > owner_row["end"]:
                    raise AuditError(
                        f"{group_name} interior-entry CFG escapes its containing "
                        f"PData envelope 0x{owner_row['end']:08X}"
                    )
                owner_kind = "pdata_interior_entry_candidate"
            else:
                owner_kind = str(leaf["owner_kind"])
        else:
            owner_kind = "pdata_function"
            owner_end = owner_row["end"]

        verified = []
        local_context_anomalies = []
        for legacy_pc, expected_text in sorted(expected.items()):
            pc = legacy_pc
            expected_at_pc = expected_text
            row = pdata_owner(rows, pc)
            if owner_kind == "pdata_function":
                if row is None or row["start"] != owner_address:
                    raise AuditError(
                        f"{group_name} address 0x{pc:08X} is not owned by "
                        f"PData function 0x{owner_address:08X}"
                    )
            elif pc in required_pcs:
                if not candidate_contains_address(
                    owner_address, owner_end, pc, row,
                    leaf["split_pdata_fragments"],
                ):
                    raise AuditError(
                        f"{group_name} hook/resume 0x{pc:08X} is outside its "
                        "reachable unwindless candidate or an admitted split PData fragment"
                    )
            try:
                mnemonic, operands = _decode_one(decoder, pe, pc)
            except AuditError as exc:
                if pc in required_pcs:
                    raise
                anomaly = {
                    "group": group_name,
                    "pc": f"0x{pc:08X}",
                    "expected": expected_at_pc,
                    "status": "non_hook_context_not_decodable",
                    "detail": str(exc),
                }
                context_anomalies.append(anomaly)
                local_context_anomalies.append(anomaly)
                continue

            actual_text = f"{mnemonic} {operands}".strip()
            if normalize_instruction(actual_text) != normalize_instruction(expected_at_pc):
                if pc in required_pcs:
                    raise AuditError(
                        f"{group_name} hook/resume instruction mismatch at 0x{pc:08X}: "
                        f"expected '{expected_at_pc}', decoded '{actual_text}'"
                    )
                anomaly = {
                    "group": group_name,
                    "pc": f"0x{pc:08X}",
                    "expected": expected_text,
                    "decoded": actual_text,
                    "status": "non_hook_context_instruction_mismatch",
                }
                context_anomalies.append(anomaly)
                local_context_anomalies.append(anomaly)
                continue

            decoded_sites[pc] = {
                "expected": expected_text,
                "decoded": actual_text,
                "owner_kind": owner_kind,
                "function_owner": f"0x{owner_address:08X}..0x{owner_end:08X}",
                "pdata_owner": None if row is None else f"0x{row['start']:08X}..0x{row['end']:08X}",
            }
            verified.append(f"0x{pc:08X}")

        group_reports.append({
            "name": group_name,
            "owner": f"0x{owner_address:08X}",
            "owner_kind": owner_kind,
            "function_end": f"0x{owner_end:08X}",
            "pdata_end": None if owner_row is None else f"0x{owner_row['end']:08X}",
            "pdata_envelope": None if owner_row is None else {
                "start": f"0x{owner_row['start']:08X}",
                "end": f"0x{owner_row['end']:08X}",
                "prolog_words": owner_row["prolog_words"],
                "flags": owner_row["flags"],
            },
            "prologue": {} if leaf is None else leaf["prologue"],
            "return_sites": [] if leaf is None else leaf["return_sites"],
            "tail_transfers": [] if leaf is None else leaf["tail_transfers"],
            "branch_edges": [] if leaf is None else leaf["branch_edges"],
            "fallthrough_edges": [] if leaf is None else leaf["fallthrough_edges"],
            "calls": [] if leaf is None else leaf["calls"],
            "direct_bl_callers": [] if leaf is None else leaf["direct_bl_callers"],
            "direct_branch_references": [] if leaf is None else leaf["direct_branch_references"],
            "data_pointer_references": [] if leaf is None else leaf["data_pointer_references"],
            "intersecting_pdata_rows": [] if leaf is None else leaf["intersecting_pdata_rows"],
            # Preserve the exact CFG-admitted fragments for the final hook
            # and resume-PC ownership pass below.
            "split_pdata_fragments": [] if leaf is None else leaf["split_pdata_fragments"],
            "instruction_count": len(verified),
            "verified_instructions": verified,
            "non_hook_context_anomalies": local_context_anomalies,
        })

    config_hooks = _read_config_hooks(config_path)
    actual_by_name = {str(item.get("call", "")): item for item in config_hooks}
    expected_names = {name for name, _site, _resume, _owner in HOOKS}
    if len(config_hooks) != len(HOOKS) or set(actual_by_name) != expected_names:
        raise AuditError("game.toml TU1 hook inventory differs from the audited seven hooks")

    hook_reports = []
    for name, site, resume, expected_owner in HOOKS:
        config_hook = actual_by_name[name]
        if config_hook.get("at") != site:
            raise AuditError(
                f"{name} game.toml PC mismatch: expected 0x{site:08X}, "
                f"got {config_hook.get('at')!r}"
            )
        if config_hook.get("on_true") != resume:
            raise AuditError(
                f"{name} game.toml resume mismatch: expected "
                + ("none" if resume is None else f"0x{resume:08X}")
                + f", got {config_hook.get('on_true')!r}"
            )
        for label, address in (("hook", site), ("resume", resume)):
            if address is None:
                continue
            row = pdata_owner(rows, address)
            group = next(item for item in group_reports if item["owner"] == f"0x{expected_owner:08X}")
            if group["owner_kind"] == "pdata_function":
                if row is None or row["start"] != expected_owner:
                    raise AuditError(
                        f"{name} {label} 0x{address:08X} is outside its expected "
                        f"PData owner 0x{expected_owner:08X}"
                    )
            elif not candidate_contains_address(
                expected_owner,
                int(str(group["function_end"]), 16),
                address,
                row,
                group["split_pdata_fragments"],
            ):
                raise AuditError(
                    f"{name} {label} 0x{address:08X} is outside its "
                    f"unwindless leaf candidate 0x{expected_owner:08X}..{group['function_end']}"
                )
        if site not in decoded_sites:
            raise AuditError(f"{name} hook PC has no independently decoded instruction")
        if resume is not None and resume not in decoded_sites:
            raise AuditError(f"{name} resume PC has no independently decoded instruction")
        hook_reports.append({
            "name": name,
            "pc": f"0x{site:08X}",
            "resume_pc": None if resume is None else f"0x{resume:08X}",
            "owner_kind": decoded_sites[site]["owner_kind"],
            "function_owner": decoded_sites[site]["function_owner"],
            "pdata_owner": decoded_sites[site]["pdata_owner"],
            "instruction": decoded_sites[site]["decoded"],
        })

    return {
        "schema": "hulk_usa_tu1_hook_site_audit_v1",
        "status": "PASS_PE_FILE_IMAGE_SECTION_MAPPING_WITH_EXPLICIT_OWNER_KINDS",
        "source_pe_sha256": image_sha,
        "image_base": f"0x{pe.image_base:08X}",
        "text_rva": f"0x{text.virtual_address:X}",
        "text_pointer_to_raw_data": f"0x{text.raw_pointer:X}",
        "source_layout": "decrypted_pe_file_image_section_raw_offsets",
        "pdata_function_count": len(rows),
        "owner_kind_counts": {
            kind: sum(1 for group in group_reports if group["owner_kind"] == kind)
            for kind in ("pdata_function", "unwindless_nonleaf_candidate", "unwindless_leaf_candidate")
        },
        "hook_count": len(hook_reports),
        "verified_instruction_count": sum(item["instruction_count"] for item in group_reports),
        "context_anomaly_count": len(context_anomalies),
        "context_anomalies": context_anomalies,
        "groups": group_reports,
        "hooks": hook_reports,
    }


def format_hook_summary(hook: dict[str, object]) -> str:
    """Format a verified guest-VA hook record for CI logs."""
    return (
        f"[HULK/TU1-HOOK] {hook['name']} "
        f"PC={hook['pc']} owner={hook['function_owner']} kind={hook['owner_kind']}"
    )


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--mapped-image", required=True, type=Path)
    parser.add_argument(
        "--config",
        type=Path,
        default=Path(__file__).resolve().parents[1] / "native_port/recompiler/config/game.toml",
    )
    parser.add_argument("--json-out", type=Path)
    args = parser.parse_args()
    try:
        report = audit(args.mapped_image, args.config)
    except (AuditError, OSError) as exc:
        print(f"[HULK/TU1-HOOK-AUDIT] FAIL: {exc}")
        return 1
    serialized = json.dumps(report, indent=2) + "\n"
    if args.json_out:
        args.json_out.parent.mkdir(parents=True, exist_ok=True)
        args.json_out.write_text(serialized, encoding="utf-8")
    print(
        "[HULK/TU1-HOOK-AUDIT] "
        f"PASS hooks={report['hook_count']} "
        f"instructions={report['verified_instruction_count']} "
        f"pdata={report['pdata_function_count']} "
        f"section-addressing={report['source_layout']} "
        f"context-anomalies={report['context_anomaly_count']}"
    )
    for anomaly in report["context_anomalies"]:
        print(
            f"[HULK/TU1-CONTEXT] {anomaly['group']} "
            f"PC={anomaly['pc']} status={anomaly['status']} "
            f"expected={anomaly['expected']}"
        )
    for hook in report["hooks"]:
        print(format_hook_summary(hook))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
