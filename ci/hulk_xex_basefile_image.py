#!/usr/bin/env python3
"""Authenticated reader for the USA XEX decompressed basefile guest address space.

This is not a generic PE file reader. XEX import records and guest PCs are
base-relative addresses in the decompressed basefile, so a guest VA maps to
basefile[VA - ImageBase]. PE PointerToRawData is retained as section metadata
only and is never used to translate a runtime guest address.
"""
from __future__ import annotations

from dataclasses import dataclass
import hashlib
import struct


class XEXBasefileError(ValueError):
    """Malformed XEX basefile or guest VA outside its authenticated image."""


@dataclass(frozen=True)
class XEXSection:
    name: str
    virtual_size: int
    virtual_address: int
    raw_size: int
    raw_pointer: int

    @property
    def virtual_extent(self) -> int:
        return self.virtual_size if self.virtual_size else self.raw_size

    @property
    def file_backed_extent(self) -> int:
        # The decompressed XEX image is indexed by guest VA - ImageBase.
        # The PE raw-size/pointer pair is metadata, not the read coordinate.
        return self.virtual_extent

    @property
    def mapped_extent(self) -> int:
        return self.virtual_extent


class XEXBasefileImage:
    def __init__(self, data: bytes, image_base: int, size_of_image: int,
                 size_of_headers: int, sections: tuple[XEXSection, ...]):
        self.data = bytes(data)
        self.image_base = image_base
        self.base = image_base
        self.size_of_image = size_of_image
        self.size_of_headers = size_of_headers
        self.sections = sections

    @classmethod
    def parse(cls, data: bytes, *, expected_sha256: str | None = None,
              expected_base: int = 0x82000000,
              expected_machine: int = 0x01F2,
              max_image_size: int = 128 * 1024 * 1024) -> "XEXBasefileImage":
        if expected_sha256:
            actual = hashlib.sha256(data).hexdigest()
            if actual != expected_sha256.lower():
                raise XEXBasefileError(
                    f"XEX basefile SHA-256 mismatch: expected {expected_sha256}, got {actual}"
                )
        if len(data) < 0x40 or data[:2] != b"MZ":
            raise XEXBasefileError("XEX basefile has no valid DOS header")
        nt = struct.unpack_from("<I", data, 0x3C)[0]
        if nt < 0x40 or nt + 24 > len(data) or data[nt:nt + 4] != b"PE\0\0":
            raise XEXBasefileError("XEX basefile has an invalid PE signature")
        coff = nt + 4
        machine, section_count = struct.unpack_from("<HH", data, coff)
        optional_size = struct.unpack_from("<H", data, coff + 16)[0]
        optional = coff + 20
        if machine != expected_machine:
            raise XEXBasefileError(f"XEX guest machine mismatch: {machine:#x}")
        if optional_size < 64 or optional + optional_size > len(data):
            raise XEXBasefileError("XEX guest PE optional header is truncated")
        if struct.unpack_from("<H", data, optional)[0] != 0x010B:
            raise XEXBasefileError("XEX guest image is not PE32")
        image_base = struct.unpack_from("<I", data, optional + 28)[0]
        section_alignment, file_alignment = struct.unpack_from("<II", data, optional + 32)
        size_of_image, size_of_headers = struct.unpack_from("<II", data, optional + 56)
        if image_base != expected_base:
            raise XEXBasefileError(
                f"XEX guest ImageBase mismatch: expected {expected_base:#x}, got {image_base:#x}"
            )
        if not size_of_image or size_of_image > max_image_size:
            raise XEXBasefileError(f"invalid XEX PE SizeOfImage: {size_of_image:#x}")
        if not size_of_headers or size_of_headers > len(data) or size_of_headers > size_of_image:
            raise XEXBasefileError("invalid XEX PE SizeOfHeaders")
        if not section_alignment or not file_alignment or not 1 <= section_count <= 96:
            raise XEXBasefileError("invalid XEX PE section/alignment metadata")
        section_table = optional + optional_size
        if section_table > size_of_headers or section_count * 40 > size_of_headers - section_table:
            raise XEXBasefileError("XEX PE section table exceeds headers")
        sections = []
        names = set()
        ranges = []
        for index in range(section_count):
            at = section_table + index * 40
            raw_name = data[at:at + 8].split(b"\0", 1)[0]
            try:
                name = raw_name.decode("ascii")
            except UnicodeDecodeError as error:
                raise XEXBasefileError("XEX PE section name is not ASCII") from error
            virtual_size, virtual_address, raw_size, raw_pointer = struct.unpack_from(
                "<IIII", data, at + 8
            )
            if name in names:
                raise XEXBasefileError(f"duplicate XEX PE section name: {name}")
            names.add(name)
            extent = virtual_size if virtual_size else raw_size
            if virtual_address > size_of_image or extent > size_of_image - virtual_address:
                raise XEXBasefileError(f"XEX PE section {name} exceeds SizeOfImage")
            if raw_size and (raw_pointer > len(data) or raw_size > len(data) - raw_pointer):
                raise XEXBasefileError(f"XEX PE section {name} raw metadata exceeds basefile")
            if extent:
                ranges.append((virtual_address, virtual_address + extent, name))
            sections.append(XEXSection(name, virtual_size, virtual_address, raw_size, raw_pointer))
        ranges.sort()
        for previous, current in zip(ranges, ranges[1:]):
            if current[0] < previous[1]:
                raise XEXBasefileError(
                    f"overlapping XEX PE virtual sections: {previous[2]} and {current[2]}"
                )
        return cls(data, image_base, size_of_image, size_of_headers, tuple(sections))

    def section(self, name: str) -> XEXSection:
        matches = [section for section in self.sections if section.name == name]
        if len(matches) != 1:
            raise XEXBasefileError(f"expected exactly one XEX PE section {name}")
        return matches[0]

    def section_at(self, va: int, size: int = 1) -> XEXSection | None:
        if size <= 0 or va < self.image_base:
            return None
        rva = va - self.image_base
        matches = [
            section for section in self.sections
            if section.virtual_address <= rva
            and rva + size <= section.virtual_address + section.virtual_extent
        ]
        return matches[0] if len(matches) == 1 else None

    def basefile_offset(self, va: int, size: int = 1) -> int:
        """Return decompressed XEX basefile[guest_VA - LoadAddress] offset."""
        if size <= 0 or va < self.image_base:
            raise XEXBasefileError(f"invalid XEX guest VA range: {va:#x}+{size}")
        rva = va - self.image_base
        if rva > self.size_of_image or size > self.size_of_image - rva:
            raise XEXBasefileError(f"XEX guest VA exceeds SizeOfImage: {va:#x}+{size}")
        if rva < self.size_of_headers:
            if rva + size > self.size_of_headers:
                raise XEXBasefileError(f"XEX guest range crosses header boundary: {va:#x}")
        elif self.section_at(va, size) is None:
            raise XEXBasefileError(f"XEX guest VA is outside one virtual section: {va:#x}+{size}")
        if rva > len(self.data) or size > len(self.data) - rva:
            raise XEXBasefileError(f"XEX guest VA is not present in decompressed basefile: {va:#x}+{size}")
        return rva

    def file_offset(self, va: int, size: int = 1) -> int:
        """Deprecated alias for basefile_offset(); never a PE raw offset."""
        return self.basefile_offset(va, size)

    def read_va(self, va: int, size: int) -> bytes:
        offset = self.basefile_offset(va, size)
        return self.data[offset:offset + size]

    def u32(self, va: int) -> int:
        return struct.unpack(">I", self.read_va(va, 4))[0]
