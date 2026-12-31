#!/usr/bin/env python3
"""Strict PE32 file-image reader with section-aware VA mapping."""

from __future__ import annotations

from dataclasses import dataclass
import struct


class PEFormatError(ValueError):
    """Malformed, unsupported, ambiguous, or unbacked PE address."""


@dataclass(frozen=True)
class PESection:
    name: str
    virtual_size: int
    virtual_address: int
    raw_size: int
    raw_pointer: int

    @property
    def mapped_extent(self) -> int:
        # PE VirtualSize defines the in-memory section extent when non-zero.
        # SizeOfRawData can include file-alignment padding past that extent.
        return self.virtual_size if self.virtual_size else self.raw_size

    @property
    def file_backed_extent(self) -> int:
        return min(self.mapped_extent, self.raw_size)


@dataclass(frozen=True)
class PEFileImage:
    data: bytes
    machine: int
    image_base: int
    size_of_image: int
    size_of_headers: int
    section_alignment: int
    file_alignment: int
    sections: tuple[PESection, ...]

    @classmethod
    def parse(
        cls,
        data: bytes,
        *,
        expected_base: int | None = None,
        expected_machine: int | None = None,
        max_size_of_image: int = 128 * 1024 * 1024,
    ) -> "PEFileImage":
        if len(data) < 0x40 or data[:2] != b"MZ":
            raise PEFormatError("PE file image is missing a valid DOS header")
        nt = struct.unpack_from("<I", data, 0x3C)[0]
        if nt < 0x40 or nt + 24 > len(data) or data[nt:nt + 4] != b"PE\0\0":
            raise PEFormatError("PE file image has an invalid NT signature")

        coff = nt + 4
        machine, section_count = struct.unpack_from("<HH", data, coff)
        optional_size = struct.unpack_from("<H", data, coff + 16)[0]
        optional = coff + 20
        if optional_size < 64 or optional + optional_size > len(data):
            raise PEFormatError("Truncated PE optional header")
        if struct.unpack_from("<H", data, optional)[0] != 0x010B:
            raise PEFormatError("PE image is not PE32")
        if not 1 <= section_count <= 96:
            raise PEFormatError(f"Unsupported PE section count: {section_count}")

        image_base = struct.unpack_from("<I", data, optional + 28)[0]
        section_alignment, file_alignment = struct.unpack_from(
            "<II", data, optional + 32
        )
        size_of_image, size_of_headers = struct.unpack_from(
            "<II", data, optional + 56
        )
        if expected_base is not None and image_base != expected_base:
            raise PEFormatError(
                f"PE image base mismatch: expected {expected_base:#x}, got {image_base:#x}"
            )
        if expected_machine is not None and machine != expected_machine:
            raise PEFormatError(
                f"PE machine mismatch: expected {expected_machine:#x}, got {machine:#x}"
            )
        if not size_of_image or size_of_image > max_size_of_image:
            raise PEFormatError(f"Invalid PE SizeOfImage: {size_of_image:#x}")
        if not size_of_headers or size_of_headers > len(data) or size_of_headers > size_of_image:
            raise PEFormatError("Invalid PE SizeOfHeaders")
        if not section_alignment or not file_alignment:
            raise PEFormatError("Invalid PE section/file alignment")

        section_table = optional + optional_size
        table_end = section_table + section_count * 40
        if table_end > len(data) or table_end > size_of_headers:
            raise PEFormatError("Truncated PE section table")

        sections: list[PESection] = []
        names: set[str] = set()
        for index in range(section_count):
            at = section_table + index * 40
            raw_name = data[at:at + 8].split(b"\0", 1)[0]
            try:
                name = raw_name.decode("ascii")
            except UnicodeDecodeError as exc:
                raise PEFormatError("Non-ASCII PE section name") from exc
            virtual_size, virtual_address, raw_size, raw_pointer = struct.unpack_from(
                "<IIII", data, at + 8
            )
            if name in names:
                raise PEFormatError(f"Duplicate PE section name: {name}")
            names.add(name)
            if virtual_size == 0 and raw_size == 0:
                continue
            extent = virtual_size if virtual_size else raw_size
            if virtual_address > size_of_image or extent > size_of_image - virtual_address:
                raise PEFormatError(f"PE section {name} exceeds SizeOfImage")
            if raw_size:
                if raw_pointer > len(data) or raw_size > len(data) - raw_pointer:
                    raise PEFormatError(f"PE section {name} exceeds the file image")
                if raw_pointer < size_of_headers:
                    raise PEFormatError(f"PE section {name} overlaps PE headers")
            sections.append(
                PESection(name, virtual_size, virtual_address, raw_size, raw_pointer)
            )

        ordered = sorted(sections, key=lambda item: item.virtual_address)
        previous_end = 0
        for section in ordered:
            if section.virtual_address < previous_end:
                raise PEFormatError("Overlapping PE virtual sections")
            previous_end = section.virtual_address + section.mapped_extent

        return cls(
            data=bytes(data),
            machine=machine,
            image_base=image_base,
            size_of_image=size_of_image,
            size_of_headers=size_of_headers,
            section_alignment=section_alignment,
            file_alignment=file_alignment,
            sections=tuple(sections),
        )

    def section(self, name: str) -> PESection:
        matches = [section for section in self.sections if section.name == name]
        if len(matches) != 1:
            raise PEFormatError(f"Expected exactly one PE section {name}")
        return matches[0]

    def file_offset(self, va: int, size: int) -> int:
        if size < 0 or va < self.image_base:
            raise PEFormatError(f"Invalid PE VA range: {va:#x}+{size}")
        rva = va - self.image_base
        if rva > self.size_of_image or size > self.size_of_image - rva:
            raise PEFormatError(f"PE VA range exceeds SizeOfImage: {va:#x}+{size}")
        if rva < self.size_of_headers:
            if rva + size > self.size_of_headers or rva + size > len(self.data):
                raise PEFormatError(f"PE header RVA is not file-backed: {va:#x}+{size}")
            return rva

        matches = [
            section for section in self.sections
            if section.virtual_address <= rva
            and rva + size <= section.virtual_address + section.mapped_extent
        ]
        if len(matches) != 1:
            raise PEFormatError(
                f"PE VA is outside one unambiguous section: {va:#x}+{size}"
            )
        section = matches[0]
        delta = rva - section.virtual_address
        file_backed_extent = section.file_backed_extent
        if delta > file_backed_extent or size > file_backed_extent - delta:
            raise PEFormatError(
                f"PE VA range is not file-backed in {section.name}: {va:#x}+{size}"
            )
        offset = section.raw_pointer + delta
        if offset > len(self.data) or size > len(self.data) - offset:
            raise PEFormatError(f"PE raw range exceeds file image: {va:#x}+{size}")
        return offset

    def read_va(self, va: int, size: int) -> bytes:
        offset = self.file_offset(va, size)
        return self.data[offset:offset + size]

    def loaded_offset(self, va: int, size: int) -> int:
        """Resolve a VA in an XEX image already laid out at PE RVAs."""
        if size < 0 or va < self.image_base:
            raise PEFormatError(f"Invalid loaded-image VA range: {va:#x}+{size}")
        rva = va - self.image_base
        if rva > self.size_of_image or size > self.size_of_image - rva:
            raise PEFormatError(f"Loaded-image VA range exceeds SizeOfImage: {va:#x}+{size}")
        if rva < self.size_of_headers:
            if rva + size > self.size_of_headers or rva + size > len(self.data):
                raise PEFormatError(f"Loaded-image header range unavailable: {va:#x}+{size}")
            return rva
        matches = [
            section for section in self.sections
            if section.virtual_address <= rva
            and rva + size <= section.virtual_address + section.mapped_extent
        ]
        if len(matches) != 1:
            raise PEFormatError(f"Loaded-image VA is outside one section: {va:#x}+{size}")
        if rva > len(self.data) or size > len(self.data) - rva:
            raise PEFormatError(f"Loaded-image bytes unavailable: {va:#x}+{size}")
        return rva

    def read_loaded_va(self, va: int, size: int) -> bytes:
        """Read a guest VA from the decompressed XEX basefile (VA - ImageBase)."""
        offset = self.loaded_offset(va, size)
        return self.data[offset:offset + size]

    def reconstruct_loaded_image(self) -> bytes:
        """Copy headers and file-backed sections from raw offsets to their RVAs."""
        loaded = bytearray(self.size_of_image)
        loaded[:self.size_of_headers] = self.data[:self.size_of_headers]
        ranges: list[tuple[int, int, str]] = []
        for section in self.sections:
            if not section.raw_size:
                continue
            file_backed_extent = section.file_backed_extent
            end = section.virtual_address + file_backed_extent
            if end > self.size_of_image:
                raise PEFormatError(
                    f"PE file-backed section {section.name} exceeds loaded image bounds"
                )
            ranges.append((section.virtual_address, end, section.name))
        ranges.sort()
        for previous, current in zip(ranges, ranges[1:]):
            if current[0] < previous[1]:
                raise PEFormatError(
                    f"PE raw section copies overlap: {previous[2]} and {current[2]}"
                )
        for section in self.sections:
            if section.file_backed_extent:
                start = section.virtual_address
                end = start + section.file_backed_extent
                loaded[start:end] = self.data[
                    section.raw_pointer:section.raw_pointer + section.file_backed_extent
                ]
        return bytes(loaded)

    def section_manifest(self) -> list[dict[str, str]]:
        return [
            {
                "name": section.name,
                "virtual_address": f"0x{section.virtual_address:X}",
                "virtual_size": f"0x{section.virtual_size:X}",
                "raw_pointer": f"0x{section.raw_pointer:X}",
                "raw_size": f"0x{section.raw_size:X}",
            }
            for section in self.sections
        ]
