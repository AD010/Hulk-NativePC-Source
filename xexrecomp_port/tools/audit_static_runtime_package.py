#!/usr/bin/env python3
"""Audit only the executable and DLLs shipped in the static NativePC ZIP."""
import argparse
from pathlib import Path
import sys

CI = Path(__file__).resolve().parents[2] / "ci"
sys.path.insert(0, str(CI))

from verify_hulk_release import report_runtime_imports_in_zip


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("archive", type=Path)
    args = parser.parse_args()
    if not args.archive.is_file():
        parser.error("runtime ZIP does not exist")
    # Reuse the existing PE dependency auditor. Strict embedded-sync mode
    # requires dumpbin, fails unresolved non-system imports, and rejects
    # rexgpu-* imports. The package allowlist already rejects ReX DLLs and
    # sidecar game-code binaries before this import audit is reached.
    report_runtime_imports_in_zip(args.archive, embedded_guest_sync=True)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
