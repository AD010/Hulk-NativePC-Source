#!/usr/bin/env python3
"""Prepare the exact standalone Diligent Vulkan dependency for Hulk.
Preserve the already reviewed Vulkan fixes; do not add a renderer or upscaler.
"""
import hashlib
from pathlib import Path
import subprocess
import sys

PIN = "074060cfd1db73064d7a18cf40df86af6531520c"
PATCHES = Path(__file__).resolve().parent.parent / "thirdparty" / "diligent-vulkan-patches"

def git(root, *args, **kwargs):
    return subprocess.run(["git", "-C", str(root), *args], check=True,
                          text=True, capture_output=True, **kwargs).stdout.strip()

def main():
    if len(sys.argv) != 2:
        raise SystemExit("Usage: prepare_diligent_vulkan.py DILIGENT_ROOT")
    root = Path(sys.argv[1]).resolve()
    if git(root, "rev-parse", "HEAD") != PIN:
        raise SystemExit("Incorrect standalone DiligentCore source pin")
    patches = sorted(PATCHES.glob("*.patch"))
    if len(patches) != 9:
        raise SystemExit("Incomplete reviewed Vulkan patch series")
    series = hashlib.sha256()
    for patch in patches:
        series.update(patch.name.encode())
        series.update(patch.read_bytes())
    stamp = Path(git(root, "rev-parse", "--absolute-git-dir")) / "hulk-vulkan-patches.stamp"
    status = git(root, "status", "--porcelain", "--untracked-files=no", "--ignore-submodules=all")
    if status:
        if stamp.is_file() and stamp.read_text().strip() == series.hexdigest():
            # Verify every expected hunk remains present, not only the stamp.
            for patch in patches:
                git(root, "apply", "--reverse", "--check", str(patch))
            print("Hulk standalone Vulkan patches already installed")
            return
        raise SystemExit("DiligentCore contains unreviewed tracked changes")
    # Apply in order: subsequent patches may require the preceding hunks.
    for patch in patches:
        git(root, "apply", "--check", str(patch))
        git(root, "apply", str(patch))
    stamp.write_text(series.hexdigest() + "\n")
    print("Hulk standalone Vulkan patches installed")

if __name__ == "__main__":
    main()
