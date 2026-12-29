from __future__ import annotations

import csv
import hashlib
import io
from pathlib import Path
import tempfile
import unittest
import warnings
import zipfile

from import_gamma_decomp_archive import (
    GAMMA_SOURCE_XEX_SHA256,
    PINNED_NATIVEPC_XEX_SHA256,
    ImportError,
    SCHEMAS,
    load_archive,
)

FUNCTION_COLUMNS = SCHEMAS["functions.tsv"]


def tsv(headers, rows):
    stream = io.StringIO(newline="")
    writer = csv.writer(
        stream, delimiter="\t", lineterminator="\n", quoting=csv.QUOTE_NONE
    )
    writer.writerow(headers)
    writer.writerows(rows)
    return stream.getvalue().encode("utf-8")


def default_function_rows():
    return [
        ("f1", "8221D888", "100", "matched", "matched/821B0000.cpp", "GetRagePoints", "score", ""),
        ("f2", "821D0770", "120", "open", "drafts/821D0000.cpp", "EarlyAnimComplete", "callback", "92"),
        ("f3", "821D0000", "40", "open", "", "OpenBody", "unfinished", ""),
        ("XGetGameRegion", "82800000", "16", "library", "", "", "", ""),
        ("fn_82000000", "82000000", "16", "jump stub", "", "", "Jumps to fn_821D0770", ""),
    ]


def build_zip(
    path: Path,
    function_rows=None,
    missing_rows=None,
    extra_members=None,
    duplicate_members=False,
) -> str:
    if function_rows is None:
        function_rows = default_function_rows()
    if missing_rows is None:
        missing_rows = [
            ("f1", "0x8221D8A0", "r3", "caller-dependent input"),
            ("f1", "0x8221D8C8", "r5", "unresolved stack value"),
        ]
    members = {
        "root/functions.tsv": tsv(FUNCTION_COLUMNS, function_rows),
        "root/names/function_names.tsv": tsv(
            SCHEMAS["names/function_names.tsv"],
            [
                ("8221D888", "BruceGetRagePoints", "caller match"),
                ("8221D888", "GetRagePointsAlias", "xref"),
                ("82999999", "OrphanName", "xref"),
            ],
        ),
        "root/missing_values.tsv": tsv(SCHEMAS["missing_values.tsv"], missing_rows),
        # Deliberately opaque source members: importer may validate presence only.
        "root/matched/821B0000.cpp": b"\xff\x00\xfeNOT_TEXT",
        "root/drafts/821D0000.cpp": b"\x00\xff\x80NOT_SOURCE_TEXT",
        "root/addresses.bin": b"EXECUTABLE_RVA_SENTINEL_MUST_NOT_BE_READ",
    }
    if extra_members:
        members.update(extra_members)
    with warnings.catch_warnings():
        warnings.simplefilter("ignore", UserWarning)
        with zipfile.ZipFile(path, "w", zipfile.ZIP_DEFLATED) as archive:
            for name, data in members.items():
                archive.writestr(name, data)
            if duplicate_members:
                archive.writestr("root/functions.tsv", members["root/functions.tsv"])
    return hashlib.sha256(path.read_bytes()).hexdigest()


class ImporterTests(unittest.TestCase):
    def test_real_schema_categories_and_game_owned_byte_denominator(self):
        with tempfile.TemporaryDirectory() as td:
            path = Path(td) / "fixture.zip"
            digest = build_zip(path)
            result = load_archive(path, digest)

        summary = result["summary"]
        self.assertEqual(result["format"], "hulk-gamma-decomp-metadata-v2")
        self.assertEqual(summary["function_rows"], 5)
        self.assertEqual(summary["game_functions"], 3)
        self.assertEqual(summary["matched_functions"], 1)
        self.assertEqual(summary["draft_functions"], 1)
        self.assertEqual(summary["open_without_draft_functions"], 1)
        self.assertEqual(summary["open_status_functions"], 2)
        self.assertEqual(summary["library_functions"], 1)
        self.assertEqual(summary["jump_stub_functions"], 1)
        self.assertEqual(summary["game_function_bytes"], 260)
        self.assertEqual(summary["total_function_bytes"], 292)
        self.assertEqual(summary["matched_function_bytes"], 100)
        self.assertEqual(summary["matched_code_size_percent"], 38.4615)
        self.assertEqual(summary["function_name_addresses_without_function_row"], 1)
        self.assertEqual(summary["missing_value_rows"], 2)
        self.assertEqual(summary["functions_with_register_warnings"], 1)

        by_id = {row["function"]: row for row in result["functions"]}
        self.assertEqual(by_id["f1"]["category"], "matched")
        self.assertEqual(by_id["f2"]["category"], "draft")
        self.assertEqual(by_id["f2"]["draft_similarity_value"], 92.0)
        self.assertEqual(by_id["f3"]["category"], "open")
        self.assertEqual(by_id["fn_82000000"]["category"], "jump_stub")
        self.assertEqual(by_id["fn_82000000"]["jump_target"], "0x821D0770")
        self.assertEqual(
            by_id["f1"]["names"],
            ["GetRagePoints", "BruceGetRagePoints", "GetRagePointsAlias"],
        )
        self.assertEqual(len(by_id["f1"]["missing_values"]), 2)
        self.assertFalse(result["source"]["same_default_xex_file_hash"])
        self.assertNotEqual(GAMMA_SOURCE_XEX_SHA256, PINNED_NATIVEPC_XEX_SHA256)
        self.assertIn("source bodies were verified for existence only", result["address_warning"])

    def test_parent_emitted_and_one_hundred_percent_draft_are_valid(self):
        rows = [
            ("p", "82100000", "12", "matched (emitted by its parent)", "", "", "", ""),
            ("d", "82100020", "20", "open", "drafts/82100000.cpp", "", "", "100.0"),
        ]
        with tempfile.TemporaryDirectory() as td:
            path = Path(td) / "fixture.zip"
            digest = build_zip(
                path,
                function_rows=rows,
                extra_members={"root/drafts/82100000.cpp": b"opaque"},
            )
            result = load_archive(path, digest)
        self.assertEqual(result["summary"]["matched_functions"], 1)
        self.assertEqual(result["summary"]["matched_standalone_functions"], 0)
        self.assertEqual(result["summary"]["matched_parent_emitted_functions"], 1)
        self.assertEqual(result["summary"]["draft_functions"], 1)
        self.assertEqual(result["functions"][1]["draft_similarity_value"], 100.0)

    def _assert_bad_rows(self, rows, message):
        with tempfile.TemporaryDirectory() as td:
            path = Path(td) / "bad.zip"
            digest = build_zip(path, function_rows=rows)
            with self.assertRaisesRegex(ImportError, message):
                load_archive(path, digest)

    def test_rejects_legacy_status_missing_member_and_unsafe_paths(self):
        cases = [
            ([("x", "82210000", "10", "draft", "drafts/a.cpp", "", "", "90")], "Unsupported status"),
            ([("x", "82210000", "10", "matched", "matched/absent.cpp", "", "", "")], "member absent"),
            ([("x", "82210000", "10", "matched", "matched/../a.cpp", "", "", "")], "Unsafe function source path"),
            ([("x", "82210000", "10", "open", "drafts\\\\a.cpp", "", "", "90")], "Unsafe function source path"),
            ([("x", "82210000", "10", "open", "drafts/a.cpp", "", "", "")], "Draft row needs"),
            ([("x", "82210000", "10", "open", "", "", "", "90")], "similarity without draft file"),
            ([("x", "82210000", "10", "open", "drafts/a.cpp", "", "", "nan")], "outside 0..100"),
            ([("x", "82210000", "10", "matched", "", "", "", "")], "inconsistent file"),
            ([("p", "82210000", "10", "matched (emitted by its parent)", "matched/a.cpp", "", "", "")], "Parent-emitted"),
            ([("l", "82210000", "10", "library", "library/a.cpp", "", "", "")], "must not carry"),
        ]
        for rows, message in cases:
            with self.subTest(message=message):
                self._assert_bad_rows(rows, message)

    def test_rejects_duplicate_ids_addresses_zero_sizes_overlaps(self):
        base = default_function_rows()
        duplicate_address = [list(row) for row in base[:2]]
        duplicate_address[1][1] = duplicate_address[0][1]
        self._assert_bad_rows(duplicate_address, "Duplicate PPC address")

        duplicate_id = [list(row) for row in base[:2]]
        duplicate_id[1][0] = duplicate_id[0][0]
        self._assert_bad_rows(duplicate_id, "Duplicate function ID")

        zero_size = [list(base[0])]
        zero_size[0][2] = "0"
        self._assert_bad_rows(zero_size, "size out of bounds")

        overlaps = [
            ("a", "82210000", "20", "matched", "matched/821B0000.cpp", "", "", ""),
            ("b", "82210010", "20", "matched", "matched/821B0000.cpp", "", "", ""),
        ]
        self._assert_bad_rows(overlaps, "Overlapping function interval")

    def test_rejects_bad_addresses_in_rows_and_missing_callsites(self):
        bad_row = [("x", "not-an-address", "10", "matched", "matched/a.cpp", "", "", "")]
        self._assert_bad_rows(bad_row, "Invalid PPC address")
        with tempfile.TemporaryDirectory() as td:
            path = Path(td) / "bad-callsite.zip"
            digest = build_zip(path, missing_rows=[("f1", "not-hex", "r3", "bad")])
            with self.assertRaisesRegex(ImportError, "Invalid PPC address"):
                load_archive(path, digest)

    def test_rejects_wrong_hash_bad_schema_and_duplicate_members(self):
        with tempfile.TemporaryDirectory() as td:
            path = Path(td) / "fixture.zip"
            digest = build_zip(path)
            with self.assertRaisesRegex(ImportError, "SHA-256 mismatch"):
                load_archive(path, "0" * 64)

            duplicate = Path(td) / "duplicate.zip"
            duplicate_digest = build_zip(duplicate, duplicate_members=True)
            with self.assertRaisesRegex(ImportError, "Duplicate ZIP member"):
                load_archive(duplicate, duplicate_digest)

            malformed = Path(td) / "schema.zip"
            with zipfile.ZipFile(malformed, "w") as archive:
                archive.writestr("functions.tsv", tsv(("function",), []))
                archive.writestr("names/function_names.tsv", tsv(SCHEMAS["names/function_names.tsv"], []))
                archive.writestr("missing_values.tsv", tsv(SCHEMAS["missing_values.tsv"], []))
            malformed_digest = hashlib.sha256(malformed.read_bytes()).hexdigest()
            with self.assertRaisesRegex(ImportError, "Missing headers"):
                load_archive(malformed, malformed_digest)


if __name__ == "__main__":
    unittest.main(verbosity=2)
