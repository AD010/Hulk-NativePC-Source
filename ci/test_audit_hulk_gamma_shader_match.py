#!/usr/bin/env python3
from __future__ import annotations

import hashlib
import json
import struct
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

import audit_hulk_gamma_shader_match as audit
import xxhash

from audit_hulk_gamma_shader_match import (
    AuditError,
    decode_container,
    scan_manifest,
)


def make_container(code_words: tuple[int, ...], *, pixel: bool = True, field_c: int = 0) -> bytes:
    code_be = b"".join(struct.pack(">I", word) for word in code_words)
    virtual_size = 60  # 36-byte ShaderContainer + 24-byte Shader record
    physical_size = len(code_be)
    flags = 0x102A1100 | (0 if pixel else 1)
    header = struct.pack(
        ">9I",
        flags,
        virtual_size,
        physical_size,
        field_c,
        36,  # constant table offset
        0,   # no definition table
        36,  # Shader record offset
        0,
        0,
    )
    shader_record = struct.pack(">6I", 0, len(code_be), 0, 0, 0, 0)
    return header + shader_record + code_be


class GammaShaderCrosswalkTests(unittest.TestCase):
    def test_xxh3_standard_known_answer_vectors(self):
        self.assertEqual(xxhash.xxh3_64_intdigest(b""), 0x2D06800538D394C2)
        self.assertEqual(xxhash.xxh3_64_intdigest(b"abc"), 0x78AF5F94892F3950)

    def _make_private_manifest(self, root: Path, containers: list[tuple[bytes, str, int]]) -> Path:
        shader_dir = root / "Xenos"
        shader_dir.mkdir()
        records = []
        for payload, effect, offset in containers:
            source_sha = hashlib.sha256(payload).hexdigest()
            name = f"{source_sha}.xenos.bin"
            (shader_dir / name).write_bytes(payload)
            stage = "VS" if (struct.unpack_from(">I", payload, 0)[0] & 1) else "PS"
            records.append(
                {
                    "effect": effect,
                    "relative_offset": offset,
                    "stage": stage,
                    "bytes": len(payload),
                    "sha256": source_sha,
                    "private_file": f"Xenos/{name}",
                }
            )
        manifest = root / "manifest.json"
        manifest.write_text(json.dumps({"shader_containers": records}), encoding="utf-8")
        return manifest

    def test_decode_preserves_guest_big_endian_microcode_for_hash(self):
        words = (0x11223344, 0xAABBCCDD, 0x01020304)
        container = make_container(words)
        stage, code_be = decode_container(container)
        self.assertEqual(stage, "PS")
        self.assertEqual(code_be, b"".join(struct.pack(">I", x) for x in words))
        self.assertEqual(
            xxhash.xxh3_64_intdigest(code_be),
            xxhash.xxh3_64_intdigest(b"".join(struct.pack(">I", x) for x in words)),
        )
        self.assertNotEqual(
            xxhash.xxh3_64_intdigest(code_be),
            xxhash.xxh3_64_intdigest(b"".join(struct.pack("<I", x) for x in words)),
        )

    def test_exact_pixel_shader_match(self):
        words = (0x11223344, 0xAABBCCDD, 0x01020304)
        code_guest = b"".join(struct.pack(">I", x) for x in words)
        target = xxhash.xxh3_64_intdigest(code_guest)
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            manifest = self._make_private_manifest(
                root, [(make_container(words), "effect-17", 0x120)]
            )
            result = scan_manifest(manifest, target)
        self.assertEqual(result["status"], "exact_pixel_microcode_match")
        self.assertEqual(result["unique_matching_microcode"], 1)
        self.assertEqual(result["matches"][0]["stage"], "PS")
        self.assertEqual(result["matches"][0]["relative_offset"], 0x120)
        self.assertEqual(result["matches"][0]["xxh3_64_guest_be_microcode"], f"0x{target:016X}")
        self.assertEqual(result["runtime_patch_admission"], "not_authorized_by_this_offline_match")

    def test_different_virtual_metadata_does_not_change_ucode_hash(self):
        words = (0x12345678, 0x87654321, 0x0BADF00D)
        code_guest = b"".join(struct.pack(">I", x) for x in words)
        target = xxhash.xxh3_64_intdigest(code_guest)
        one = make_container(words, field_c=0)
        two = make_container(words, field_c=0xA5A5A5A5)
        with tempfile.TemporaryDirectory() as temp:
            manifest = self._make_private_manifest(
                Path(temp), [(one, "effect-a", 0x40), (two, "effect-b", 0x80)]
            )
            result = scan_manifest(manifest, target)
        self.assertEqual(result["status"], "exact_pixel_microcode_match")
        self.assertEqual(result["unique_matching_microcode"], 1)
        self.assertEqual(result["matching_container_records"], 2)

    def test_same_container_referenced_by_two_effects_preserves_both_records(self):
        words = (0xABCDEF01, 0x10203040, 0x55667788)
        code_guest = b"".join(struct.pack(">I", x) for x in words)
        target = xxhash.xxh3_64_intdigest(code_guest)
        container = make_container(words)
        with tempfile.TemporaryDirectory() as temp:
            manifest = self._make_private_manifest(
                Path(temp), [(container, "effect-a", 0x10), (container, "effect-b", 0x20)]
            )
            result = scan_manifest(manifest, target)
        self.assertEqual(result["matching_container_records"], 2)
        self.assertEqual(result["unique_matching_microcode"], 1)
        self.assertEqual({m["effect"] for m in result["matches"]}, {"effect-a", "effect-b"})

    def test_same_hash_with_distinct_microcode_is_rejected_as_ambiguous(self):
        first = make_container((0x11223344, 0xAABBCCDD, 0x01020304), field_c=0)
        second = make_container((0xCAFEBABE, 0x87654321, 0x0BADF00D), field_c=1)
        with tempfile.TemporaryDirectory() as temp:
            manifest = self._make_private_manifest(
                Path(temp), [(first, "effect-a", 0x40), (second, "effect-b", 0x80)]
            )
            # Force the same synthetic hash for two distinct microcodes to
            # exercise collision handling deterministically.
            with patch.object(audit, "_xxh3_64", return_value=0x123456789ABCDEF0):
                result = scan_manifest(manifest, 0x123456789ABCDEF0)
        self.assertEqual(result["status"], "xxh3_collision_or_ambiguous_microcode")
        self.assertEqual(result["unique_matching_microcode"], 2)
        self.assertEqual(result["matching_container_records"], 2)

    def test_rejects_invalid_physical_range(self):
        broken = bytearray(make_container((1, 2, 3)))
        # Shader physicalOffset is the first uint32 at virtual header +36.
        struct.pack_into(">I", broken, 36, 0xFFFFFFF0)
        with self.assertRaises(AuditError):
            decode_container(bytes(broken))

    def test_rejects_truncated_or_wrong_stage_input(self):
        with self.assertRaises(AuditError):
            decode_container(b"short")
        vertex = make_container((1, 2, 3), pixel=False)
        self.assertEqual(decode_container(vertex)[0], "VS")


if __name__ == "__main__":
    unittest.main(verbosity=2)
