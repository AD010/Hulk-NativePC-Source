#!/usr/bin/env python3
"""Exercise the actual patched Vulkan stream upload and chunk ownership."""
import argparse
from pathlib import Path
import subprocess
import tempfile
from patch_sdk_6534_events import VULKAN_STREAM_PAIRS, VULKAN_UPLOAD_PAIRS

def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("sdk", type=Path)
    p.add_argument("--compiler", required=True)
    a = p.parse_args()
    source = (a.sdk / "runtime/gpu/vulkan.cpp").read_text(encoding="utf-8")
    methods = {}
    for old, new in VULKAN_STREAM_PAIRS + VULKAN_UPLOAD_PAIRS:
        if source.count(new) != 1 or old in source:
            raise ValueError("Vulkan stream/upload source drift: " + old.splitlines()[0])
        for prefix, name in (("Alloc VulkanBackend::Take(", "take.inc"),
                             ("bool VulkanBackend::UploadStreams(", "streams.inc")):
            if new.startswith(prefix):
                methods[name] = new
    if set(methods) != {"take.inc", "streams.inc"}:
        raise ValueError("Expected actual Vulkan chunk and stream methods")
    fixture = Path(__file__).resolve().parent.parent / "tests/vulkan_streams_test.cpp"
    with tempfile.TemporaryDirectory(prefix="hulk-vulkan-streams-") as directory:
        tmp = Path(directory)
        for name, method in methods.items():
            (tmp / name).write_text(method + "\n", encoding="utf-8")
        exe = tmp / "vulkan_streams.exe"
        subprocess.run([a.compiler, "-std=c++20", "-O1", "-UNDEBUG", "-Wall", "-Wextra",
                        "-Werror", "-mno-avx", "-mno-avx2", "-I", str(tmp),
                        str(fixture), "-o", str(exe)], check=True)
        subprocess.run([str(exe)], check=True)

if __name__ == "__main__":
    main()
