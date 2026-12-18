#!/usr/bin/env python3
"""Compile and run the original XMA packet framing regression."""
from pathlib import Path
import os
import shutil
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
SOURCE = ROOT / "ci" / "eor_xma_packet_stream_test.cpp"
INCLUDE = ROOT / "native_port" / "src"


def main() -> int:
    if os.name == "nt":
        compiler = shutil.which("clang-cl") or shutil.which("cl")
        if not compiler:
            raise RuntimeError("A configured MSVC or clang-cl compiler is required")
        with tempfile.TemporaryDirectory(prefix="hulk-xma-packets-") as temporary:
            output = Path(temporary) / "eor_xma_packet_stream_test.exe"
            command = [
                compiler, "/nologo", "/std:c++20", "/EHsc", "/W4", "/WX",
                "/UNDEBUG", f"/I{INCLUDE}", str(SOURCE), f"/Fe:{output}",
            ]
            subprocess.run(command, cwd=ROOT, check=True)
            subprocess.run([str(output)], cwd=ROOT, check=True)
        return 0

    compiler = shutil.which("clang++") or shutil.which("g++")
    if not compiler:
        raise RuntimeError("clang++ or g++ is required for the XMA packet regression")
    with tempfile.TemporaryDirectory(prefix="hulk-xma-packets-") as temporary:
        output = Path(temporary) / "eor_xma_packet_stream_test"
        command = [
            compiler, "-std=c++20", "-Wall", "-Wextra", "-Werror", "-pedantic",
            "-UNDEBUG", "-I", str(INCLUDE), str(SOURCE), "-o", str(output),
        ]
        subprocess.run(command, cwd=ROOT, check=True)
        subprocess.run([str(output)], cwd=ROOT, check=True)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
