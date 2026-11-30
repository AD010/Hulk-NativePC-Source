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

def diff_digest(root):
    # Binary output is stable across Windows console encodings. Verify the
    # exact cumulative tracked diff; individual reverse checks can conflict
    # when a later patch edits the same Vulkan source hunk.
    raw = subprocess.run(["git", "-C", str(root), "diff", "HEAD", "--binary",
                          "--no-ext-diff", "--ignore-submodules=all"],
                         check=True, capture_output=True).stdout
    return hashlib.sha256(raw).hexdigest()


def main():
    if len(sys.argv) != 2:
        raise SystemExit("Usage: prepare_diligent_vulkan.py DILIGENT_ROOT")
    root = Path(sys.argv[1]).resolve()
    if git(root, "rev-parse", "HEAD") != PIN:
        raise SystemExit("Incorrect standalone DiligentCore source pin")
    patches = sorted(PATCHES.glob("*.patch"))
    if len(patches) != 10:
        raise SystemExit("Incomplete reviewed Vulkan patch series")
    series = hashlib.sha256()
    for patch in patches:
        series.update(patch.name.encode())
        series.update(patch.read_bytes())
    stamp = Path(git(root, "rev-parse", "--absolute-git-dir")) / "hulk-vulkan-patches.stamp"
    status = git(root, "status", "--porcelain", "--untracked-files=no", "--ignore-submodules=all")
    if status:
        expected = series.hexdigest() + "\n" + diff_digest(root)
        if stamp.is_file() and stamp.read_text().strip() == expected:
            print("Hulk standalone Vulkan patches already installed")
            return
        raise SystemExit("DiligentCore contains unreviewed tracked changes")
    # Apply in order: subsequent patches may require the preceding hunks.
    # The checkout was pristine above. On any failure, reverse only the
    # patches this invocation successfully applied, preserving user files.
    applied = []
    try:
        for patch in patches:
            git(root, "apply", "--check", str(patch))
            git(root, "apply", str(patch))
            applied.append(patch)
        stamp.write_text(series.hexdigest() + "\n" + diff_digest(root) + "\n")
    except Exception:
        for patch in reversed(applied):
            git(root, "apply", "--reverse", str(patch))
        raise
    print("Hulk standalone Vulkan patches installed")

if __name__ == "__main__":
    main()
