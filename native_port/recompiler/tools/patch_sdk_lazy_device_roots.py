#!/usr/bin/env python3
"""Avoid eagerly materializing Xbox device roots in the Windows NativePC install."""
from pathlib import Path
import sys

FILES = Path("runtime/kernel/files.cpp")

MOUNT_OLD = """    for (auto& [k, v] : g_devices) {
        std::error_code ec;
        if (k != kCdRom) fs::create_directories(v, ec);
    }
"""
MOUNT_NEW = """    // These are virtual device roots. Do not create physical HDD/cache
    // directories merely because the title booted; materialize a root only
    // when a title-side create operation actually needs it.
"""

OPEN_OLD = """    // a file in a missing folder fails as on the console
    std::error_code ec;
    if (!exists && !fs::is_directory(fs::path(host).parent_path(), ec)) {
        IoStatus(r.iosb, kObjectPathNotFound, 0);
        return kObjectPathNotFound;
    }
"""
OPEN_NEW = """    // A mapped device root exists logically before it has a host directory.
    // Create that root lazily for the first file create, but never synthesize
    // an absent child directory: the console returns PATH_NOT_FOUND there.
    std::error_code ec;
    if (!exists) {
        const fs::path parent = fs::path(host).parent_path();
        if (!fs::is_directory(parent, ec)) {
            bool mounted_root = false;
            {
                std::lock_guard<std::mutex> lock(g_links_lock);
                for (const auto& entry : g_devices) {
                    if (entry.first != kCdRom &&
                        entry.second.lexically_normal() == parent.lexically_normal()) {
                        mounted_root = true;
                        break;
                    }
                }
            }
            ec.clear();
            if (mounted_root) fs::create_directories(parent, ec);
            ec.clear();
            if (!fs::is_directory(parent, ec) || ec) {
                IoStatus(r.iosb, kObjectPathNotFound, 0);
                return kObjectPathNotFound;
            }
        }
    }
"""

def replace_once(source: str, old: str, new: str, label: str) -> str:
    count = source.count(old)
    if count != 1:
        raise ValueError(f"Pinned filesystem {label} anchor mismatch (found {count}, expected 1)")
    return source.replace(old, new, 1)

def patch_source(source: str) -> str:
    source = source.replace("\r\n", "\n").replace("\r", "\n")
    if MOUNT_NEW in source or OPEN_NEW in source:
        if source.count(MOUNT_NEW) == 1 and source.count(OPEN_NEW) == 1:
            if MOUNT_OLD in source or OPEN_OLD in source:
                raise ValueError("Conflicting eager and lazy device-root mount logic")
            return source
        raise ValueError("A partial or conflicting lazy device-root patch already exists")
    source = replace_once(source, MOUNT_OLD, MOUNT_NEW, "MountDefaults")
    return replace_once(source, OPEN_OLD, OPEN_NEW, "OpenHostFile")

def patch_sdk(root: Path) -> None:
    path = root / FILES
    original = path.read_text(encoding="utf-8")
    updated = patch_source(original)
    if patch_source(updated) != updated:
        raise ValueError("Lazy device-root patch is not idempotent")
    path.write_text(updated, encoding="utf-8", newline="\n")

def main() -> None:
    if len(sys.argv) != 2:
        raise SystemExit("Usage: patch_sdk_lazy_device_roots.py SDK_ROOT")
    patch_sdk(Path(sys.argv[1]))
    print("Hulk NativePC virtual device roots are mounted lazily")

if __name__ == "__main__":
    main()
