from __future__ import annotations

import struct
import unittest
from unittest import mock

from discover_usa_class_factory_from_basefile import discover, setup_registers
from generate_usa_native_class_catalog import BASE


class Section:
    def __init__(self, name: str, rva: int, size: int):
        self.name = name
        self.virtual_address = rva
        self.virtual_size = size
        self.raw_size = size
        self.raw_pointer = rva

    @property
    def virtual_extent(self) -> int:
        return self.virtual_size


class MemoryImage:
    def __init__(self):
        self.base = BASE
        self.data = bytearray(0x8000)
        self.sections = {
            ".text": Section(".text", 0x1000, 0x4000),
            ".rdata": Section(".rdata", 0x5000, 0x1000),
            ".data": Section(".data", 0x6000, 0x1000),
            ".pdata": Section(".pdata", 0x7000, 16),
        }
        # One 0x1000-byte PData-owned function followed by its zero terminator.
        struct.pack_into(">II", self.data, 0x7000, BASE + 0x1000, (0x400 << 8))
        struct.pack_into(">II", self.data, 0x7008, 0, 0)
        class_name = b"EClassTest\0"
        self.data[0x5000:0x5000 + len(class_name)] = class_name
        if len(self.data) != 0x8000:
            raise AssertionError("synthetic PE image changed size while writing .rdata")

    def section(self, name: str) -> Section:
        return self.sections[name]

    def virtual_range(self, address: int, size: int = 1, expected: str | None = None) -> Section:
        if size <= 0 or address < self.base:
            raise ValueError("invalid guest address")
        rva = address - self.base
        for section in self.sections.values():
            if (
                section.virtual_address <= rva
                and rva + size <= section.virtual_address + section.virtual_extent
                and (expected is None or expected == section.name)
            ):
                return section
        raise ValueError("guest address outside requested section")

    def read(self, address: int, size: int, expected: str | None = None) -> bytes:
        self.virtual_range(address, size, expected)
        offset = address - self.base
        return bytes(self.data[offset:offset + size])

    def u32(self, address: int, expected: str | None = None) -> int:
        return struct.unpack(">I", self.read(address, 4, expected))[0]


def addis(rd: int, immediate: int) -> int:
    return (15 << 26) | (rd << 21) | (immediate & 0xFFFF)


def addi(rd: int, ra: int, immediate: int) -> int:
    return (14 << 26) | (rd << 21) | (ra << 16) | (immediate & 0xFFFF)


def address_setup(reg: int, address: int) -> list[int]:
    return [addis(reg, address >> 16), addi(reg, reg, address)]


def write_word(image: MemoryImage, address: int, value: int) -> None:
    struct.pack_into(">I", image.data, address - BASE, value & 0xFFFFFFFF)


class ClassFactoryDiscoveryTests(unittest.TestCase):
    def test_setup_registers_respects_pdata_function_boundary(self):
        image = MemoryImage()
        pc = BASE + 0x1200
        # A value-producing instruction just outside the PData owner must not
        # be used to complete an otherwise unresolved register in this owner.
        write_word(image, pc - 0x80, addi(8, 0, 0x5000))
        write_word(image, pc - 4, addis(3, 0x8200))
        regs = setup_registers(image, pc, BASE + 0x11FC)
        self.assertIsNone(regs.get(8))
        self.assertEqual(regs.get(3), BASE)

    def test_discovery_finds_only_structurally_complete_pdata_owned_registration(self):
        image = MemoryImage()
        self.assertEqual(len(image.data), 0x8000)
        pc = BASE + 0x1200
        target = BASE + 0x1800
        meta = BASE + 0x6100
        callback0 = BASE + 0x1050
        callback2 = BASE + 0x1060
        name = BASE + 0x5000
        values = {
            3: meta,
            4: callback0,
            5: 0,
            6: callback2,
            7: 1,
            8: name,
            9: meta,
        }
        instructions: list[int] = []
        for reg in range(3, 10):
            value = values[reg]
            if value <= 0xFFFF:
                instructions.append(addi(reg, 0, value))
            else:
                instructions.extend(address_setup(reg, value))
        start = pc - 4 * len(instructions)
        for index, word in enumerate(instructions):
            write_word(image, start + 4 * index, word)
        displacement = target - pc
        write_word(image, pc, (18 << 26) | (displacement & 0x03FFFFFC) | 1)

        with mock.patch("discover_usa_class_factory_from_basefile.EXPECTED_PDATA", 1):
            report = discover(image)

        self.assertEqual(report["status"], "STATIC_STRUCTURAL_CANDIDATES_ONLY")
        self.assertEqual(report["source"]["pdata_functions"], 1)
        self.assertEqual(len(report["candidate_targets"]), 1)
        candidate = report["candidate_targets"][0]
        self.assertEqual(candidate["target"], f"0x{target:08X}")
        self.assertEqual(candidate["direct_bl"], 1)
        self.assertEqual(candidate["structurally_valid_calls"], 1)
        self.assertTrue(candidate["unique_meta_and_name"])
        self.assertTrue(candidate["parent_graph_closed"])
        self.assertEqual(candidate["root_names"], ["EClassTest"])
        self.assertEqual(candidate["rows"][0]["call"], f"0x{pc:08X}")

    def test_discovery_rejects_name_pointer_outside_rdata(self):
        image = MemoryImage()
        pc = BASE + 0x1200
        target = BASE + 0x1800
        meta = BASE + 0x6100
        values = {
            3: meta,
            4: BASE + 0x1050,
            5: 0,
            6: BASE + 0x1060,
            7: 1,
            8: BASE + 0x6100,  # Deliberately points into .data.
            9: meta,
        }
        instructions: list[int] = []
        for reg in range(3, 10):
            value = values[reg]
            if value <= 0xFFFF:
                instructions.append(addi(reg, 0, value))
            else:
                instructions.extend(address_setup(reg, value))
        start = pc - 4 * len(instructions)
        for index, word in enumerate(instructions):
            write_word(image, start + 4 * index, word)
        write_word(image, pc, (18 << 26) | ((target - pc) & 0x03FFFFFC) | 1)

        with mock.patch("discover_usa_class_factory_from_basefile.EXPECTED_PDATA", 1):
            report = discover(image)

        self.assertEqual(report["candidate_targets"], [])


if __name__ == "__main__":
    unittest.main(verbosity=2)
