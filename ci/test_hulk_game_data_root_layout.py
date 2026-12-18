#!/usr/bin/env python3
"""Compile and run the production NativePC USA game-data root normalizer."""
from __future__ import annotations

import shutil
import subprocess
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SOURCE = ROOT / "ci" / "eor_game_data_root_layout_test.cpp"


def main() -> int:
    compiler = shutil.which("clang++") or shutil.which("g++")
    if compiler is None:
        raise SystemExit("No C++20 compiler available for NativePC data-root regression")
    with tempfile.TemporaryDirectory(prefix="hulk-data-root-test-") as directory:
        executable = Path(directory) / ("hulk-data-root-test.exe" if __import__("os").name == "nt"
                                        else "hulk-data-root-test")
        command = [
            compiler, "-std=c++20", "-Wall", "-Wextra", "-Werror",
            str(SOURCE), "-o", str(executable),
        ]
        compiled = subprocess.run(command, cwd=ROOT, check=False)
        if compiled.returncode:
            raise SystemExit(compiled.returncode)
        executed = subprocess.run([str(executable)], cwd=ROOT, check=False)
        if executed.returncode:
            raise SystemExit(executed.returncode)
    print("[HULK/DATA-ROOT] C++ normalization passed: game root, Data, direct INDEX.IND, "
          "legacy DATA/XENON/USENGLISH; non-USA index rejected.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
