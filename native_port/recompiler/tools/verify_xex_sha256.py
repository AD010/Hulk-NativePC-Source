#!/usr/bin/env python3
"""Authenticate the privately supplied USA XEX against its pinned SHA-256."""

import argparse
import hashlib
from pathlib import Path
import re
import sys


_SHA256 = re.compile(r"^[0-9a-fA-F]{64}$")


def verify_xex(path: Path, expected: str) -> str:
    """Return the actual SHA-256 or raise ValueError on any mismatch."""
    expected = expected.strip().lower()
    if not _SHA256.fullmatch(expected):
        raise ValueError("expected SHA-256 must contain exactly 64 hexadecimal characters")
    if not path.is_file() or path.is_symlink():
        raise ValueError("USA XEX input is missing or is not a regular file")
    with path.open("rb") as stream:
        actual = hashlib.file_digest(stream, "sha256").hexdigest()
    if actual != expected:
        raise ValueError(f"USA XEX SHA-256 mismatch: {actual}")
    return actual


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--file", type=Path, required=True)
    parser.add_argument("--expected", required=True)
    args = parser.parse_args()
    try:
        digest = verify_xex(args.file, args.expected)
    except (OSError, ValueError) as error:
        print(f"[HULK/XEXRECOMP] XEX authentication failed: {error}", file=sys.stderr)
        return 1
    print(f"[HULK/XEXRECOMP] Authenticated USA XEX SHA-256: {digest}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
