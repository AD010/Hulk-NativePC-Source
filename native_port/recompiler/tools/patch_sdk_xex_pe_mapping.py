#!/usr/bin/env python3
"""Patch the pinned XEX SDK to map decrypted PE file images into loaded RVAs."""
from __future__ import annotations

import hashlib
import sys
from pathlib import Path

SDK_REV = "f1893f38e089cff4c3e60e44d6e0c8a8f0a0066e"
SOURCE_BLOB = "bb47cc3c44a732d12c55292acb3f7056689e4f17"  # runtime/xex/xex.cpp at SDK_REV
INCLUDE_OLD = '#include "xex/xex.h"'
INCLUDE_NEW = INCLUDE_OLD + '\n#include "hulk_pe_file_image.h"'
LOAD_OLD = (
    "    if (!error.empty()) return false;\n"
    "    memory.resize(r.U32(security + kImageSize));\n"
    "    ReadImage(r, *this);"
)
LOAD_NEW = (
    "    if (!error.empty()) return false;\n"
    "    const auto pe_file_image = memory;\n"
    "    if (!hulk::xex_image::MapPeFileImageToLoadedImage(\n"
    "            memory, r.U32(security + kImageSize), error))\n"
    "        return false;\n"
    "    uint32_t import_image_base = r.U32(security + kLoadAddress);\n"
    "    r.Header(kImageBase, import_image_base);\n"
    "    if (!hulk::xex_image::RestoreXexImportRecordSlots(\n"
    "            file, pe_file_image, memory, import_image_base, error))\n"
    "        return false;\n"
    "    ReadImage(r, *this);"
)


def git_blob_sha(text: str) -> str:
    data = text.encode("utf-8")
    return hashlib.sha1(b"blob " + str(len(data)).encode("ascii") + b"\0" + data).hexdigest()


def replace_once(source: str, before: str, after: str, label: str) -> str:
    count = source.count(before)
    if count != 1:
        raise ValueError(f"upstream XEX source anchor {label} occurs {count} times")
    return source.replace(before, after, 1)


def patch_source(source: str, *, require_pinned_blob: bool = True) -> str:
    include_new_count = source.count(INCLUDE_NEW)
    load_new_count = source.count(LOAD_NEW)
    if include_new_count or load_new_count:
        if include_new_count == 1 and load_new_count == 1 and \
                INCLUDE_OLD not in source.replace(INCLUDE_NEW, "", 1) and LOAD_OLD not in source:
            return source
        raise ValueError("partially or inconsistently applied PE file-image mapping patch")
    if require_pinned_blob and git_blob_sha(source) != SOURCE_BLOB:
        raise ValueError(
            "unexpected upstream runtime/xex/xex.cpp blob: "
            f"got {git_blob_sha(source)}, expected {SOURCE_BLOB} at {SDK_REV}"
        )
    source = replace_once(source, INCLUDE_OLD, INCLUDE_NEW, "XEX header include")
    source = replace_once(source, LOAD_OLD, LOAD_NEW, "Image::Load raw-to-loaded conversion")
    if "memory.resize(r.U32(security + kImageSize))" in source:
        raise ValueError("raw PE file image is still being resized without section mapping")
    return source


def patch_sdk(sdk_root: Path) -> None:
    path = sdk_root / "runtime/xex/xex.cpp"
    source = path.read_text(encoding="utf-8")
    patched = patch_source(source)
    if patched != source:
        path.write_text(patched, encoding="utf-8", newline="\n")
    persisted = path.read_text(encoding="utf-8")
    if patch_source(persisted) != persisted:
        raise ValueError("XEX PE mapping patch was not stable after write")


def main() -> int:
    if len(sys.argv) != 2:
        print("usage: patch_sdk_xex_pe_mapping.py <pinned-sdk-root>", file=sys.stderr)
        return 2
    patch_sdk(Path(sys.argv[1]))
    print("Pinned XEX loader maps PE sections and restores XEX import-record slots")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
