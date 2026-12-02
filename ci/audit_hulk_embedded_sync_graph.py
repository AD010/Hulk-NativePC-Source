#!/usr/bin/env python3
"""Verify the actual SDK compile graph for the provider-free embedded sync.

No claim about rendering correctness or final PE imports. Reject GPU plugin
entrypoints and backend source files in the embedded synchronization target.
"""
import argparse
import json
import re
from pathlib import Path

TARGET = re.compile(r"(?:^|[/\s])CMakeFiles/rexgpu-xenos[.]dir/", re.I)
REQUIRED = {"hulk_guest_sync.cpp", "command_processor.cpp", "graphics_system.cpp",
            "register_file.cpp", "pipeline/shader/shader.cpp"}


def audit(entries, root):
    root = str(root).replace("\\", "/").rstrip("/").lower() + "/src/graphics/"
    found = set()
    unexpected = set()
    for entry in entries:
        cmd = " ".join(entry.get("arguments", [])) or entry.get("command", "")
        # Some compile databases provide output separately. Check both.
        owner = (entry.get("output", "") + " " + cmd).replace("\\", "/")
        if not TARGET.search(owner):
            continue
        path = entry["file"].replace("\\", "/").lower()
        if not path.startswith(root):
            # CMake PCH wrappers are generated, not original GPU sources.
            if path.rsplit("/", 1)[-1].startswith("cmake_pch."):
                continue
            unexpected.add("non-graphics target source")
            continue
        rel = path[len(root):]
        found.add(rel)
        if (rel == "plugin_main.cpp" or rel.startswith(("vulkan/", "d3d12/"))
                or rel.startswith(("pipeline/shader/spirv", "pipeline/shader/dxbc"))):
            unexpected.add(rel)
    missing = REQUIRED - found
    return found, missing, unexpected


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("database", type=Path)
    p.add_argument("sdk", type=Path)
    args = p.parse_args()
    found, missing, unexpected = audit(json.loads(args.database.read_text(encoding="utf-8")), args.sdk.resolve())
    print(f"[HULK/EMBEDDED-SYNC] SDK GPU target sources={len(found)}, missing={len(missing)}, forbidden={len(unexpected)}")
    if missing or unexpected:
        raise SystemExit("Embedded sync graph violation: " + ", ".join(sorted(missing | unexpected)))


if __name__ == "__main__":
    main()
