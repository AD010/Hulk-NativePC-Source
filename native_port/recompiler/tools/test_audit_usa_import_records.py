#!/usr/bin/env python3
"""Fixture tests for the HULKPC01 function/variable import-record audit."""
from __future__ import annotations

import struct
import tempfile
import unittest
from pathlib import Path

from audit_usa_import_records import AuditError, VERSION, audit_image_blob


SHA1 = "a" * 40
BASE = 0x82000000


def u32(value: int) -> bytes:
    return struct.pack("<I", value)


def string(value: str) -> bytes:
    encoded = value.encode("utf-8")
    return u32(len(encoded)) + encoded


def blob(value: bytes) -> bytes:
    return u32(len(value)) + value


def make_image() -> bytes:
    memory = bytearray(0x100)
    struct.pack_into(">I", memory, 0x40, 0x01000135)  # xam function ordinal 0x135
    struct.pack_into(">I", memory, 0x44, 0x00000135)  # xam variable slot, same export ordinal
    struct.pack_into(">I", memory, 0x48, 0x000001A2)  # unresolved kernel variable
    out = bytearray(b"HULKPC01")
    out += u32(VERSION)
    out += SHA1.encode("ascii")
    scalars = [BASE, BASE + 0x20, 0, 0, 0x534507F1, 0x10000, 0, 0, 0, 0, 0, 0, 0]
    for value in scalars:
        out += u32(value)
    out += blob(b"XEX2 fixture header")
    out += blob(bytes(memory))
    out += u32(0)  # sections
    out += u32(0)  # XDK libraries
    out += u32(2)  # import libraries
    out += string("xam.xex") + u32(0) + u32(0) + u32(2)
    out += u32(BASE + 0x40) + struct.pack("<HBB", 0x135, 1, 0) + u32(0x01000135)
    out += u32(BASE + 0x44) + struct.pack("<HBB", 0x135, 0, 0) + u32(0x00000135)
    out += string("xboxkrnl.exe") + u32(0) + u32(0) + u32(1)
    out += u32(BASE + 0x48) + struct.pack("<HBB", 0x1A2, 0, 0) + u32(0x000001A2)
    out += u32(0)  # resources
    return bytes(out)


class ImportRecordAuditTests(unittest.TestCase):
    def test_function_export_resolves_both_function_and_variable_slots(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            (root / "runtime/xam").mkdir(parents=True)
            (root / "runtime/xboxkrnl").mkdir(parents=True)
            (root / "runtime/xam/fixture.cpp").write_text(
                "XAM_EXPORT(0x135, XNetLogonGetMachineID) { return 0; }",
                encoding="utf-8",
            )
            result = audit_image_blob(
                make_image(), SHA1, root,
                expected_missing={("xboxkrnl.exe", 0x1A2)},
            )
            self.assertEqual(result["counts"]["total_import_records"], 3)
            self.assertEqual(result["counts"]["function_import_records"], 1)
            self.assertEqual(result["counts"]["variable_import_records"], 2)
            self.assertEqual(result["unresolved"][0]["library"], "xboxkrnl.exe")
            self.assertEqual(result["unresolved"][0]["ordinal"], "0x01A2")

    def test_rejects_pre_source_descriptor_format_version(self):
        data = bytearray(make_image())
        struct.pack_into("<I", data, 8, VERSION - 1)
        with self.assertRaisesRegex(AuditError, "unsupported HULKPC01 version"):
            from audit_usa_import_records import decode_image
            decode_image(bytes(data), SHA1)

    def test_unexpected_missing_ordinal_fails_closed(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            (root / "runtime").mkdir()
            with self.assertRaises(AuditError):
                audit_image_blob(make_image(), SHA1, root, expected_missing=set())

    def test_corrupt_import_word_is_rejected(self):
        data = bytearray(make_image())
        # Corrupt the serialized source_word while leaving the retained PE bytes intact.
        record_prefix = (
            u32(BASE + 0x40) + struct.pack("<HBB", 0x135, 1, 0)
        )
        serialized_record = record_prefix + u32(0x01000135)
        self.assertEqual(data.count(serialized_record), 1)
        source_offset = data.index(serialized_record) + len(record_prefix)
        data[source_offset:source_offset + 4] = u32(0x01000136)
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            (root / "runtime/xam").mkdir(parents=True)
            (root / "runtime/xboxkrnl").mkdir(parents=True)
            (root / "runtime/xam/fixture.cpp").write_text(
                "XAM_EXPORT(0x135, XNetLogonGetMachineID) {}", encoding="utf-8"
            )
            with self.assertRaisesRegex(
                AuditError,
                "serialized XEX import source word disagrees with retained basefile bytes",
            ):
                audit_image_blob(
                    bytes(data), SHA1, root,
                    expected_missing={("xboxkrnl.exe", 0x1A2)},
                )


if __name__ == "__main__":
    unittest.main()
