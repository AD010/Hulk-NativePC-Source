#!/usr/bin/env python3
"""Package static CP382/CP383 reports without including any executable image bytes."""
from __future__ import annotations

import hashlib
import json
from pathlib import Path
import re
import sys
from zipfile import ZIP_DEFLATED, ZipFile, ZipInfo

TOOL_REVISION = "d9c2c2ef3b5fd5b0592afb466fdfb233dbfe0225"
TOOL_ARCHIVE_SHA256 = "633cc157102442a581b0eec3e84214b7e87a2583c86d6f05aadbdfeb6f6e5b8f"
PE_FILE_IMAGE_SHA256 = "aeb9ff9e6a16f5867b69c0cb626aa8e56d9bd96f820ddd34ab5b25f6faadde29"
REPORT_NAMES = (
    "usa-owner-registry-cp382.json",
    "usa-owner-registry-cp383.json",
)


class ReportError(ValueError):
    """A CP382/CP383 report violates the pinned static-evidence contract."""


def _load_report(path: Path) -> tuple[dict, bytes]:
    raw = path.read_bytes()
    try:
        report = json.loads(raw)
    except (UnicodeDecodeError, json.JSONDecodeError) as exc:
        raise ReportError(f"report is not valid UTF-8 JSON: {path}") from exc
    if not isinstance(report, dict):
        raise ReportError(f"report root must be an object: {path}")
    return report, raw


def validate_reports(cp382: dict, cp383: dict) -> None:
    if cp382.get("status") != "CORRECTED_SOURCE_WINDOWS_ONLY":
        raise ReportError("CP382 status is not CORRECTED_SOURCE_WINDOWS_ONLY")
    source382 = cp382.get("source", {})
    if source382.get("pe_file_image_sha256") != PE_FILE_IMAGE_SHA256:
        raise ReportError("CP382 PE file-image identity mismatch")
    if source382.get("source_layout") != "decrypted_pe_file_image_pointer_to_raw_data":
        raise ReportError("CP382 source layout mismatch")
    if source382.get("text", {}).get("rva") != "0x1B2000":
        raise ReportError("CP382 .text RVA mismatch")
    if source382.get("text", {}).get("raw_pointer") != "0x1A6600":
        raise ReportError("CP382 .text raw pointer mismatch")
    if source382.get("pdata", {}).get("function_count") != 31053:
        raise ReportError("CP382 PData function count mismatch")
    if cp382.get("counts", {}).get("source_leads") != 31:
        raise ReportError("CP382 source lead count mismatch")
    candidates = cp382.get("candidates")
    if not isinstance(candidates, list) or len(candidates) != 31:
        raise ReportError("CP382 candidate inventory mismatch")
    if any(
        not isinstance(row, dict)
        or row.get("semantic_status") != "UNASSIGNED_REVALIDATION_CANDIDATE"
        for row in candidates
    ):
        raise ReportError("CP382 candidate semantic assignments are not permitted")

    if cp383.get("status") != "STATIC_DISASSEMBLY_ONLY":
        raise ReportError("CP383 status is not STATIC_DISASSEMBLY_ONLY")
    source383 = cp383.get("source", {})
    if source383.get("pe_file_image_sha256") != PE_FILE_IMAGE_SHA256:
        raise ReportError("CP383 PE file-image identity mismatch")
    if source383.get("source_layout") != "decrypted_pe_file_image_pointer_to_raw_data":
        raise ReportError("CP383 source layout mismatch")
    if source383.get("text", {}).get("rva") != "0x1B2000":
        raise ReportError("CP383 .text RVA mismatch")
    if source383.get("text", {}).get("raw_pointer") != "0x1A6600":
        raise ReportError("CP383 .text raw pointer mismatch")
    if source383.get("pdata", {}).get("function_count") != 31053:
        raise ReportError("CP383 PData function count mismatch")
    if cp383.get("decoder", {}).get("version") != "5.0.9":
        raise ReportError("CP383 Capstone version mismatch")
    counts383 = cp383.get("counts", {})
    if counts383.get("source_candidate_leads") != 31:
        raise ReportError("CP383 source candidate lead count mismatch")
    if not isinstance(counts383.get("disassembled_instructions"), int) or counts383["disassembled_instructions"] <= 0:
        raise ReportError("CP383 produced no disassembled instructions")
    windows = cp383.get("windows")
    if not isinstance(windows, list) or not windows:
        raise ReportError("CP383 has no disassembled windows")
    if any(
        not isinstance(row, dict)
        or row.get("semantic_status") != "UNASSIGNED_STATIC_DISASSEMBLY_ONLY"
        for row in windows
    ):
        raise ReportError("CP383 semantic assignments are not permitted")


def package_reports(
    cp382_path: Path,
    cp383_path: Path,
    output_path: Path,
    source_revision: str,
    run_id: str,
    tools_sha256: str,
) -> str:
    if not re.fullmatch(r"[0-9a-fA-F]{40}", source_revision):
        raise ReportError("source revision must be a full 40-character Git SHA")
    if not run_id or not run_id.isascii() or not run_id.isdigit():
        raise ReportError("GitHub Actions run ID must contain decimal digits only")
    if tools_sha256.lower() != TOOL_ARCHIVE_SHA256:
        raise ReportError("pinned CP382/383 tools archive SHA-256 mismatch")

    cp382, cp382_raw = _load_report(cp382_path)
    cp383, cp383_raw = _load_report(cp383_path)
    validate_reports(cp382, cp383)

    reports = [
        (REPORT_NAMES[0], cp382_raw),
        (REPORT_NAMES[1], cp383_raw),
    ]
    manifest = {
        "format": "hulk-cp382-cp383-audit-v1",
        "source_revision": source_revision.lower(),
        "run_id": run_id,
        "tool_revision": TOOL_REVISION,
        "tool_archive_sha256": TOOL_ARCHIVE_SHA256,
        "pe_file_image_sha256": PE_FILE_IMAGE_SHA256,
        "reports": [
            {"name": name, "sha256": hashlib.sha256(data).hexdigest()}
            for name, data in reports
        ],
    }
    manifest_raw = json.dumps(
        manifest, sort_keys=True, separators=(",", ":")
    ).encode("utf-8") + bytes([10])
    members = reports + [("manifest.json", manifest_raw)]

    output_path = output_path.expanduser().resolve()
    output_path.parent.mkdir(parents=True, exist_ok=True)
    with ZipFile(output_path, "w") as archive:
        for name, data in members:
            info = ZipInfo(name, date_time=(1980, 1, 1, 0, 0, 0))
            info.compress_type = ZIP_DEFLATED
            info.external_attr = 0o100644 << 16
            archive.writestr(
                info, data, compress_type=ZIP_DEFLATED, compresslevel=9
            )
    return hashlib.sha256(output_path.read_bytes()).hexdigest()


def main(argv: list[str] | None = None) -> int:
    args = sys.argv[1:] if argv is None else argv
    if len(args) != 6:
        print(
            "usage: package_cp382_383_audit.py CP382.json CP383.json OUTPUT.zip "
            "SOURCE_GIT_SHA RUN_ID TOOLS_ARCHIVE_SHA256",
            file=sys.stderr,
        )
        return 2
    try:
        digest = package_reports(
            Path(args[0]), Path(args[1]), Path(args[2]),
            args[3], args[4], args[5],
        )
    except (OSError, ReportError) as exc:
        print(f"CP382/383 report packaging failed: {exc}", file=sys.stderr)
        return 1
    print(digest)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
