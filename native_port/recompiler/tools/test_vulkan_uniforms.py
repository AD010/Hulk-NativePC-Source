#!/usr/bin/env python3
"""Exercise actual emitted Vulkan dynamic uniform binding methods."""
import argparse
from pathlib import Path
import subprocess
import tempfile
from patch_sdk_6534_events import VULKAN_UNIFORM_PAIRS, VULKAN_UPLOAD_PAIRS, VULKAN_STREAM_PAIRS

def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("sdk", type=Path)
    p.add_argument("--compiler", required=True)
    a = p.parse_args()
    source = (a.sdk / "runtime/gpu/vulkan.cpp").read_text(encoding="utf-8")
    for old, new in VULKAN_UNIFORM_PAIRS + VULKAN_UPLOAD_PAIRS + VULKAN_STREAM_PAIRS:
        if source.count(new) != 1 or old in source:
            raise ValueError("Vulkan uniform/upload source drift: " + old.splitlines()[0])
    methods = [new for _, new in VULKAN_UNIFORM_PAIRS if new.startswith("bool VulkanBackend::")]
    take = [new for _, new in VULKAN_UPLOAD_PAIRS if new.startswith("Alloc VulkanBackend::Take(")]
    if len(methods) != 3 or len(take) != 1:
        raise ValueError("Expected actual Vulkan uniform and chunk methods")
    fixture = Path(__file__).resolve().parent.parent / "tests/vulkan_uniforms_test.cpp"
    with tempfile.TemporaryDirectory(prefix="hulk-vulkan-uniforms-") as directory:
        tmp = Path(directory)
        (tmp / "methods.inc").write_text("\n\n".join(methods) + "\n", encoding="utf-8")
        (tmp / "take.inc").write_text(take[0] + "\n", encoding="utf-8")
        exe = tmp / "vulkan_uniforms.exe"
        subprocess.run([a.compiler, "-std=c++20", "-O1", "-UNDEBUG", "-Wall", "-Wextra",
                        "-Werror", "-mno-avx", "-mno-avx2", "-I", str(tmp),
                        str(fixture), "-o", str(exe)], check=True)
        subprocess.run([str(exe)], check=True)

if __name__ == "__main__":
    main()
