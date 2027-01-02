from __future__ import annotations

import hashlib
import struct
import unittest
from unittest import mock
from pathlib import Path

from generate_usa_native_class_catalog import (
    XexBasefile, branch_link_target, scan, setup_registers, sign_extend_16,
    verify_registration_target, TARGET, REGISTER_CLASS_PROLOGUE,
)

BASE = 0x82000000


def make_basefile() -> bytes:
    data = bytearray(0x4000)
    data[:2] = b"MZ"
    nt = 0x80
    struct.pack_into("<I", data, 0x3C, nt)
    data[nt:nt + 4] = b"PE\0\0"
    struct.pack_into("<HH", data, nt + 4, 0x01F2, 3)
    struct.pack_into("<H", data, nt + 20, 0xE0)
    optional = nt + 24
    struct.pack_into("<H", data, optional, 0x010B)
    struct.pack_into("<I", data, optional + 28, BASE)
    struct.pack_into("<II", data, optional + 32, 0x1000, 0x200)
    struct.pack_into("<II", data, optional + 56, 0x4000, 0x400)
    section = optional + 0xE0
    for name, virtual_size, rva, raw_size, raw_pointer in (
        (b".text", 0x1000, 0x1000, 0x1000, 0x400),
        (b".rdata", 0x1000, 0x2000, 0x1000, 0x1400),
        (b".data", 0x1000, 0x3000, 0x0800, 0x2400),
    ):
        data[section:section + len(name)] = name
        struct.pack_into("<IIII", data, section + 8, virtual_size, rva, raw_size, raw_pointer)
        section += 40
    data[0x400:0x1400] = b"R" * 0x1000
    data[0x1400:0x2400] = b"S" * 0x1000
    data[0x2400:0x2C00] = b"T" * 0x0800
    data[0x1010:0x1014] = bytes.fromhex("48000009")
    data[0x2000:0x2006] = b"Class\0"
    return bytes(data)


class FakeInstructions:
    def __init__(self, words: dict[int, int]):
        self.words = words

    def u32(self, va: int, expected: str | None = None) -> int:
        return self.words.get(va, 0x4E800020)


class FakePdataImage:
    def __init__(self, start: int, end: int, prologue_word: int):
        from types import SimpleNamespace
        self.base = BASE
        self._pdata_section = SimpleNamespace(
            virtual_address=0x4000, virtual_extent=16
        )
        self._prologue_word = prologue_word
        self._pdata = bytearray(16)
        words = (end - start) // 4
        struct.pack_into(">II", self._pdata, 0, start, (words << 8) | 3)

    def u32(self, address: int, expected: str | None = None) -> int:
        if expected != ".text":
            raise AssertionError(f"unexpected code section: {expected}")
        return self._prologue_word

    def section(self, name: str):
        if name != ".pdata":
            raise AssertionError(f"unexpected data section: {name}")
        return self._pdata_section

    def read(self, address: int, size: int, expected: str | None = None) -> bytes:
        if address != BASE + 0x4000 or expected != ".pdata" or size != 16:
            raise AssertionError((hex(address), size, expected))
        return bytes(self._pdata[:size])


class UsaNativeClassCatalogTests(unittest.TestCase):
    def test_guest_bytes_use_rva_not_pointer_to_raw_data(self):
        data = make_basefile()
        image = XexBasefile(
            data, expected_sha256=hashlib.sha256(data).hexdigest(),
            enforce_usa_geometry=False,
        )
        self.assertEqual(image.read(BASE + 0x1010, 4, ".text"), bytes.fromhex("48000009"))
        self.assertEqual(image.read(BASE + 0x2000, 6, ".rdata"), b"Class\0")
        self.assertNotEqual(data[0x410:0x414], bytes.fromhex("48000009"))
        self.assertEqual(image.offset(BASE + 0x1010, 4)[0], 0x1010)
        self.assertEqual(image.offset(BASE + 0x2000, 6)[0], 0x2000)

    def test_virtual_zero_fill_tail_is_valid_as_a_destination(self):
        data = make_basefile()
        image = XexBasefile(
            data, expected_sha256=hashlib.sha256(data).hexdigest(),
            enforce_usa_geometry=False,
        )
        self.assertEqual(image.virtual_range(BASE + 0x3FF0, 4, ".data").name, ".data")
        self.assertEqual(image.offset(BASE + 0x3FF0, 4, ".data")[0], 0x3FF0)

    def test_addi_sign_extension_is_preserved(self):
        pc = BASE + 0x1008
        word = (14 << 26) | (3 << 21) | 0xFFFF
        regs = setup_registers(FakeInstructions({pc - 4: word}), pc)
        self.assertEqual(regs[3], 0xFFFFFFFF)
        self.assertEqual(sign_extend_16(0x8000), -0x8000)

    def test_branch_link_target(self):
        self.assertEqual(branch_link_target(0x48000009, BASE + 0x1000), BASE + 0x1008)
        self.assertIsNone(branch_link_target(0x4E800020, BASE + 0x1000))

    def test_pinned_class_registrar_is_the_usa_pdata_function_entry(self):
        self.assertEqual(TARGET, 0x826C35C0)
        self.assertEqual(REGISTER_CLASS_PROLOGUE, 0x7D8802A6)
        image = FakePdataImage(TARGET, 0x826C3638, REGISTER_CLASS_PROLOGUE)
        self.assertEqual(
            verify_registration_target(image, TARGET, expected_pdata_count=1),
            (TARGET, 0x826C3638, 3),
        )

    def test_class_registrar_verifier_rejects_wrong_prologue(self):
        image = FakePdataImage(TARGET, 0x826C3638, 0x60000000)
        with self.assertRaisesRegex(ValueError, "prologue mismatch"):
            verify_registration_target(image, TARGET, expected_pdata_count=1)

    def test_class_registrar_verifier_rejects_interior_target(self):
        image = FakePdataImage(TARGET, 0x826C3638, REGISTER_CLASS_PROLOGUE)
        with self.assertRaisesRegex(ValueError, "not a PData function entry"):
            verify_registration_target(
                image, TARGET + 4, expected_pdata_count=1
            )

    def test_scan_uses_explicit_factory_target_in_guest_address_space(self):
        class TextSection:
            virtual_address = 0x1000
            virtual_extent = 4
            raw_size = 4
            raw_pointer = 0x400

        class FakeImage:
            base = BASE

            def section(self, name):
                self.asserted_section = name
                return TextSection()

            def read(self, address, size, expected=None):
                self.read_address = address
                self.read_expected = expected
                return bytes.fromhex("48000001")

            def cstr(self, address, expected):
                self.name_address = address
                self.name_expected = expected
                return "EClassTest"

        fake = FakeImage()
        factory_target = BASE + 0x1800
        meta = BASE + 0x3000
        registers = {
            3: meta,
            4: 0,
            5: 0,
            6: 0,
            7: 1,
            8: BASE + 0x2000,
            9: meta,
        }
        with (
            mock.patch("generate_usa_native_class_catalog.branch_link_target",
                       return_value=factory_target),
            mock.patch("generate_usa_native_class_catalog.setup_registers",
                       return_value=registers),
        ):
            rows = scan(fake, factory_target=factory_target)

        self.assertEqual(len(rows), 1)
        self.assertEqual(rows[0]["call"], BASE + 0x1000)
        self.assertEqual(rows[0]["meta"], meta)
        self.assertEqual(rows[0]["name"], "EClassTest")
        self.assertEqual(fake.read_address, BASE + 0x1000)
        self.assertEqual(fake.read_expected, ".text")

    def test_branch_target_counter_is_only_emitted_for_an_empty_scan(self):
        source = (Path(__file__).with_name("generate_usa_native_class_catalog.py")).read_text(encoding="utf-8")
        self.assertIn("target_counts[target] += 1", source)
        self.assertIn("factory_target_calls={target_counts[factory_target]}", source)
        self.assertIn("def scan(pe: XexBasefile, factory_target: int = TARGET)", source)
        self.assertIn('parser.add_argument("--factory-target"', source)
        self.assertIn("if not rows:", source)


if __name__ == "__main__":
    unittest.main(verbosity=2)
