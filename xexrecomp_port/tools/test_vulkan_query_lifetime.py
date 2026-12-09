#!/usr/bin/env python3
"""Compile actual patched Vulkan query restart and timeline retirement methods."""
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
    methods = []
    for name in ("BeginQuery", "EndQuery", "RecycleFrame", "Completed", "WaitValue", "WaitForEventQuery"):
        matches = list(re.finditer(r"(?m)^(?:uint64_t|bool|void) VulkanBackend::" + name + r"\(", source))
        if len(matches) != 1:
            raise ValueError("Unexpected Vulkan method: " + name)
        start = matches[0].start()
        methods.append(source[start:source.index("\n}", start) + 2])
    fixture = Path(__file__).resolve().parent.parent / "tests/vulkan_query_lifetime_test.cpp"
    with tempfile.TemporaryDirectory(prefix="hulk-vulkan-lifetime-") as directory:
        tmp = Path(directory)
        (tmp / "methods.inc").write_text("\n\n".join(methods), encoding="utf-8")
        exe = tmp / "vulkan_lifetime.exe"
        subprocess.run([a.compiler, "-std=c++20", "-O1", "-UNDEBUG", "-Wall", "-Wextra", "-Werror", "-mno-avx", "-mno-avx2", "-I", str(tmp), str(fixture), "-o", str(exe)], check=True)
        subprocess.run([str(exe)], check=True)
        methods = []
        for name in ("LatchCpuRead", "ReadBackResolve", "LandCpuReads", "WaitForEventQuery"):
            matches = list(re.finditer(r"(?m)^(?:bool|void) VulkanBackend::" + name + r"\(", source))
            if len(matches) != 1:
                raise ValueError("Unexpected Vulkan readback method: " + name)
            start = matches[0].start()
            methods.append(source[start:source.index("\n}", start) + 2])
        # Compile the actual production CpuRead layout, not a duplicate fixture.
        start = source.index("struct CpuRead {")
        layout = source[start:source.index("\n};", start) + 3]
        (tmp / "readback_layout.inc").write_text(layout + "\n", encoding="utf-8")
        (tmp / "methods.inc").write_text("\n\n".join(methods) + "\n", encoding="utf-8")
        fixture = fixture.with_name("vulkan_readback_test.cpp")
        exe = tmp / "vulkan_readback.exe"
        subprocess.run([a.compiler, "-std=c++20", "-O1", "-UNDEBUG", "-Wall", "-Wextra",
                        "-Werror", "-mno-avx", "-mno-avx2", "-I", str(tmp),
                        str(fixture), "-o", str(exe)], check=True)
        subprocess.run([str(exe)], check=True)
if __name__ == "__main__":
    main()
