#!/usr/bin/env python3
"""Compile the actual direct renderer blend assignment with the shared EoR header."""
import argparse
from pathlib import Path
import subprocess
import tempfile
from patch_sdk_6534_events import BLEND_PAIRS, BLEND_RENDERERS

ROOT = Path(__file__).resolve().parents[3]

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--compiler", required=True)
    parser.add_argument("--sdk", type=Path)
    parser.add_argument("--sanitize", action="store_true")
    args = parser.parse_args()
    before, assignment = BLEND_PAIRS[1]
    include = BLEND_PAIRS[0][1]
    header = ROOT / "native_port/src/eor_original_blend.h"
    if args.sdk is not None:
        copied = args.sdk / "runtime/gpu/eor_original_blend.h"
        if copied.read_bytes() != header.read_bytes():
            raise ValueError("Direct XEX blend header differs from EoR")
        for path in BLEND_RENDERERS:
            source = (args.sdk / path).read_text(encoding="utf-8")
            if source.count(assignment) != 1 or before in source or source.count(include) != 1:
                raise ValueError("Direct XEX blend assignment drift: " + path)
        header = copied
    with tempfile.TemporaryDirectory(prefix="hulk-xex-blend-") as td:
        temp = Path(td)
        (temp / "assignment.inc").write_text(assignment + "\n", encoding="utf-8")
        exe = temp / "blend-test.exe"
        flags = ["-std=c++20", "-O1", "-UNDEBUG", "-Wall", "-Wextra", "-Werror",
                 "-mno-avx", "-mno-avx2"]
        if args.sanitize:
            flags += ["-g", "-fsanitize=address,undefined"]
        subprocess.run([args.compiler, *flags, "-I", str(header.parent), "-I", td,
                        str(ROOT / "native_port/recompiler/tests/alpha_blend_sdk_test.cpp"),
                        "-o", str(exe)], check=True)
        subprocess.run([str(exe)], check=True)

if __name__ == "__main__":
    main()
