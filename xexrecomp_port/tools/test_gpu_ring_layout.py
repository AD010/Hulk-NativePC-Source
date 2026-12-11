#!/usr/bin/env python3
"""Compile guest command-ring offset assertions against the pinned USA profile."""
import argparse
from pathlib import Path
import subprocess
import tempfile
import tomllib

EXPECTED = {
    "Device_RingWrite": 0x30,
    "Device_RingSegmentEnd": 0x34,
    "Device_RingLimit": 0x38,
    "Device_RingBase": 0x3A38,
    "Device_RingSegment": 0x3A40,
    "Device_RingSegmentStart": 0x3A50,
    "Device_RingSegmentCursor": 0x3A54,
    "Device_RingSegmentCursorLimit": 0x3A58,
}

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--compiler", required=True)
    parser.add_argument("--sanitize", action="store_true")
    args = parser.parse_args()
    root = Path(__file__).resolve().parents[1]
    with (root / "profile" / "6534" / "layout.toml").open("rb") as stream:
        layout = tomllib.load(stream)["layout"]
    for key, value in EXPECTED.items():
        if layout.get(key) != value:
            raise SystemExit(f"USA XDK 6534 ring profile mismatch: {key}")
    fixture = root / "tests" / "gpu_ring_layout_test.cpp"
    include = root / "src" / "sdk"
    with tempfile.TemporaryDirectory(prefix="hulk-gpu-ring-layout-") as directory:
        exe = Path(directory) / "gpu_ring_layout_test"
        flags = ["-std=c++20", "-O1", "-UNDEBUG", "-Wall", "-Wextra", "-Werror",
                 "-pedantic", "-mno-avx", "-mno-avx2"]
        if args.sanitize:
            flags += ["-fsanitize=address,undefined", "-fno-omit-frame-pointer"]
        subprocess.run([args.compiler, *flags, "-I", str(include), str(fixture), "-o", str(exe)], check=True)
        subprocess.run([str(exe)], check=True)

if __name__ == "__main__":
    main()
