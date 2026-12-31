from __future__ import annotations

import hashlib
import json
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch

from crosswalk_gamma_decomp import FunctionIndex
from test_crosswalk_gamma_decomp import record
from test_import_gamma_decomp_archive import build_zip, default_function_rows
from import_gamma_decomp_archive import load_archive
from verify_gamma_stub_targets import (
    decode_immediate_branch_target,
    load_mapped_image,
    read_be32_at,
    resolve_verified_chain,
    run_verification,
    source_image_compatibility,
    verify_mapped_pe_identity,
    verify_stub_edges,
)

BASE = 0x82000000


def encode_b(pc: int, target: int, link: bool = False, absolute: bool = False) -> int:
    displacement = (target if absolute else target - pc) & 0x03FFFFFC
    word = (18 << 26) | displacement
    if absolute:
        word |= 0x2
    if link:
        word |= 0x1
    return word


def make_pe_image(size: int = 0x20000) -> bytearray:
    image = bytearray(size)
    image[:2] = b"MZ"
    nt = 0x80
    struct.pack_into("<I", image, 0x3C, nt)
    image[nt:nt + 4] = b"PE\0\0"
    struct.pack_into("<H", image, nt + 20, 0xE0)
    optional = nt + 24
    struct.pack_into("<H", image, optional, 0x010B)
    struct.pack_into("<I", image, optional + 28, BASE)
    struct.pack_into("<I", image, optional + 56, size)
    return image


def put_word(image: bytearray, va: int, word: int) -> None:
    struct.pack_into(">I", image, va - BASE, word)



def make_pe_file_image(size_of_image: int = 0x2000) -> bytearray:
    if size_of_image < 0x2000 or size_of_image & 0xFFF:
        raise ValueError("fixture SizeOfImage must be 4 KiB aligned and >= 0x2000")
    raw_pointer = 0x400
    text_rva = 0x1000
    raw_size = size_of_image - text_rva
    image = bytearray(raw_pointer + raw_size)
    image[:2] = b"MZ"
    nt = 0x80
    struct.pack_into("<I", image, 0x3C, nt)
    image[nt:nt + 4] = b"PE\0\0"
    struct.pack_into("<HH", image, nt + 4, 0x01F2, 1)
    struct.pack_into("<H", image, nt + 20, 0xE0)
    optional = nt + 24
    struct.pack_into("<H", image, optional, 0x010B)
    struct.pack_into("<I", image, optional + 28, BASE)
    struct.pack_into("<II", image, optional + 32, 0x1000, 0x200)
    struct.pack_into("<I", image, optional + 56, size_of_image)
    struct.pack_into("<I", image, optional + 60, 0x400)
    section = optional + 0xE0
    image[section:section + 8] = b".text\0\0\0"
    struct.pack_into("<IIII", image, section + 8, raw_size, text_rva, raw_size, raw_pointer)
    return image


def put_file_word(image: bytearray, va: int, word: int) -> None:
    offset = 0x400 + (va - BASE - 0x1000)
    struct.pack_into(">I", image, offset, word)

class SourceCompatibilityTests(unittest.TestCase):
    def test_source_hashes_must_match_before_instruction_comparison(self):
        mismatch=source_image_compatibility({
            "gamma_source_xex_sha256":"0d99a3df3d4947d2af0c85971e9ffe894fc4aa96d115c41c8b3226f139a8d5ad",
            "pinned_nativepc_xex_sha256":"346a73690303f6633bfdaf9850e78793fe07cdbfb8f849b89fbee320630b11f0",
        })
        self.assertFalse(mismatch["compatible"])
        self.assertFalse(mismatch["instruction_comparison_permitted"])
        self.assertEqual(mismatch["status"],"skipped_incompatible_source_image")
        self.assertEqual(
            mismatch["reason"],"gamma_and_nativepc_source_xex_sha256_differ")

    def test_matching_source_hashes_allow_instruction_comparison(self):
        digest="a"*64
        match=source_image_compatibility({
            "gamma_source_xex_sha256":digest,
            "pinned_nativepc_xex_sha256":digest.upper(),
        })
        self.assertTrue(match["compatible"])
        self.assertTrue(match["instruction_comparison_permitted"])
        self.assertEqual(match["status"],"compatible_source_xex")

    def test_missing_or_malformed_source_hashes_never_allow_comparison(self):
        for source in ({}, {"gamma_source_xex_sha256":"bad",
                            "pinned_nativepc_xex_sha256":"a"*64}):
            with self.subTest(source=source):
                result=source_image_compatibility(source)
                self.assertFalse(result["compatible"])
                self.assertFalse(result["instruction_comparison_permitted"])


class BranchCodecTests(unittest.TestCase):
    def test_forward_backward_absolute_and_link_rejection(self):
        self.assertEqual(
            decode_immediate_branch_target(0x1000, encode_b(0x1000, 0x1010)), 0x1010
        )
        self.assertEqual(
            decode_immediate_branch_target(0x1000, encode_b(0x1000, 0x0F00)), 0x0F00
        )
        self.assertEqual(
            decode_immediate_branch_target(0x1000, encode_b(0x1000, 0x00500000, absolute=True)),
            0x00500000,
        )
        self.assertEqual(
            decode_immediate_branch_target(0x82000000, encode_b(0x82000000, 0x82805000)),
            0x82805000,
        )
        self.assertIsNone(
            decode_immediate_branch_target(0x1000, encode_b(0x1000, 0x2000, link=True))
        )
        self.assertIsNone(decode_immediate_branch_target(0x1000, 0x4E800420))
        self.assertIsNone(decode_immediate_branch_target(0x1000, 0x4E800020))
        wrapped = decode_immediate_branch_target(0xFFFFFFFC, encode_b(0xFFFFFFFC, 0))
        self.assertEqual(wrapped, 0)

    def test_pe_and_sha_validation_and_mapped_bounds(self):
        with tempfile.TemporaryDirectory() as td:
            path = Path(td) / "mapped.bin"
            image = make_pe_file_image(0x2000)
            put_file_word(image, BASE + 0x1000, 0x60000000)
            path.write_bytes(image)
            digest = hashlib.sha256(bytes(image)).hexdigest()
            loaded, mapped_size = load_mapped_image(path, digest, BASE)
            self.assertEqual(len(loaded), 0x2000)
            self.assertEqual(mapped_size, 0x2000)
            self.assertEqual(read_be32_at(loaded, BASE, BASE + 0x1000), 0x60000000)
            self.assertNotEqual(bytes(image[0x1000:0x1004]), bytes([0x60, 0, 0, 0]))
            with self.assertRaisesRegex(ValueError, "SHA-256 mismatch"):
                load_mapped_image(path, "0" * 64, BASE)

            bad_base = make_pe_file_image(0x2000)
            struct.pack_into("<I", bad_base, 0x80 + 24 + 28, 0x90000000)
            wrong_base = Path(td) / "wrong-base.bin"
            wrong_base.write_bytes(bad_base)
            with self.assertRaisesRegex(ValueError, "base mismatch"):
                load_mapped_image(
                    wrong_base, hashlib.sha256(bytes(bad_base)).hexdigest(), BASE
                )

            bad_magic = make_pe_file_image(0x2000)
            struct.pack_into("<H", bad_magic, 0x80 + 24, 0x020B)
            with self.assertRaisesRegex(ValueError, "not PE32"):
                verify_mapped_pe_identity(bytes(bad_magic), BASE)

            truncated = make_pe_file_image(0x2000)
            struct.pack_into("<H", truncated, 0x80 + 20, 0x10)
            with self.assertRaisesRegex(ValueError, "Truncated PE"):
                verify_mapped_pe_identity(bytes(truncated), BASE)

        self.assertIsNone(read_be32_at(b"\0" * 16, BASE, BASE - 4))
        self.assertIsNone(read_be32_at(b"\0" * 16, BASE, BASE + 2))
        self.assertIsNone(read_be32_at(b"\0" * 16, BASE, BASE + 16))
        self.assertIsNone(read_be32_at(b"\0" * 16, BASE, BASE + 8, 8))


class VerifiedChainTests(unittest.TestCase):
    def test_only_verified_unlinked_branches_form_chains(self):
        records = [
            record(0x82001000, 16, "matched", "fA"),
            record(0x82001100, 16, "jump_stub", jump_target="0x82001200"),
            record(0x82001200, 16, "jump_stub", jump_target="0x82001000"),
            record(0x82001300, 16, "jump_stub", jump_target="0x82001000"),
            record(0x82001400, 16, "jump_stub", jump_target="0x82001000"),
            record(0x82001500, 16, "jump_stub", jump_target="0x82001600"),
            record(0x82001600, 16, "jump_stub", jump_target="0x82001500"),
            record(0x83000000, 16, "jump_stub", jump_target="0x82001000"),
        ]
        image = make_pe_image(0x2000)
        put_word(image, 0x82001100, encode_b(0x82001100, 0x82001200))
        put_word(image, 0x82001200, encode_b(0x82001200, 0x82001000))
        put_word(image, 0x82001300, encode_b(0x82001300, 0x82001800))
        put_word(image, 0x82001400, encode_b(0x82001400, 0x82001000, link=True))
        put_word(image, 0x82001500, encode_b(0x82001500, 0x82001600))
        put_word(image, 0x82001600, encode_b(0x82001600, 0x82001500))

        edges, summary = verify_stub_edges(records, bytes(image), BASE, 0x2000)
        self.assertEqual(
            edges,
            {
                0x82001100: 0x82001200,
                0x82001200: 0x82001000,
                0x82001500: 0x82001600,
                0x82001600: 0x82001500,
            },
        )
        self.assertEqual(summary["outcome_counts"], {
            "not_unlinked_immediate_b_branch": 1,
            "target_mismatch": 1,
            "unmapped_or_unaligned_address": 1,
            "verified": 4,
        })

        index = FunctionIndex(records)
        result = resolve_verified_chain(index, edges, 0x82001100)
        self.assertEqual(result["outcome"], "terminal_function")
        self.assertEqual(result["hops"], 2)
        self.assertEqual(result["terminal"]["function"], "fA")
        self.assertEqual(
            resolve_verified_chain(index, edges, 0x82001300)["outcome"],
            "initial_unverified_stub",
        )
        self.assertEqual(resolve_verified_chain(index, edges, 0x82001500)["outcome"], "cycle")
        self.assertEqual(
            resolve_verified_chain(index, edges, 0x82001000)["outcome"],
            "terminal_function",
        )
        with self.assertRaises(ValueError):
            resolve_verified_chain(index, edges, 0x82001100, max_hops=-1)

        # A verified edge into a second, unverified stub must stop at that hop.
        second_records = [
            record(0x82002000, 16, "matched", "fZ"),
            record(0x82002100, 16, "jump_stub", jump_target="0x82002200"),
            record(0x82002200, 16, "jump_stub", jump_target="0x82002000"),
        ]
        second_image = make_pe_image(0x3000)
        put_word(second_image, 0x82002100, encode_b(0x82002100, 0x82002200))
        put_word(second_image, 0x82002200, encode_b(0x82002200, 0x82003000))
        second_edges, _ = verify_stub_edges(
            second_records, bytes(second_image), BASE, 0x3000
        )
        second = resolve_verified_chain(
            FunctionIndex(second_records), second_edges, 0x82002100
        )
        self.assertEqual(second["outcome"], "unverified_stub_chain_hop")
        self.assertIsNone(second["terminal"])

        # Raw instruction words must never be serialized into the verification report.
        serialized = json.dumps(summary)
        for forbidden in ("48000040", "0x48000040", "4E800420"):
            self.assertNotIn(forbidden, serialized)

    def test_end_to_end_cli_and_owner_sets_are_read_only(self):
        image = make_pe_file_image(0x400000)
        stub_address = 0x822D0770
        target_address = 0x8221D888
        put_file_word(image, stub_address, encode_b(stub_address, target_address))
        rows = default_function_rows()
        rows[4] = (
            "fn_stub", f"{stub_address:08X}", "16", "jump stub", "", "",
            f"Jumps to fn_{target_address:08X}", "",
        )
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            archive_path = root / "fixture.zip"
            archive_sha = build_zip(archive_path, function_rows=rows)
            image_path = root / "mapped.bin"
            image_bytes = bytes(image)
            image_path.write_bytes(image_bytes)
            image_sha = hashlib.sha256(image_bytes).hexdigest()

            repo = root / "repo"
            (repo / "native_port/recompiler/config").mkdir(parents=True)
            (repo / "native_port/src").mkdir(parents=True)
            (repo / "native_port/recompiler/config/game.toml").write_text(
                "[symbols]\n", encoding="utf-8"
            )
            (repo / "native_port/src/xex_guest_runtime_api.h").write_text(
                "", encoding="utf-8"
            )
            (repo / "native_port/missing_funcs.toml").write_text(
                f'[functions]\n"0x{stub_address:08X}" = {{}}\n', encoding="utf-8"
            )
            (repo / "native_port/indirect_funcs.toml").write_text(
                "[functions]\n", encoding="utf-8"
            )
            missing_before = (repo / "native_port/missing_funcs.toml").read_bytes()

            archive_data = load_archive(archive_path, archive_sha)
            compatible_source = dict(archive_data["source"])
            compatible_source["pinned_nativepc_xex_sha256"] = (
                compatible_source["gamma_source_xex_sha256"]
            )
            with patch(
                "verify_gamma_stub_targets.load_archive",
                return_value={**archive_data, "source": compatible_source},
            ):
                report = run_verification(
                    archive_path, image_path, repo, archive_sha, image_sha, BASE
                )
            self.assertTrue(report["source_compatibility"]["compatible"])
            self.assertTrue(
                report["stub_verification"]["instruction_comparison_performed"]
            )
            summary = report["repository_sets_on_verified_edges"]["missing_funcs_toml"]
            self.assertEqual(summary["verified_initial_jump_stubs"], 1)
            self.assertEqual(
                summary["unique_instruction_proven_terminal_game_targets"], 1
            )
            self.assertEqual(
                report["verified_unique_terminal_targets"]["sets"]["missing_funcs_toml"],
                [f"0x{target_address:08X}"],
            )
            self.assertEqual(
                (repo / "native_port/missing_funcs.toml").read_bytes(), missing_before
            )

            output = root / "out.json"
            script = Path(__file__).resolve().parents[1] / "ci/verify_gamma_stub_targets.py"
            command = [
                sys.executable, str(script), str(archive_path),
                "--mapped-image", str(image_path), "--root", str(repo),
                "--expected-archive-sha256", archive_sha,
                "--expected-image-sha256", image_sha, "--image-base", hex(BASE),
                "--json-out", str(output),
            ]
            run = subprocess.run(command, capture_output=True, text=True, check=False)
            self.assertEqual(run.returncode, 0, run.stderr)
            data = json.loads(output.read_text(encoding="utf-8"))
            self.assertFalse(data["source_compatibility"]["compatible"])
            self.assertEqual(
                data["stub_verification"]["verification_status"],
                "skipped_incompatible_source_image",
            )
            self.assertIsNone(data["stub_verification"]["verified_stub_edges"])
            self.assertFalse(
                data["stub_verification"]["instruction_comparison_performed"]
            )
            self.assertIsNone(data["repository_sets_on_verified_edges"])
            repeated = subprocess.run(
                command, capture_output=True, text=True, check=False
            )
            self.assertNotEqual(repeated.returncode, 0)
            self.assertIn("--replace", repeated.stderr)


if __name__ == "__main__":
    unittest.main(verbosity=2)
