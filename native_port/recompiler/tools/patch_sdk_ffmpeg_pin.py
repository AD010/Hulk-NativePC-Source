#!/usr/bin/env python3
"""Pin the XMA/WMA LGPL FFmpeg shared build used by the direct XEX runtime."""
from pathlib import Path
import sys

SOURCE = Path("cmake/XexRecomp.cmake")
FFMPEG_URL = (
    "https://github.com/FFmpeg-Builds/FFmpeg-Builds/releases/download/"
    "autobuild-2026-12-19-13-21/"
    "ffmpeg-n8.1.4-43-gfc652537fd-win64-lgpl-shared-8.1.zip"
)
FFMPEG_SHA256 = "39079964544096420d8584e7fe4e2f793b41b161adf771b3de2b38ae926c18bb"

DECLARE_OLD = """FetchContent_Declare(ffmpeg
    URL https://github.com/BtbN/FFmpeg-Builds/releases/download/latest/ffmpeg-n8.1-latest-win64-lgpl-shared-8.1.zip)"""

DECLARE_NEW = f"""FetchContent_Declare(ffmpeg
    URL {FFMPEG_URL}
    URL_HASH SHA256={FFMPEG_SHA256}
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE)"""

def replace_once(source: str, old: str, new: str, label: str) -> str:
    count = source.count(old)
    if count != 1:
        raise ValueError(f"Pinned SDK FFmpeg {label} anchor mismatch (found {count}, expected 1)")
    return source.replace(old, new, 1)

def patch_source(source: str) -> str:
    source = source.replace("\r\n", "\n").replace("\r", "\n")
    declaration_count = source.count("FetchContent_Declare(ffmpeg")
    if source.count(DECLARE_NEW) == 1:
        if declaration_count == 1:
            return source
        raise ValueError("Pinned SDK contains duplicate FFmpeg declarations")
    if declaration_count != 1:
        raise ValueError("Expected exactly one FFmpeg FetchContent declaration in pinned SDK")

    # Scope URL_HASH inspection to the ffmpeg declaration only. The pinned SDK
    # declares DXC immediately afterwards and has its own unrelated SHA-256.
    declaration_start = source.index("FetchContent_Declare(ffmpeg")
    declaration_end = source.find(")", declaration_start)
    if declaration_end < 0:
        raise ValueError("Pinned SDK FFmpeg declaration is unterminated")
    current = source[declaration_start:declaration_end + 1]
    if "URL_HASH SHA256=" in current:
        raise ValueError("Conflicting FFmpeg URL_HASH already exists")
    if current != DECLARE_OLD:
        raise ValueError("Pinned SDK FFmpeg FetchContent declaration changed")
    return replace_once(source, current, DECLARE_NEW, "FetchContent declaration")

def patch_sdk(root: Path) -> None:
    path = root / SOURCE
    original = path.read_text(encoding="utf-8")
    updated = patch_source(original)
    if patch_source(updated) != updated:
        raise ValueError("Pinned SDK FFmpeg patch is not idempotent")
    path.write_text(updated, encoding="utf-8", newline="\n")

def main() -> None:
    if len(sys.argv) != 2:
        raise SystemExit("Usage: patch_sdk_ffmpeg_pin.py SDK_ROOT")
    patch_sdk(Path(sys.argv[1]))
    print("[HULK/FFMPEG-PIN] FFmpeg n8.1.4-43 LGPL shared asset pinned by SHA-256")

if __name__ == "__main__":
    main()
