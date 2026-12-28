#!/usr/bin/env python3
"""Compile and exercise the shared native save transaction on a real filesystem."""
import argparse
import os
from pathlib import Path
import subprocess
import tempfile

def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("sdk", type=Path)
    p.add_argument("--compiler", required=True)
    a = p.parse_args()
    fixture = Path(__file__).resolve().parent.parent / "tests/native_save_slot_test.cpp"
    with tempfile.TemporaryDirectory(prefix="hulk-save-test-") as directory:
        exe = Path(directory) / "native_save_slot.exe"
        libs = ["-lshell32", "-lole32", "-luuid"] if os.name == "nt" else []
        subprocess.run([a.compiler, "-std=c++20", "-O1", "-UNDEBUG", "-Wall", "-Wextra", "-Werror",
                        "-mno-avx", "-mno-avx2", "-I", str(a.sdk / "runtime/xam"),
                        str(fixture), *libs, "-o", str(exe)], check=True)
        subprocess.run([str(exe)], check=True)

if __name__ == "__main__":
    main()
