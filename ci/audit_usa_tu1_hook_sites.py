#!/usr/bin/env python3
"""Verify TU1 hook VAs against the authenticated, section-mapped USA PE image.

The file-image correction changes only the file offset used to read bytes:
PointerToRawData + (RVA - Section.VirtualAddress). It does not relocate PPC
virtual addresses, relative branch destinations, or absolute .pdata function
ranges. This audit verifies the original VA contract against mapped source
bytes and unchanged .pdata records before codegen is allowed.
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
    ("HulkTUWaterOrigin", 0x8228D7A8, 0x8228D7AC, origin.OWNER),
    ("HulkTUWaterScale", 0x8228E264, 0x8228E268, trajectory.OWNER),
    ("HulkTUWaterTarget", 0x8228E2F0, 0x8228E2F4, trajectory.OWNER),
    ("HulkTUWaterActor", 0x8228E2F4, 0x8228E2F8, trajectory.OWNER),
    ("HulkTUWaterHeight", 0x8228E304, 0x8228E308, trajectory.OWNER),
    ("HulkTUWaterExit", 0x8228E3C0, None, water_exit.OWNER),
    ("HulkTULedgeRegion", 0x822885BC, 0x8228870C, ledge.OWNER),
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


def _decode_one(decoder, pe: PEFileImage, address: int) -> tuple[str, str]:
    file_offset = pe.file_offset(address, 4)
    raw = pe.read_va(address, 4)
    decoded = list(decoder.disasm(raw, address, count=1))
    if len(decoded) != 1 or decoded[0].size != 4:
        raise AuditError(
            f"PPC instruction did not decode at 0x{address:08X}: "
            f"file_offset=0x{file_offset:X} raw={raw.hex().upper()}"
        )
    item = decoded[0]
    return item.mnemonic.lower(), item.op_str


def required_hook_pcs() -> set[int]:
    """Return only PCs where the guest runtime actually redirects execution."""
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
    delta = text.virtual_address - text.raw_pointer
    if delta != 0xBA00:
        raise AuditError(f"Unexpected .text RVA/raw displacement: 0x{delta:X}")

    from capstone import CS_ARCH_PPC, CS_MODE_32, CS_MODE_BIG_ENDIAN, Cs
    decoder = Cs(CS_ARCH_PPC, CS_MODE_32 | CS_MODE_BIG_ENDIAN)
    decoder.detail = True
    decoded_sites: dict[int, dict] = {}
    context_anomalies: list[dict[str, str]] = []
    required_pcs = required_hook_pcs()
    group_reports = []

    for group_name, owner_address, expected in GROUPS:
        owner_row = pdata_owner(rows, owner_address)
        if owner_row is None or owner_row["start"] != owner_address:
            actual = None if owner_row is None else owner_row["start"]
            raise AuditError(
                f"{group_name} PData owner mismatch: expected "
                f"0x{owner_address:08X}, got "
                + ("none" if actual is None else f"0x{actual:08X}")
            )

        verified = []
        local_context_anomalies = []
        for pc, expected_text in sorted(expected.items()):
            row = pdata_owner(rows, pc)
            if row is None or row["start"] != owner_address:
                raise AuditError(
                    f"{group_name} address 0x{pc:08X} is not owned by "
                    f"PData function 0x{owner_address:08X}"
                )
            try:
                mnemonic, operands = _decode_one(decoder, pe, pc)
            except AuditError as exc:
                if pc in required_pcs:
                    # A previous revision shifted these TU1 PCs while repairing
                    # PE raw-section addressing. Probe the +RVA/raw delta as
                    # evidence only; never accept or install the alternate PC
                    # until its instruction and PData ownership are reviewed.
                    alternate_pc = pc + delta
                    alternate_row = pdata_owner(rows, alternate_pc)
                    current_row = pdata_owner(rows, pc)
                    try:
                        alternate_offset = pe.file_offset(alternate_pc, 4)
                        alternate_raw = pe.read_va(alternate_pc, 4)
                        alternate_mnemonic, alternate_operands = _decode_one(
                            decoder, pe, alternate_pc
                        )
                        alternate_decoded = (
                            f"{alternate_mnemonic} {alternate_operands}".strip()
                        )
                        alternate_evidence = (
                            f"file_offset=0x{alternate_offset:X} "
                            f"raw={alternate_raw.hex().upper()} "
                            f"decoded='{alternate_decoded}'"
                        )
                    except (AuditError, PEFormatError) as alternate_exc:
                        alternate_evidence = f"unavailable: {alternate_exc}"
                    current_owner = (
                        "none" if current_row is None
                        else f"0x{current_row['start']:08X}..0x{current_row['end']:08X}"
                    )
                    alternate_owner = (
                        "none" if alternate_row is None
                        else f"0x{alternate_row['start']:08X}..0x{alternate_row['end']:08X}"
                    )
                    raise AuditError(
                        f"{exc}; diagnostic +text-delta PC=0x{alternate_pc:08X} "
                        f"{alternate_evidence}; PData owner at original PC="
                        f"{current_owner}; PData owner at delta PC={alternate_owner}; "
                        f"expected owner=0x{owner_address:08X}"
                    ) from exc
                anomaly = {
                    "group": group_name,
                    "pc": f"0x{pc:08X}",
                    "expected": expected_text,
                    "status": "non_hook_context_not_decodable",
                    "detail": str(exc),
                }
                context_anomalies.append(anomaly)
                local_context_anomalies.append(anomaly)
                continue

            actual_text = f"{mnemonic} {operands}".strip()
            if normalize_instruction(actual_text) != normalize_instruction(expected_text):
                if pc in required_pcs:
                    raise AuditError(
                        f"{group_name} hook/resume instruction mismatch at 0x{pc:08X}: "
                        f"expected '{expected_text}', decoded '{actual_text}'"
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
                "pdata_owner": f"0x{row['start']:08X}..0x{row['end']:08X}",
            }
            verified.append(f"0x{pc:08X}")

        group_reports.append({
            "name": group_name,
            "verified_owner": f"0x{owner_address:08X}",
            "pdata_end": f"0x{owner_row['end']:08X}",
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
            if row is None or row["start"] != expected_owner:
                raise AuditError(
                    f"{name} {label} 0x{address:08X} is outside its expected "
                    f"PData owner 0x{expected_owner:08X}"
                )
        if site not in decoded_sites:
            raise AuditError(f"{name} hook PC has no independently decoded instruction")
        if resume is not None and resume not in decoded_sites:
            raise AuditError(f"{name} resume PC has no independently decoded instruction")
        hook_reports.append({
            "name": name,
            "source_pc": f"0x{site:08X}",
            "verified_pc": f"0x{site:08X}",
            "resume_pc": None if resume is None else f"0x{resume:08X}",
            "pdata_owner": decoded_sites[site]["pdata_owner"],
            "instruction": decoded_sites[site]["decoded"],
        })

    return {
        "schema": "hulk_usa_tu1_hook_site_audit_v1",
        "status": "PASS_HOOK_ENTRY_RESUME_PDATA",
        "source_pe_sha256": image_sha,
        "image_base": f"0x{pe.image_base:08X}",
        "text_rva": f"0x{text.virtual_address:X}",
        "text_pointer_to_raw_data": f"0x{text.raw_pointer:X}",
        "text_rva_raw_displacement": f"0x{delta:X}",
        "pdata_function_count": len(rows),
        "hook_count": len(hook_reports),
        "verified_instruction_count": sum(item["instruction_count"] for item in group_reports),
        "context_anomaly_count": len(context_anomalies),
        "context_anomalies": context_anomalies,
        "groups": group_reports,
        "hooks": hook_reports,
    }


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
        f"text-rva-raw-displacement={report['text_rva_raw_displacement']} "
        f"context-anomalies={report['context_anomaly_count']}"
    )
    for anomaly in report["context_anomalies"]:
        print(
            f"[HULK/TU1-CONTEXT] {anomaly['group']} "
            f"PC={anomaly['pc']} status={anomaly['status']} "
            f"expected={anomaly['expected']}"
        )
    for hook in report["hooks"]:
        print(
            f"[HULK/TU1-HOOK] {hook['name']} "
            f"PC={hook['verified_pc']} "
            f"owner={hook['pdata_owner']}"
        )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
