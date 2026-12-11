#!/usr/bin/env python3
"""Build a compiler-free standalone NativePC package from an actual Windows build."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import zipfile


def package(build, crt, project, output, revision, xex_sha256):
    if not re.fullmatch(r"[0-9a-f]{40}", revision):
        raise ValueError("Expected exact source commit SHA")
    if not re.fullmatch(r"[0-9a-fA-F]{64}", xex_sha256):
        raise ValueError("Expected the authenticated USA XEX SHA-256")
    files = {}

    def add(name, path):
        if name in files or not path.is_file() or path.is_symlink() or path.stat().st_size == 0:
            raise ValueError(f"Missing, duplicate or invalid runtime member: {name}")
        files[name] = path

    for name in ("Hulk.exe", "Hulk.dll", "dxcompiler.dll", "dxil.dll", "FFmpeg-LICENSE.txt"):
        add(name, build / name)
    for pattern in ("avcodec-*.dll", "avutil-*.dll", "swresample-*.dll"):
        matches = sorted(build.glob(pattern))
        if len(matches) != 1:
            raise ValueError(f"Expected exactly one {pattern}")
        add(matches[0].name, matches[0])
    for name in ("msvcp140.dll", "vcruntime140.dll", "vcruntime140_1.dll"):
        add(name, crt / name)
    add("LICENSE.upstream.txt", project / "LICENSE.upstream.txt")
    add("NATIVEPC-RUNTIME-README.txt", project / "NATIVEPC-RUNTIME-README.txt")

    hashes = {}
    for name, path in files.items():
        with path.open("rb") as stream:
            hashes[name] = hashlib.file_digest(stream, "sha256").hexdigest()

    manifest = {
        "revision": revision,
        "executable": "Hulk.exe",
        "game_code": "Hulk.dll",
        "game_code_mode": "prebuilt-only; no end-user compiler",
        "cpu_baseline": "x86-64-v3 (AVX2)",
        "authenticated_input": {"filename": "default.xex", "sha256": xex_sha256.lower()},
        "status": "standalone XEXRecomp integration candidate; EoR/gameplay parity not certified",
        "sha256": hashes,
    }
    output.parent.mkdir(parents=True, exist_ok=True)
    temp = output.with_suffix(".tmp")
    try:
        with zipfile.ZipFile(temp, "w", compression=zipfile.ZIP_DEFLATED, compresslevel=4) as z:
            for name, path in sorted(files.items()):
                z.write(path, name)
            z.writestr("assets/", "")
            z.writestr("NATIVEPC-MANIFEST.json", json.dumps(manifest, indent=2) + "\n")
        with zipfile.ZipFile(temp) as z:
            expected = set(files) | {"assets/", "NATIVEPC-MANIFEST.json"}
            if z.testzip() or set(z.namelist()) != expected:
                raise ValueError("NativePC standalone archive verification failed")
            if any(name.startswith(("compiler/", "generated/")) for name in z.namelist()):
                raise ValueError("Compiler payload or generated C++ leaked into runtime package")
            if any(name.startswith("assets/") and name != "assets/" for name in z.namelist()):
                raise ValueError("Original game data leaked into runtime package")
        temp.replace(output)
    finally:
        temp.unlink(missing_ok=True)
    print(f"NativePC standalone archive: {len(files)} allowlisted files, {output.stat().st_size} bytes")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("build", "crt", "project", "output"):
        parser.add_argument("--" + name, type=Path, required=True)
    parser.add_argument("--revision", required=True)
    parser.add_argument("--xex-sha256", required=True)
    args = parser.parse_args()
    package(args.build, args.crt, args.project, args.output, args.revision, args.xex_sha256)


if __name__ == "__main__":
    main()
