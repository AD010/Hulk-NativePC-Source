from __future__ import annotations
import csv
import hashlib
import io
from pathlib import Path
import tempfile
import unittest
import zipfile

from import_gamma_decomp_archive import ImportError, SCHEMAS, load_archive

def tsv(headers, rows):
    stream = io.StringIO(newline="")
    writer = csv.writer(stream, delimiter="\t", lineterminator="\n", quoting=csv.QUOTE_NONE)
    writer.writerow(headers)
    writer.writerows(rows)
    return stream.getvalue().encode()

def archive(path: Path, bad_address: bool = False) -> str:
    rows = {
        "root/functions.tsv": tsv(SCHEMAS["functions.tsv"], [
            ("f1", "8221D888", "100", "matched", "score.c", "GetRagePoints", "score", ""),
            ("f2", "821D0770", "120", "draft", "anim.c", "EarlyAnimComplete", "callback", "92"),
        ]),
        "root/names/function_names.tsv": tsv(SCHEMAS["names/function_names.tsv"], [
            ("8221D888", "BruceGetRagePoints", "caller match"),
            ("8221D888", "GetRagePointsAlias", "xref"),
        ]),
        "root/missing_values.tsv": tsv(SCHEMAS["missing_values.tsv"], [
            ("f1", "0x8221D8A0", "r3", "caller-dependent input"),
            ("f1", "0x8221D8C8", "r5", "unresolved stack value"),
        ]),
    }
    if bad_address:
        rows["root/functions.tsv"] = tsv(SCHEMAS["functions.tsv"], [
            ("f1", "not-an-address", "100", "matched", "score.c", "GetRagePoints", "score", ""),
        ])
    with zipfile.ZipFile(path, "w", zipfile.ZIP_DEFLATED) as zf:
        for name, content in rows.items():
            zf.writestr(name, content)
    return hashlib.sha256(path.read_bytes()).hexdigest()

class ImporterTests(unittest.TestCase):
    def test_merges_function_names_evidence_and_register_notes(self):
        with tempfile.TemporaryDirectory() as td:
            path = Path(td) / "fixture.zip"
            digest = archive(path)
            result = load_archive(path, digest)
        self.assertEqual(result["summary"]["matched_functions"], 1)
        self.assertEqual(result["summary"]["draft_functions"], 1)
        self.assertEqual(result["summary"]["matched_code_size_percent"], 45.4545)
        self.assertEqual(result["summary"]["missing_value_rows"], 2)
        first = result["functions"][0]
        self.assertEqual(first["ppc_address"], "0x8221D888")
        self.assertEqual(first["names"], ["GetRagePoints", "BruceGetRagePoints", "GetRagePointsAlias"])
        self.assertEqual(len(first["missing_values"]), 2)
        self.assertIn("not imported", result["address_warning"])

    def test_rejects_wrong_sha256_before_reading_tables(self):
        with tempfile.TemporaryDirectory() as td:
            path = Path(td) / "fixture.zip"
            archive(path)
            with self.assertRaisesRegex(ImportError, "SHA-256 mismatch"):
                load_archive(path, "0" * 64)

    def test_rejects_missing_required_columns(self):
        with tempfile.TemporaryDirectory() as td:
            path = Path(td) / "fixture.zip"
            with zipfile.ZipFile(path, "w") as zf:
                zf.writestr("functions.tsv", tsv(("function",), [("f1",)]))
                zf.writestr("names/function_names.tsv", tsv(SCHEMAS["names/function_names.tsv"], []))
                zf.writestr("missing_values.tsv", tsv(SCHEMAS["missing_values.tsv"], []))
            digest = hashlib.sha256(path.read_bytes()).hexdigest()
            with self.assertRaisesRegex(ImportError, "Missing headers"):
                load_archive(path, digest)

    def test_rejects_duplicate_zip_members(self):
        with tempfile.TemporaryDirectory() as td:
            path = Path(td) / "fixture.zip"
            with zipfile.ZipFile(path, "w") as zf:
                zf.writestr("functions.tsv", tsv(SCHEMAS["functions.tsv"], []))
                zf.writestr("functions.tsv", tsv(SCHEMAS["functions.tsv"], []))
                zf.writestr("names/function_names.tsv", tsv(SCHEMAS["names/function_names.tsv"], []))
                zf.writestr("missing_values.tsv", tsv(SCHEMAS["missing_values.tsv"], []))
            digest = hashlib.sha256(path.read_bytes()).hexdigest()
            with self.assertRaisesRegex(ImportError, "Duplicate ZIP member"):
                load_archive(path, digest)

    def test_rejects_bad_ppc_address(self):
        with tempfile.TemporaryDirectory() as td:
            path = Path(td) / "fixture.zip"
            digest = archive(path, bad_address=True)
            with self.assertRaisesRegex(ImportError, "Invalid PPC address"):
                load_archive(path, digest)

if __name__ == "__main__":
    unittest.main(verbosity=2)
