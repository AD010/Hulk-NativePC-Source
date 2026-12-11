#!/usr/bin/env python3
"""Compile and run the source-reconstructed USA type-9 query reduction."""
import argparse
from pathlib import Path
import subprocess
import tempfile


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--compiler", required=True)
    args = parser.parse_args()

    root = Path(__file__).resolve().parents[1]
    fixture = root / "tests" / "occlusion_record_test.cpp"
    include = root / "src" / "sdk"
    import tomllib
    with (root / "profile" / "6534" / "layout.toml").open("rb") as stream:
        layout = tomllib.load(stream)["layout"]
    expected = {"Query_OcclusionDataAddress": 0x1C, "Query_OcclusionTileCount": 0x94}
    if any(layout.get(key) != value for key, value in expected.items()):
        raise SystemExit("USA XDK 6534 type-9 query layout regression")

    with tempfile.TemporaryDirectory(prefix="hulk-occlusion-record-") as directory:
        executable = Path(directory) / "occlusion_record_test"
        flags = [
            "-std=c++20", "-O1", "-UNDEBUG", "-Wall", "-Wextra", "-Werror",
            "-pedantic", "-mno-avx", "-mno-avx2",
        ]
        subprocess.run(
            [args.compiler, *flags, "-I", str(include), str(fixture), "-o", str(executable)],
            check=True,
        )
        subprocess.run([str(executable)], check=True)


if __name__ == "__main__":
    main()
