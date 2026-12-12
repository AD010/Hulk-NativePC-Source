#!/usr/bin/env python3
"""Audit PE dependencies from only the EXE and DLLs shipped in the static runtime ZIP."""
import argparse
from pathlib import Path, PurePosixPath
import shutil
import sys
import tempfile
import zipfile

CI = Path(__file__).resolve().parents[2] / "ci"
sys.path.insert(0, str(CI))

from audit_hulk_runtime_imports import audit_directory


FORBIDDEN_IMPORTS = frozenset({
    "hulkxexnative.dll",
    "hulkxexnative_code.dll",
    "rexruntime.dll",
    "rexgpu-xenos.dll",
    "rexglue.dll",
    "nativexrenderer.dll",
    "xenia.dll",
    "xenia-canary.dll",
})


def validate_report(report: dict) -> None:
    unresolved = sorted(set(report.get("unresolved_external", [])))
    if unresolved:
        raise ValueError("Unbundled non-system PE dependencies: " + ", ".join(unresolved))
    found = sorted({
        dependency.casefold()
        for imports in report.get("binaries", {}).values()
        for dependency in imports
        if dependency.casefold() in FORBIDDEN_IMPORTS
    })
    if found:
        raise ValueError("Forbidden ReX/Xenos/Xenia/guest sidecar imports: " + ", ".join(found))


def audit_archive(archive_path: Path) -> dict:
    if shutil.which("dumpbin") is None:
        raise RuntimeError("MSVC dumpbin.exe unavailable; run in the VS developer environment")
    with zipfile.ZipFile(archive_path) as archive:
        pe_members = []
        for info in archive.infolist():
            name = info.filename
            if PurePosixPath(name).name != name or info.is_dir():
                continue
            if PurePosixPath(name).suffix.casefold() in (".exe", ".dll"):
                if info.file_size <= 0:
                    raise ValueError(f"Empty PE package member: {name}")
                pe_members.append((name, archive.read(name)))
        if not pe_members:
            raise ValueError("Static runtime ZIP contains no EXE or DLL members")
    with tempfile.TemporaryDirectory(prefix="hulk-static-runtime-pe-") as tmp:
        root = Path(tmp)
        for name, data in pe_members:
            (root / name).write_bytes(data)
        report = audit_directory(root)
    validate_report(report)
    print("[HULK/XEXRECOMP/PE] Imported VC runtimes:",
          ", ".join(report["requires_system_vc_redist"]) or "none")
    print("[HULK/XEXRECOMP/PE] Unresolved external DLLs: none")
    print("[HULK/XEXRECOMP/PE] ReX/Xenos/Xenia/guest sidecar imports: none")
    return report


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("archive", type=Path)
    args = parser.parse_args()
    if not args.archive.is_file():
        parser.error("runtime ZIP does not exist")
    audit_archive(args.archive)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
