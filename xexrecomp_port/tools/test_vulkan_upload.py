#!/usr/bin/env python3
"""Exercise real patched native Vulkan upload methods with allocation failure injection."""
import argparse
from pathlib import Path
import subprocess
import tempfile
from patch_sdk_6534_events import VULKAN_UPLOAD_PAIRS

def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("sdk", type=Path)
    p.add_argument("--compiler", required=True)
    a = p.parse_args()
    source = (a.sdk / "runtime/gpu/vulkan.cpp").read_text(encoding="utf-8")
    methods = []
    for old, new in VULKAN_UPLOAD_PAIRS:
        if source.count(new) != 1 or old in source:
            raise ValueError("Native Vulkan upload patch drift: " + old.splitlines()[0])
        if new.startswith(("Alloc VulkanBackend::Take(", "bool VulkanBackend::UploadDirectIndices(")):
            methods.append(new)
    if len(methods) != 2:
        raise ValueError("Expected two native upload methods")
    fixture = Path(__file__).resolve().parent.parent / "tests/vulkan_upload_test.cpp"
    with tempfile.TemporaryDirectory(prefix="hulk-vulkan-upload-") as directory:
        tmp = Path(directory)
        (tmp / "methods.inc").write_text("\n\n".join(methods) + "\n", encoding="utf-8")
        exe = tmp / "vulkan_upload.exe"
        subprocess.run([a.compiler, "-std=c++20", "-O1", "-UNDEBUG", "-Wall", "-Wextra",
                        "-Werror", "-mno-avx", "-mno-avx2", "-I", str(tmp),
                        str(fixture), "-o", str(exe)], check=True)
        subprocess.run([str(exe)], check=True)

if __name__ == "__main__":
    main()
