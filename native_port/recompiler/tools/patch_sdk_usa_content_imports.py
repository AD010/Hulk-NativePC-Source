#!/usr/bin/env python3
"""Backport USA XAM content-thumbnail storage/retrieval to the pinned SDK."""
from pathlib import Path
import sys

SOURCE = Path("runtime/xam/content.cpp")

THUMB_ANCHOR = "constexpr uint32_t kFileNameChars = 42;"
THUMB_CONSTANT = THUMB_ANCHOR + '\nconstexpr char kContentThumbnail[] = ".thumbnail";'

THUMB_OLD = "XAM_EXPORT(0x260, XamContentSetThumbnail) { return Complete(a[4], kErrorSuccess); }"
THUMB_NEW = """// (user, XCONTENT_DATA, image, size, overlapped)
XAM_EXPORT(0x260, XamContentSetThumbnail) {
    fs::path folder = PackageFolder(a[0], a[1], false);
    if (folder.empty()) return Complete(a[4], kErrorPathNotFound);
    std::ofstream(folder / kContentThumbnail, std::ios::binary)
        .write(static_cast<char*>(HostPtr(a[2])), std::streamsize(a[3]));
    return Complete(a[4], kErrorSuccess);
}

// (user, XCONTENT_DATA, image out, size in out, overlapped)
XAM_EXPORT(0x261, XamContentGetThumbnail) {
    fs::path folder = PackageFolder(a[0], a[1], false);
    if (folder.empty()) return Complete(a[4], kErrorPathNotFound);
    std::ifstream f(folder / kContentThumbnail, std::ios::binary);
    std::string image((std::istreambuf_iterator<char>(f)), {});
    uint32_t room = R32(a[3]);
    W32(a[3], uint32_t(image.size()));
    if (!a[2]) return Complete(a[4], kErrorSuccess);
    if (room < image.size()) return Complete(a[4], kErrorInsufficientBuffer);
    std::memcpy(HostPtr(a[2]), image.data(), image.size());
    return Complete(a[4], kErrorSuccess);
}
"""

MARKER = "XAM_EXPORT(0x261, XamContentGetThumbnail)"


def replace_once(source: str, old: str, new: str, label: str) -> str:
    count = source.count(old)
    if count != 1:
        raise ValueError(f"pinned USA content {label} anchor mismatch (found {count}, expected 1)")
    return source.replace(old, new, 1)


def patch_source(source: str) -> str:
    source = source.replace("\r\n", "\n").replace("\r", "\n")
    if MARKER in source:
        if source.count(MARKER) == 1 and source.count(THUMB_NEW) == 1 and source.count(THUMB_CONSTANT) == 1:
            return source
        raise ValueError("partial, duplicate or conflicting USA content-thumbnail patch")
    if source.count("kContentThumbnail") != 0:
        raise ValueError("pinned content source already has an unexpected thumbnail declaration/reference")
    source = replace_once(source, THUMB_ANCHOR, THUMB_CONSTANT, "thumbnail filename")
    source = replace_once(source, THUMB_OLD, THUMB_NEW, "XamContentSetThumbnail")
    if source.count(MARKER) != 1:
        raise ValueError("USA content-thumbnail patch failed to add exactly one XamContentGetThumbnail")
    return source


def patch_sdk(root: Path) -> None:
    path = root / SOURCE
    original = path.read_text(encoding="utf-8")
    updated = patch_source(original)
    if patch_source(updated) != updated:
        raise ValueError("USA content-thumbnail patch is not idempotent")
    path.write_text(updated, encoding="utf-8", newline="\n")


def main() -> None:
    if len(sys.argv) != 2:
        raise SystemExit("Usage: patch_sdk_usa_content_imports.py SDK_ROOT")
    patch_sdk(Path(sys.argv[1]))
    print("[HULK/USA-XAM] installed package thumbnail set/get exports 0x260/0x261")


if __name__ == "__main__":
    main()
