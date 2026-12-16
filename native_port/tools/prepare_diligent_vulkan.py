#!/usr/bin/env python3
"""Prepare the exact standalone Diligent Vulkan dependency for Hulk.
Preserve the reviewed Vulkan fixes and the clang-cl build-compatibility patch; do not add a renderer or upscaler.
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


def series_digest(patches):
    digest = hashlib.sha256()
    for patch in patches:
        digest.update(patch.name.encode())
        digest.update(patch.read_bytes())
    return digest.hexdigest()


def main():
    if len(sys.argv) != 2:
        raise SystemExit("Usage: prepare_diligent_vulkan.py DILIGENT_ROOT")
    root = Path(sys.argv[1]).resolve()
    if git(root, "rev-parse", "HEAD") != PIN:
        raise SystemExit("Incorrect standalone DiligentCore source pin")
    patches = sorted(PATCHES.glob("*.patch"))
    if len(patches) != 15:
        raise SystemExit("Incomplete reviewed Vulkan patch series")
    series = series_digest(patches)
    stamp = Path(git(root, "rev-parse", "--absolute-git-dir")) / "hulk-vulkan-patches.stamp"
    status = git(root, "status", "--porcelain", "--untracked-files=no", "--ignore-submodules=all")
    pending = patches
    if status:
        diff = diff_digest(root)
        recorded = stamp.read_text().strip() if stamp.is_file() else ""
        if recorded == series + "\n" + diff:
            print("Hulk standalone Vulkan patches already installed")
            return
        # Upgrade only exact previously stamped reviewed series.
        # Never reverse or overwrite somebody's unreviewed modifications.
        if [p.name for p in patches[-6:-2]] != [
                "0013-Hulk-verify-native-acquire-and-present-result.patch",
                "0014-Hulk-enable-native-clip-distances.patch",
                "0015-Hulk-exact-absolute-depth-bias.patch",
                "0016-Hulk-bound-vulkan-image-acquire.patch"] or patches[-2].name != (
                "0017-Hulk-clang-cl-avoid-duplicated-clang-warning-flags.patch") or patches[-1].name != (
                "0018-Hulk-remove-global-clang-AVX2-default.patch"):
            raise SystemExit("Unexpected reviewed Diligent patch series tail")
        for old_count in (14, 13, 12, 11, 10, 9):
            if recorded == series_digest(patches[:old_count]) + "\n" + diff:
                pending = patches[old_count:]
                break
        else:
            raise SystemExit("DiligentCore contains unreviewed tracked changes")
    # Apply in order. Roll back only patches applied by this invocation.
    # This also preserves the existing reviewed patches during a failed upgrade.
    applied = []
    try:
        for patch in pending:
            git(root, "apply", "--check", str(patch))
            git(root, "apply", str(patch))
            applied.append(patch)
        temporary = stamp.with_suffix(".tmp")
        temporary.write_text(series + "\n" + diff_digest(root) + "\n")
        temporary.replace(stamp)
    except Exception:
        for patch in reversed(applied):
            git(root, "apply", "--reverse", str(patch))
        raise
    print("Hulk standalone Vulkan patches installed")

if __name__ == "__main__":
    main()
