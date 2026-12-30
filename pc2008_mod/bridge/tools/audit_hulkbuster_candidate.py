#!/usr/bin/env python3
"""Verify the saved Hulkbuster QD/model/level candidate without authorizing install/runtime use.

This checks exact binary identities and the three typed QD fields changed by the
saved candidate builder. It deliberately does not infer live rig, Havok, archive
installation, shader, or in-game execution equivalence.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import struct
import sys
from pathlib import Path
from typing import Mapping

QD_BANK_MAGIC = b"HQDDEL1\0"
QD_BANK_VERSION = 1
QD_BANK_SHA256 = "84b62d8870c8115c64e0b4000ef339458597c57bb6ddcc28722390329a8156cb"

QD_EXPECTATIONS = {
    0x310D77D0: {
        "sha256": "7c885ac8711727547887bd6d7a24df75d8da20b4a982a8adf594fe3a81d25cbb",
        "model": 0x77546F51, "skeleton": 0x9916F278, "animation": 0xE0B4E568,
    },
    0x7CC5D6DB: {
        "sha256": "f37a729170f6c0e87b29bfe25695162acd8f82b2e7dc835af3a732263d857518",
        "model": 0x77546F51, "skeleton": 0x9916F278, "animation": 0x0EBA8444,
    },
    0xF9118DF6: {
        "sha256": "a03343b27821e104499a0fe87d52256eacd972c7220ca0485de6e7f13d64855f",
        "model": 0x77546F51, "skeleton": 0x9916F278, "animation": 0xCF0B82EB,
    },
    0xFA51A475: {
        "sha256": "2fac065e5a406907fe2c46ce002e8d647f32dc67d3e96ff3ed437aeee7df9de5",
        "model": 0x77546F51, "skeleton": 0x9916F278, "animation": 0x97B3D5FE,
    },
}
QD_REMAPS = {
    qd: [[188, "0dca625c", f"{row['model']:08x}"],
         [116, "7527206c", f"{row['skeleton']:08x}"],
         [136, f"{row['animation']:08x}", f"{row['animation']:08x}"]]
    for qd, row in QD_EXPECTATIONS.items()
}
QD_REMAPS[0xF9118DF6][2][1] = "f8d249fa"

MODEL_EXPECTATION = {
    "source": "0dca625c",
    "alias": "77546f51",
    "source_sha256": "689886d64dc7b86b5c8e991fd199474fc1e7363e89265fd3a4f9ad6783cdb262",
    "native_sha256": "712c112343e837caac52c683cd485197a724925f6c0bcb057dc0d02c2a29a194",
    "model_name": b"hulkpc_xbmodel_0dca625c",
    "counts": {"meshes": 3, "vertices": 6175, "indices": 18138},
    "retail_uv1_witnesses": {"meshes": 6, "vertices": 6005},
    "palette_sizes": [31, 31, 2],
    "required_textures": ["5a61c73a"],
    "required_qd_skeleton_alias": "9916f278",
}

LEVEL_EXPECTATIONS = {
    "179fbec6": "18ba6c51c4247eb2e1cfc9248b730f0e7226bf0a05349e2c3925cb9379b2f158",
    "b6f0bcb8": "40a432ea369bff1f8bb9f690eb24afff561d825be5b81cca23ea76fff258c382",
    "bd709c6d": "ae9645ffeb369996d496301695f7544797428a7ddc3b53574a8f79569b714642",
    "ccde4300": "c98e4b1736bb95b146b0b26459614194ad698d508b9b53d35b4f651beef26dfe",
}


class AuditError(ValueError):
    pass


def require(condition: bool, message: str) -> None:
    if not condition:
        raise AuditError(message)


def sha256(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def read_json(path: Path) -> dict:
    try:
        value = json.loads(path.read_text(encoding="utf-8"))
    except (OSError, UnicodeError, json.JSONDecodeError) as exc:
        raise AuditError(f"cannot read JSON {path}: {exc}") from exc
    require(isinstance(value, dict), f"JSON root is not an object: {path}")
    return value


def parse_qd_bank(data: bytes) -> dict[int, bytes]:
    """Parse the exact HQDDEL1 v1 envelope; reject duplicate, unsorted, truncated records."""
    require(len(data) >= 16, "QD bank is shorter than its header")
    require(data[:8] == QD_BANK_MAGIC, "QD bank magic mismatch")
    version, count = struct.unpack_from("<II", data, 8)
    require(version == QD_BANK_VERSION, f"unsupported QD bank version: {version}")
    require(count == 4, f"expected four candidate QDs, got {count}")
    at = 16
    records: dict[int, bytes] = {}
    previous = -1
    for ordinal in range(count):
        require(len(data) - at >= 8, f"truncated QD record header #{ordinal}")
        qd, size = struct.unpack_from("<II", data, at)
        at += 8
        require(qd > previous, f"QD records are duplicate or unsorted at 0x{qd:08x}")
        previous = qd
        require(size == 336, f"unexpected QD record size for 0x{qd:08x}: {size}")
        require(size <= len(data) - at, f"truncated QD payload for 0x{qd:08x}")
        records[qd] = data[at:at + size]
        at += size
    require(at == len(data), f"trailing bytes after QD bank: {len(data) - at}")
    return records


def audit_qd_candidate(bank: bytes, report: Mapping, *, expected_qds=QD_EXPECTATIONS,
                       expected_remaps=QD_REMAPS,
                       expected_bank_sha256: str | None = QD_BANK_SHA256) -> dict:
    digest = sha256(bank)
    if expected_bank_sha256 is not None:
        require(digest == expected_bank_sha256, "QD bank SHA-256 differs from pinned candidate")
    require(report.get("bank_sha256") == digest, "QD report bank SHA-256 does not match bytes")
    require(report.get("model_sha256") == MODEL_EXPECTATION["native_sha256"],
            "QD report references a different model payload")
    require(report.get("rig_verified") is False, "candidate must remain explicitly unverified for live rig")
    require(report.get("latest_archive_integrated") is False,
            "candidate must not claim latest archive integration")
    require(report.get("runtime_verified") is False,
            "candidate must not claim runtime verification")

    parsed = parse_qd_bank(bank)
    require(set(parsed) == set(expected_qds), "QD bank record IDs differ from the expected candidate")
    report_rows = report.get("records")
    require(isinstance(report_rows, list) and len(report_rows) == len(expected_qds),
            "QD report record list count mismatch")
    by_id = {}
    for row in report_rows:
        try:
            qd = int(row["qd"], 16)
        except (KeyError, TypeError, ValueError) as exc:
            raise AuditError("malformed QD report record ID") from exc
        require(qd not in by_id, f"duplicate QD report record 0x{qd:08x}")
        by_id[qd] = row
    require(set(by_id) == set(expected_qds), "QD report IDs differ from bank IDs")

    checked = []
    for qd, expectation in expected_qds.items():
        payload = parsed[qd]
        row = by_id[qd]
        actual_sha = sha256(payload)
        require(actual_sha == expectation["sha256"], f"QD payload hash mismatch: {qd:08x}")
        require(row.get("sha256") == actual_sha, f"QD report payload hash mismatch: {qd:08x}")
        require(row.get("bytes") == len(payload) == 336, f"QD report byte count mismatch: {qd:08x}")
        model = struct.unpack_from("<I", payload, 188)[0]
        skeleton = struct.unpack_from("<I", payload, 116)[0]
        animation = struct.unpack_from("<I", payload, 136)[0]
        require(model == expectation["model"], f"QD model field mismatch: {qd:08x}")
        require(skeleton == expectation["skeleton"], f"QD skeleton field mismatch: {qd:08x}")
        require(animation == expectation["animation"], f"QD animation field mismatch: {qd:08x}")
        require(row.get("remaps") == expected_remaps[qd],
                f"QD typed-field remap report mismatch: {qd:08x}")
        checked.append({"qd": f"{qd:08x}", "sha256": actual_sha,
                        "model": f"{model:08x}", "skeleton": f"{skeleton:08x}",
                        "animation": f"{animation:08x}"})
    require(report.get("skeleton_bones") == 123, "QD report skeleton bone count differs")
    return {"bank_sha256": digest, "records": checked,
            "rig_verified": False, "latest_archive_integrated": False, "runtime_verified": False}


def audit_model_candidate(model: bytes, report: Mapping, *, expected=MODEL_EXPECTATION) -> dict:
    digest = sha256(model)
    require(digest == expected["native_sha256"], "Hulkbuster model payload SHA-256 mismatch")
    require(expected["model_name"] in model[:128], "Hulkbuster model name marker missing")
    for key in ("source", "alias", "source_sha256", "native_sha256", "counts",
                "retail_uv1_witnesses", "palette_sizes", "required_textures",
                "required_qd_skeleton_alias"):
        require(report.get(key) == expected[key], f"Hulkbuster model report mismatch: {key}")
    require(report.get("legacy_projection_only") is True,
            "model candidate must remain marked as a legacy projection")
    require(report.get("rig_verified") is False, "model candidate must not claim rig verification")
    require(report.get("latest_archive_integrated") is False,
            "model candidate must not claim latest archive integration")
    require(report.get("runtime_verified") is False,
            "model candidate must not claim runtime verification")
    return {"model_sha256": digest, "model": expected["alias"],
            "source_model": expected["source"], "counts": expected["counts"],
            "rig_verified": False, "runtime_verified": False}


def audit_level_candidates(directory: Path, report: Mapping, *, expected=LEVEL_EXPECTATIONS) -> dict:
    require(report.get("actual_levels") == 4, "level report does not describe four actual levels")
    require(report.get("qd_copies") == 7, "level report QD copy count differs")
    require(report.get("inserted") == {"Skeletons": 4, "Havoks": 5, "Models": 6, "Animations": 5},
            "level report inserted-resource census differs")
    require(report.get("latest_archive_integrated") is False,
            "level outputs must not claim latest archive integration")
    require(report.get("popup_legacy_flag") is True,
            "level candidate no longer records its legacy popup flag")
    require(report.get("runtime_verified") is False,
            "level outputs must not claim runtime verification")
    rows = report.get("levels")
    require(isinstance(rows, list) and len(rows) == 4, "level output list count mismatch")
    by_id = {}
    for row in rows:
        level_id = row.get("id")
        require(level_id not in by_id, f"duplicate level ID: {level_id}")
        by_id[level_id] = row
    require(set(by_id) == set(expected), "level report IDs differ from pinned candidate")
    checked = []
    for level_id, expected_sha in expected.items():
        row = by_id[level_id]
        path = directory / f"{level_id}.bin"
        try:
            data = path.read_bytes()
        except OSError as exc:
            raise AuditError(f"missing/unreadable level output {path}: {exc}") from exc
        actual_sha = sha256(data)
        require(actual_sha == expected_sha, f"level payload SHA-256 mismatch: {level_id}")
        require(row.get("output_sha256") == actual_sha,
                f"level report output SHA-256 mismatch: {level_id}")
        checked.append({"level": level_id, "bytes": len(data), "sha256": actual_sha,
                        "qd": row.get("qd", [])})
    return {"levels": checked, "latest_archive_integrated": False, "runtime_verified": False}


def audit_paths(qd_bank_path: Path, qd_report_path: Path, model_path: Path,
                model_report_path: Path, levels_dir: Path, levels_report_path: Path) -> dict:
    qd_report = read_json(qd_report_path)
    model_report = read_json(model_report_path)
    levels_report = read_json(levels_report_path)
    return {
        "format": "HulkPC-Hulkbuster-candidate-integrity-audit-v1",
        "qd": audit_qd_candidate(qd_bank_path.read_bytes(), qd_report),
        "model": audit_model_candidate(model_path.read_bytes(), model_report),
        "level_outputs": audit_level_candidates(levels_dir, levels_report),
        "promotion": {"archive_integration": False, "rig_verification": False,
                      "runtime_verification": False, "installation_approved": False},
    }


def main(argv=None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--qd-bank", required=True, type=Path)
    parser.add_argument("--qd-report", required=True, type=Path)
    parser.add_argument("--model", required=True, type=Path)
    parser.add_argument("--model-report", required=True, type=Path)
    parser.add_argument("--levels-dir", required=True, type=Path)
    parser.add_argument("--levels-report", required=True, type=Path)
    args = parser.parse_args(argv)
    try:
        result = audit_paths(args.qd_bank, args.qd_report, args.model,
                             args.model_report, args.levels_dir, args.levels_report)
    except (AuditError, OSError) as exc:
        print(f"FAIL: {exc}", file=sys.stderr)
        return 1
    print(json.dumps(result, indent=2, sort_keys=True))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
