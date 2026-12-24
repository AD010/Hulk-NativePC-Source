"""Fail-closed acceptance checks for a genuinely Xbox-runtime-free Win64 build."""
from __future__ import annotations

from pathlib import PurePosixPath
import io
import os
import struct
import zlib
from typing import BinaryIO, Iterable

# Secondary tripwires for known guest/runtime implementation residue.
FORBIDDEN_EXECUTABLE_MARKERS = (
    b"hulk_pc_guest_image",
    b"hulkpc01",
    b"xexrecomp",
    b"xbox360xexrecomp",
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
    b"installoriginaleorgameassetroot",
    b"findgraphicsarchives",
    b"eor_native_archive_source",
    b"xex_guest_runtime_api",
    b"hulk_eor_guest_bridge",
    b"hulk_xex_host_services",
    b"hulkxexruntimeinstallhostservicesv1",
    b"hulknativebuildxexhostservicesv1",
    b"index.ind",
    b"models.arc",
    b"textures.arc",
    b"texstreams.arc",
    b"shaderref.arc",
    b"default.xex",
)

FORBIDDEN_PACKAGE_SUFFIXES = {
    ".xex", ".xbe", ".iso", ".xiso", ".arc", ".ind",
}
REQUIRED_NATIVE_ASSETS = {"models.hpk", "textures.hpk"}
MODEL_MAGIC = b"HULKMPK1"
TEXTURE_MAGIC = b"HULKTPK1"
MODEL_MAX_ENTRIES = 16384
TEXTURE_MAX_ENTRIES = 32768
MODEL_MAX_ENTRY_BYTES = 64 << 20
TEXTURE_MAX_ENTRY_BYTES = 256 << 20
PACKAGE_HEADER_BYTES = 32
PACKAGE_DIRECTORY_ENTRY_BYTES = 24
CRC_CHUNK_BYTES = 4 << 20


def audit_executable_bytes(executable: bytes) -> None:
    """Require an AMD64 PE and reject recognizable guest/runtime markers."""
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
    for marker in FORBIDDEN_EXECUTABLE_MARKERS:
        if (marker in folded or
                marker.decode("ascii").encode("utf-16le").lower() in folded):
            raise ValueError(
                "Zero-Xbox executable audit rejected embedded runtime marker: "
                + marker.decode("ascii")
            )


def _read_exact(stream: BinaryIO, size: int, what: str) -> bytes:
    data = stream.read(size)
    if len(data) != size:
        raise ValueError("Truncated NativePC " + what)
    return data


def audit_native_asset_package_stream(
    stream: BinaryIO, total_size: int, expected_magic: bytes
) -> None:
    """Validate the exact HPK v1 header/directory/payload layout used by C++.

    Header: magic[8], version:u32, headerBytes:u32, count:u32,
    entryBytes:u32, directoryCRC32:u32, reserved:u32.
    Entry: resourceHash:u32, payloadCRC32:u32, absoluteOffset:u64, size:u64.

    The C++ model reader permits aligned gaps between model payloads; the
    texture reader requires packed, contiguous payloads. Both readers require
    sorted nonzero hashes, nonoverlapping ranges and the last payload to end
    exactly at EOF. The validator also checks every payload CRC in streaming
    chunks, including multi-gigabyte packages without loading them in memory.
    """
    if expected_magic == MODEL_MAGIC:
        max_entries, max_entry = MODEL_MAX_ENTRIES, MODEL_MAX_ENTRY_BYTES
    elif expected_magic == TEXTURE_MAGIC:
        max_entries, max_entry = TEXTURE_MAX_ENTRIES, TEXTURE_MAX_ENTRY_BYTES
    else:
        raise ValueError("Unknown NativePC package magic")
    if total_size < PACKAGE_HEADER_BYTES:
        raise ValueError("NativePC asset package is shorter than its header")

    stream.seek(0)
    header = _read_exact(stream, PACKAGE_HEADER_BYTES, "asset package header")
    if header[:8] != expected_magic:
        raise ValueError(
            "NativePC asset package has the wrong host format: "
            + expected_magic.decode("ascii")
        )
    version, header_bytes, count, entry_bytes, directory_crc, reserved = struct.unpack_from(
        "<IIIIII", header, 8
    )
    if (version != 1 or header_bytes != PACKAGE_HEADER_BYTES or
            count == 0 or count > max_entries or
            entry_bytes != PACKAGE_DIRECTORY_ENTRY_BYTES or reserved != 0):
        raise ValueError("NativePC asset package directory header is invalid")

    directory_size = count * entry_bytes
    data_start = PACKAGE_HEADER_BYTES + directory_size
    if data_start > total_size:
        raise ValueError("NativePC asset package directory exceeds file extent")
    directory = _read_exact(stream, directory_size, "asset package directory")
    if (zlib.crc32(directory) & 0xFFFFFFFF) != directory_crc:
        raise ValueError("NativePC asset package directory CRC mismatch")

    previous_hash = 0
    previous_end = data_start
    for index in range(count):
        offset = index * entry_bytes
        resource_hash, payload_crc, payload_offset, payload_size = struct.unpack_from(
            "<IIQQ", directory, offset
        )
        if (resource_hash == 0 or resource_hash <= previous_hash or
                payload_offset < previous_end or payload_size == 0 or
                payload_size > max_entry or payload_offset > total_size or
                payload_size > total_size - payload_offset):
            raise ValueError("NativePC asset package entry ordering/range is invalid")
        if expected_magic == TEXTURE_MAGIC and payload_offset != previous_end:
            raise ValueError("NativePC texture package contains an unindexed gap")

        stream.seek(payload_offset)
        remaining = payload_size
        calculated_crc = 0
        while remaining:
            chunk = stream.read(min(remaining, CRC_CHUNK_BYTES))
            if not chunk:
                raise ValueError("Truncated NativePC asset package payload")
            calculated_crc = zlib.crc32(chunk, calculated_crc)
            remaining -= len(chunk)
        if (calculated_crc & 0xFFFFFFFF) != payload_crc:
            raise ValueError("NativePC asset package payload CRC mismatch")
        previous_hash = resource_hash
        previous_end = payload_offset + payload_size

    if previous_end != total_size:
        raise ValueError("NativePC asset package contains trailing/unindexed bytes")


def audit_native_asset_package_bytes(data: bytes, expected_magic: bytes) -> None:
    package = bytes(data)
    audit_native_asset_package_stream(io.BytesIO(package), len(package), expected_magic)


def audit_native_asset_packages(model_path, texture_path) -> None:
    import os
    for path, magic in ((model_path, MODEL_MAGIC), (texture_path, TEXTURE_MAGIC)):
        if not os.path.isfile(path) or os.path.islink(path):
            raise ValueError("Required converted NativePC asset package is missing/invalid: " + str(path))
        total_size = os.path.getsize(path)
        with open(path, "rb") as stream:
            audit_native_asset_package_stream(stream, total_size, magic)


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
