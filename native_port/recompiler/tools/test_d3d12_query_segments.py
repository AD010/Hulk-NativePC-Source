#!/usr/bin/env python3
"""Compile real patched D3D12 query methods against checked mock API ordering."""
import argparse
from pathlib import Path
import re
import subprocess
import tempfile

METHODS = (
    "WaitNativeFence", "CloseOpenQuerySegments", "CollectOpenQuerySegments",
    "ResumeOpenQuerySegments", "KickNative", "BeginQuery", "EndQuery",
    "WaitForEventQuery", "QueryResult", "Submit", "Kick",
)

def extract(source, name):
    matches = list(re.finditer(r"(?m)^(?:bool|void) D3D12Backend::" + name + r"\(", source))
    if len(matches) != 1:
        raise ValueError("Unexpected D3D12 query method: " + name)
    start = matches[0].start()
    return source[start:source.index("\n}", start) + 2]

def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("sdk", type=Path)
    p.add_argument("--compiler", required=True)
    p.add_argument("--sanitize", action="store_true")
    a = p.parse_args()
    src = (a.sdk / "runtime/gpu/d3d12.cpp").read_text(encoding="utf-8")
    fixture = Path(__file__).resolve().parent.parent / "tests/d3d12_query_segments_test.cpp"
    with tempfile.TemporaryDirectory(prefix="hulk-d3d12-segments-") as tmp:
        tmp = Path(tmp)
        (tmp / "methods.inc").write_text("\n\n".join(extract(src, name) for name in METHODS), encoding="utf-8")
        exe = tmp / "query_segments.exe"
        flags = ["-std=c++20", "-O1", "-UNDEBUG", "-Wall", "-Wextra", "-Werror", "-mno-avx", "-mno-avx2"]
        if a.sanitize:
            flags += ["-fsanitize=address,undefined", "-fno-omit-frame-pointer"]
        subprocess.run([a.compiler, *flags, "-I", str(tmp), str(fixture), "-o", str(exe)], check=True)
        subprocess.run([str(exe)], check=True)

if __name__ == "__main__":
    main()
