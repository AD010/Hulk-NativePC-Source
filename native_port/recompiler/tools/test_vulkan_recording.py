#!/usr/bin/env python3
"""Compile the actual pinned, patched Vulkan Begin and Submit methods with failure injection."""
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
    source = (a.sdk / "runtime/gpu/vulkan.cpp").read_text(encoding="utf-8")
    matches = list(re.finditer(r"(?m)^bool VulkanBackend::Begin\(\) \{", source))
    if len(matches) != 1 or re.search(r"(?m)^\s*Begin\(\);", source):
        raise ValueError("Unexpected or unchecked Vulkan recording begin")
    start = matches[0].start()
    method = source[start:source.index("\n}", start) + 2]
    fixture = Path(__file__).resolve().parent.parent / "tests/vulkan_recording_test.cpp"
    with tempfile.TemporaryDirectory(prefix="hulk-vulkan-recording-") as directory:
        tmp = Path(directory)
        (tmp / "methods.inc").write_text(method + "\n", encoding="utf-8")
        exe = tmp / "vulkan_recording.exe"
        subprocess.run([a.compiler, "-std=c++20", "-O1", "-UNDEBUG", "-Wall", "-Wextra",
                        "-Werror", "-mno-avx", "-mno-avx2", "-I", str(tmp),
                        str(fixture), "-o", str(exe)], check=True)
        subprocess.run([str(exe)], check=True)
        matches = list(re.finditer(r"(?m)^void VulkanBackend::Submit\(", source))
        if len(matches) != 1:
            raise ValueError("Unexpected Vulkan submission method")
        start = matches[0].start()
        method = source[start:source.index("\n}", start) + 2]
        (tmp / "methods.inc").write_text(method + "\n", encoding="utf-8")
        fixture = fixture.with_name("vulkan_submit_test.cpp")
        exe = tmp / "vulkan_submit.exe"
        subprocess.run([a.compiler, "-std=c++20", "-O1", "-UNDEBUG", "-Wall", "-Wextra",
                        "-Werror", "-mno-avx", "-mno-avx2", "-I", str(tmp),
                        str(fixture), "-o", str(exe)], check=True)
        subprocess.run([str(exe)], check=True)

if __name__ == "__main__":
    main()
