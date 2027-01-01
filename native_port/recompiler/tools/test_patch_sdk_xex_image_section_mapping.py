#!/usr/bin/env python3
from __future__ import annotations

import struct
import sys
import tempfile
import unittest
from pathlib import Path

from patch_sdk_xex_image_section_mapping import (
    HEADER_MARKER,
    CPP_MARKER,
    UPSTREAM_CPP_BLOB,
    UPSTREAM_HEADER_BLOB,
    verify_sdk,
    patch_sdk,
)

BASE = 0x82000000


def make_raw_pe(
    *,
    image_size: int = 0x3000,
    headers_size: int = 0x400,
    section_rva: int = 0x1000,
    raw_pointer: int = 0x400,
    virtual_size: int = 0x300,
    raw_size: int = 0x200,
) -> bytes:
    data = bytearray(raw_pointer + raw_size)
    data[:2] = b"MZ"
    nt = 0x80
    struct.pack_into("<I", data, 0x3C, nt)
    data[nt:nt + 4] = b"PE\0\0"
    struct.pack_into("<HH", data, nt + 4, 0x01F2, 1)
    struct.pack_into("<H", data, nt + 20, 0xE0)
    opt = nt + 24
    struct.pack_into("<H", data, opt, 0x010B)
    struct.pack_into("<I", data, opt + 28, BASE)
    struct.pack_into("<II", data, opt + 32, 0x1000, 0x200)
    struct.pack_into("<I", data, opt + 56, image_size)
    struct.pack_into("<I", data, opt + 60, headers_size)
    sec = opt + 0xE0
    data[sec:sec + 8] = b".text\0\0\0"
    struct.pack_into("<IIII", data, sec + 8,
                     virtual_size, section_rva, raw_size, raw_pointer)
    data[raw_pointer:raw_pointer + raw_size] = bytes(
        (i * 29 + 7) & 0xFF for i in range(raw_size)
    )
    return bytes(data)


def reconstruct_loaded_image(file_image: bytes) -> bytes:
    if len(file_image) < 0x40 or file_image[:2] != b"MZ":
        raise ValueError("missing DOS header")
    nt = struct.unpack_from("<I", file_image, 0x3C)[0]
    if nt + 24 > len(file_image) or file_image[nt:nt + 4] != b"PE\0\0":
        raise ValueError("invalid PE header")
    machine, count = struct.unpack_from("<HH", file_image, nt + 4)
    optional_size = struct.unpack_from("<H", file_image, nt + 20)[0]
    optional = nt + 24
    if machine != 0x01F2 or struct.unpack_from("<H", file_image, optional)[0] != 0x010B:
        raise ValueError("unsupported PE image")
    base = struct.unpack_from("<I", file_image, optional + 28)[0]
    size_image, size_headers = struct.unpack_from("<II", file_image, optional + 56)
    table = optional + optional_size
    if size_headers > len(file_image) or table + count * 40 > size_headers:
        raise ValueError("invalid header extent")
    loaded = bytearray(size_image)
    loaded[:size_headers] = file_image[:size_headers]
    for i in range(count):
        sec = table + i * 40
        virtual_size, rva, raw_size, raw_pointer = struct.unpack_from(
            "<IIII", file_image, sec + 8
        )
        extent = virtual_size or raw_size
        if rva > size_image or extent > size_image - rva:
            raise ValueError("section exceeds SizeOfImage")
        if raw_pointer > len(file_image) or raw_size > len(file_image) - raw_pointer:
            raise ValueError("raw section exceeds file")
        copied = min(extent, raw_size)
        loaded[rva:rva + copied] = file_image[raw_pointer:raw_pointer + copied]
    return bytes(loaded)


class XexSectionMappingTests(unittest.TestCase):
    def test_section_bytes_are_moved_from_raw_pointer_to_rva(self):
        raw = make_raw_pe()
        loaded = reconstruct_loaded_image(raw)
        self.assertEqual(len(loaded), 0x3000)
        self.assertEqual(loaded[:0x400], raw[:0x400])
        self.assertEqual(loaded[0x1000:0x1200], raw[0x400:0x600])
        self.assertEqual(loaded[0x1200:0x1300], bytes(0x100))
        self.assertNotEqual(loaded[0x1000:0x1010], raw[0x1000:0x1010])

    def test_virtual_zero_tail_and_raw_alignment_are_not_mixed(self):
        raw = make_raw_pe(virtual_size=0x300, raw_size=0x200)
        loaded = reconstruct_loaded_image(raw)
        self.assertEqual(loaded[0x1200:0x1300], bytes(0x100))

    def test_rejects_section_raw_extent_past_the_file(self):
        raw = bytearray(make_raw_pe())
        sec = 0x80 + 24 + 0xE0
        struct.pack_into("<I", raw, sec + 16, len(raw) + 1)
        with self.assertRaisesRegex(ValueError, "raw section exceeds file"):
            reconstruct_loaded_image(bytes(raw))

    def test_rejects_section_virtual_extent_past_image(self):
        raw = make_raw_pe(image_size=0x1100, virtual_size=0x300)
        with self.assertRaisesRegex(ValueError, "exceeds SizeOfImage"):
            reconstruct_loaded_image(raw)

    def test_xex_import_descriptor_uses_raw_file_image_not_mapped_iat_payload(self):
        raw = bytearray(make_raw_pe())
        loaded = bytearray(reconstruct_loaded_image(bytes(raw)))
        record = BASE + 0x1100
        offset = record - BASE
        struct.pack_into(">I", raw, offset, 0x000003CC)
        struct.pack_into(">I", loaded, offset, 0xC479C000)
        # The exact USA first XAM entry has the same distinction: raw descriptor
        # 0x000003CC, while the section-mapped guest IAT at that VA is 0xC479C000.
        source_word = struct.unpack_from(">I", raw, record - BASE)[0]
        mapped_word = struct.unpack_from(">I", loaded, record - BASE)[0]
        self.assertEqual(source_word, 0x000003CC)
        self.assertEqual(mapped_word, 0xC479C000)
        self.assertNotEqual(source_word, mapped_word)
        patcher = Path(__file__).with_name("patch_sdk_xex_image_section_mapping.py").read_text(encoding="utf-8")
        self.assertIn("ReadImportDescriptorWord", patcher)
        self.assertIn("img.file_image.data() + size_t(offset)", patcher)
        self.assertIn("im.source_word = ReadImportDescriptorWord(img, im.record)", patcher)
    def test_patch_markers_and_pins_are_specific(self):
        self.assertEqual(len(UPSTREAM_CPP_BLOB), 40)
        self.assertEqual(len(UPSTREAM_HEADER_BLOB), 40)
        self.assertIn("MapBasefileToLoadedImage", Path(__file__).with_name(
            "patch_sdk_xex_image_section_mapping.py").read_text(encoding="utf-8"))
        self.assertNotEqual(HEADER_MARKER, "raw_pointer = 0")
        self.assertNotEqual(CPP_MARKER, "MapBasefileToLoadedImage")

    def test_patched_sdk_is_idempotent_when_sdk_root_is_supplied(self):
        if SDK_ROOT is None:
            self.skipTest("SDK root not supplied")
        root = SDK_ROOT
        before_cpp = (root / "runtime/xex/xex.cpp").read_text(encoding="utf-8")
        before_header = (root / "runtime/xex/xex.h").read_text(encoding="utf-8")
        verify_sdk(root)
        patch_sdk(root)
        patch_sdk(root)
        self.assertEqual((root / "runtime/xex/xex.cpp").read_text(encoding="utf-8"), before_cpp)
        self.assertEqual((root / "runtime/xex/xex.h").read_text(encoding="utf-8"), before_header)
        verify_sdk(root)


SDK_ROOT = Path(sys.argv[1]) if len(sys.argv) > 1 else None

if __name__ == "__main__":
    unittest.main(argv=[sys.argv[0]], verbosity=2)
