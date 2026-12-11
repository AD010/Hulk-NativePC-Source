#!/usr/bin/env python3
"""Compile the actual patched kernel native stage operations on real files."""
import argparse
from pathlib import Path
import re
import subprocess
import tempfile

def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("sdk", type=Path)
    p.add_argument("--compiler", required=True)
    a = p.parse_args()
    source = (a.sdk / "runtime/kernel/files.cpp").read_text(encoding="utf-8")
    methods = []
    for name in ("MountNativeSaveStage", "CloseNativeSaveStage", "Seek", "Resize"):
        matches = list(re.finditer(r"(?m)^bool " + name + r"\(", source))
        if len(matches) != 1:
            raise ValueError("Unexpected native stage operation: " + name)
        start = matches[0].start()
        methods.append(source[start:source.index("\n}", start) + 2])
    fixture = Path(__file__).resolve().parent.parent / "tests/native_save_stage_test.cpp"
    with tempfile.TemporaryDirectory(prefix="hulk-native-stage-") as directory:
        tmp = Path(directory)
        (tmp / "methods.inc").write_text("\n\n".join(methods) + "\n", encoding="utf-8")
        exe = tmp / "native_stage.exe"
        subprocess.run([a.compiler, "-std=c++20", "-O1", "-UNDEBUG", "-Wall", "-Wextra",
                        "-Werror", "-D_CRT_SECURE_NO_WARNINGS", "-mno-avx", "-mno-avx2",
                        "-I", str(tmp),
                        str(fixture), "-o", str(exe)], check=True)
        run = tmp / "run"
        run.mkdir()
        subprocess.run([str(exe), str(run)], check=True)

if __name__ == "__main__":
    main()
