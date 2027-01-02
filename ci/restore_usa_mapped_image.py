#!/usr/bin/env python3
"""Decrypt the authenticated USA XEX payload into its decompressed XEX basefile.

The XEX Basic block stream is emitted sequentially at the XEX LoadAddress. The
result is already in guest-memory layout: runtime bytes are read at
basefile[guest_VA - LoadAddress]. PE PointerToRawData remains section metadata
and must not be applied as a second section remap.

The historical module filename and MAPPED_* constants remain compatibility
aliases; the returned bytes are an XEX basefile, not a conventional PE file
image or a Windows-loaded PE reconstruction.
"""
from __future__ import annotations

import argparse
import hashlib
import struct
from pathlib import Path
import sys

from cryptography.hazmat.primitives.ciphers import Cipher, algorithms, modes

XEX_SHA256 = "346a73690303f6633bfdaf9850e78793fe07cdbfb8f849b89fbee320630b11f0"
BASEFILE_SHA256 = "aeb9ff9e6a16f5867b69c0cb626aa8e56d9bd96f820ddd34ab5b25f6faadde29"
BASEFILE_SIZE = 21_594_112
# Compatibility aliases for callers of the historical module.
MAPPED_SHA256 = BASEFILE_SHA256
MAPPED_SIZE = BASEFILE_SIZE
FORMAT_KEY = bytes.fromhex("20B185A59D28FDC340583FBB0896BF91")


def restore(data: bytes) -> bytes:
    if hashlib.sha256(data).hexdigest() != XEX_SHA256:
        raise ValueError("unexpected USA XEX SHA-256")
    if len(data) < 24:
        raise ValueError("truncated XEX header")

    magic, _, payload, _, security, optional_count = struct.unpack_from(">6I", data)
    if (
        magic != 0x58455832
        or optional_count > (len(data) - 24) // 8
        or not 24 + optional_count * 8 <= payload <= len(data)
        or security + 0x160 > payload
    ):
        raise ValueError("invalid XEX header bounds")

    optional = dict(
        struct.unpack_from(">II", data, 24 + index * 8)
        for index in range(optional_count)
    )
    format_offset = optional.get(0x3FF)
    if format_offset is None or not 0 <= format_offset <= payload - 8:
        raise ValueError("missing or invalid XEX format header")

    format_size, encryption, compression = struct.unpack_from(">IHH", data, format_offset)
    if (
        format_size < 8
        or (format_size - 8) % 8
        or format_offset + format_size > payload
        or (encryption, compression) != (1, 1)
    ):
        raise ValueError("unsupported XEX encryption/compression format")

    blocks = list(struct.iter_unpack(">II", data[format_offset + 8:format_offset + format_size]))
    if (
        not blocks
        or any(encrypted % 16 for encrypted, _ in blocks)
        or sum(encrypted for encrypted, _ in blocks) != len(data) - payload
        or sum(encrypted + zero_fill for encrypted, zero_fill in blocks) != MAPPED_SIZE
    ):
        raise ValueError("invalid XEX basic-block totals")

    key_cipher = Cipher(algorithms.AES(FORMAT_KEY), modes.ECB()).decryptor()
    aes_key = key_cipher.update(data[security + 0x150:security + 0x160]) + key_cipher.finalize()
    decryptor = Cipher(algorithms.AES(aes_key), modes.CBC(bytes(16))).decryptor()

    position = payload
    output = bytearray()
    for encrypted_size, zero_fill_size in blocks:
        output.extend(decryptor.update(data[position:position + encrypted_size]))
        output.extend(bytes(zero_fill_size))
        position += encrypted_size
    output.extend(decryptor.finalize())

    basefile_image = bytes(output)
    if (
        len(basefile_image) != MAPPED_SIZE
        or basefile_image[:2] != b"MZ"
        or hashlib.sha256(basefile_image).hexdigest() != MAPPED_SHA256
    ):
        raise ValueError("restored USA XEX basefile failed exact identity check")
    return basefile_image


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("xex", type=Path)
    parser.add_argument("basefile", type=Path, help="output path for the decompressed XEX basefile")
    args = parser.parse_args(argv)
    try:
        source = args.xex.expanduser().resolve()
        output = args.basefile.expanduser().resolve()
        if source == output:
            raise ValueError("basefile output must not overwrite the source XEX")
        mapped = restore(source.read_bytes())
        output.parent.mkdir(parents=True, exist_ok=True)
        output.write_bytes(mapped)
        print(f"restored_xex_basefile_size={len(mapped)}")
        print(f"restored_xex_basefile_sha256={hashlib.sha256(mapped).hexdigest()}")
        # Legacy CLI aliases retained; this is not a second PE section remap.
        print(f"mapped_size={len(mapped)}")
        print(f"mapped_sha256={hashlib.sha256(mapped).hexdigest()}")
        return 0
    except (OSError, ValueError, struct.error) as exc:
        print(f"error: {exc}", file=sys.stderr)
        return 2


if __name__ == "__main__":
    raise SystemExit(main())
