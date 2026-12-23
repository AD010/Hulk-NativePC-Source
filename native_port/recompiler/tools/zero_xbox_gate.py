"""Fail-closed acceptance checks for a genuinely Xbox-runtime-free Win64 build."""
from __future__ import annotations

from pathlib import PurePosixPath
import struct
from typing import Iterable

# Search both normal PE strings and UTF-16LE resource/import names. These are
# platform/runtime markers, not arbitrary occurrences in source documentation.
FORBIDDEN_EXECUTABLE_MARKERS = (
    b"hulk_pc_guest_image",
    b"hulkpc01",
    b"xexrecomp",
    b"xbox360xexrecomp",
    b"xbox",
    b"xdk",
    b"xboxkrnl",
    b"xam.xex",
    b"xamloader",
    b"xexload",
    b"ppcimageconfig",
    b"ppc_func",
    b"guest_memory",
    b"rexruntime",
    b"rexgpu-xenos",
    b"xenos",
    b"edram",
    b"pm4",
)

FORBIDDEN_PACKAGE_SUFFIXES = {
    ".xex", ".xbe", ".iso", ".xiso", ".arc", ".ind",
}
REQUIRED_NATIVE_ASSETS = {"models.hpk", "textures.hpk"}


def audit_executable_bytes(executable: bytes) -> None:
    """Require a valid x64 PE and reject recognizable guest/Xbox runtime residue."""
    if not isinstance(executable, (bytes, bytearray, memoryview)):
        raise ValueError("NativePC executable bytes are unavailable")
    image = bytes(executable)
    if len(image) < 0x100 or image[:2] != b"MZ":
        raise ValueError("NativePC executable is not a valid PE image")
    pe_offset = struct.unpack_from("<I", image, 0x3C)[0]
    if pe_offset < 0x40 or pe_offset > len(image) - 24:
        raise ValueError("NativePC PE header offset is invalid")
    if image[pe_offset:pe_offset + 4] != b"PE\0\0":
        raise ValueError("NativePC executable has no PE signature")
    machine = struct.unpack_from("<H", image, pe_offset + 4)[0]
    if machine != 0x8664:
        raise ValueError(f"NativePC executable is not AMD64 (PE machine=0x{machine:04X})")

    folded = image.lower()
    folded_utf16 = image.lower()
    for marker in FORBIDDEN_EXECUTABLE_MARKERS:
        if marker in folded or marker.decode("ascii").encode("utf-16le").lower() in folded_utf16:
            raise ValueError(
                "Zero-Xbox executable audit rejected embedded runtime marker: "
                + marker.decode("ascii")
            )


def audit_native_asset_package_header(
    header: bytes, total_size: int, expected_magic: bytes
) -> None:
    """Validate a converted HULKMPK1/HULKTPK1 v1 package header and exact extent."""
    if not isinstance(header, (bytes, bytearray, memoryview)) or len(header) < 32:
        raise ValueError("NativePC asset package header is truncated")
    package_header = bytes(header[:32])
    if len(expected_magic) != 8 or package_header[:8] != expected_magic:
        raise ValueError(
            "NativePC asset package has the wrong host format: "
            + expected_magic.decode("ascii", errors="replace")
        )
    version, entry_count, payload_bytes = struct.unpack_from("<IIQ", package_header, 8)
    if version != 1 or entry_count == 0 or payload_bytes == 0:
        raise ValueError("NativePC asset package has an invalid version or empty directory/payload")
    expected_size = 32 + entry_count * 24 + payload_bytes
    if expected_size != total_size:
        raise ValueError(
            "NativePC asset package directory/payload extent mismatch "
            f"(expected {expected_size}, got {total_size})"
        )


def audit_native_asset_package_bytes(data: bytes, expected_magic: bytes) -> None:
    package = bytes(data)
    audit_native_asset_package_header(package[:32], len(package), expected_magic)


def audit_native_asset_packages(model_path, texture_path) -> None:
    import os
    for path, magic in ((model_path, b"HULKMPK1"), (texture_path, b"HULKTPK1")):
        if not os.path.isfile(path) or os.path.islink(path):
            raise ValueError("Required converted NativePC asset package is missing or invalid: " + str(path))
        total_size = os.path.getsize(path)
        with open(path, "rb") as stream:
            header = stream.read(32)
        audit_native_asset_package_header(header, total_size, magic)


def audit_archive_members(names: Iterable[str]) -> None:
    """Require converted native assets and reject original Xbox files/containers."""
    members = list(names)
    folded = [name.casefold() for name in members]
    if len(folded) != len(set(folded)):
        raise ValueError("NativePC package contains duplicate case-insensitive paths")

    for name in members:
        path = PurePosixPath(name)
        if path.is_absolute() or any(part in ("", ".", "..") for part in path.parts):
            raise ValueError("NativePC package contains an unsafe path: " + name)
        if path.suffix.casefold() in FORBIDDEN_PACKAGE_SUFFIXES:
            raise ValueError("Zero-Xbox package audit rejected original Xbox container: " + name)
        if name.casefold().startswith(("data/", "assets/", "xbox/", "xbox360/")):
            raise ValueError("Zero-Xbox package audit rejected original game-data tree: " + name)

    root_members = {PurePosixPath(name).name.casefold() for name in members
                    if len(PurePosixPath(name).parts) == 1}
    missing = REQUIRED_NATIVE_ASSETS - root_members
    if missing:
        raise ValueError(
            "Zero-Xbox package is missing converted native asset packages: "
            + ", ".join(sorted(missing))
        )
