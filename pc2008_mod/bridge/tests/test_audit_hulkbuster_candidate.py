import struct
import sys
import tempfile
import unittest
from pathlib import Path

TOOLS = Path(__file__).resolve().parents[1] / "tools"
sys.path.insert(0, str(TOOLS))

from audit_hulkbuster_candidate import (
    AuditError, MODEL_EXPECTATION, audit_level_candidates, audit_model_candidate,
    audit_qd_candidate, parse_qd_bank, sha256,
)


def make_bank(rows):
    body = bytearray(b"HQDDEL1\0" + struct.pack("<II", 1, len(rows)))
    for qd, payload in rows:
        body += struct.pack("<II", qd, len(payload)) + payload
    return bytes(body)


class QdBankParserTests(unittest.TestCase):
    def setUp(self):
        self.rows = [(1, bytes(336)), (2, bytes([2]) * 336),
                     (3, bytes([3]) * 336), (4, bytes([4]) * 336)]
        self.bank = make_bank(self.rows)

    def test_valid_bank_roundtrips_records(self):
        self.assertEqual(parse_qd_bank(self.bank), dict(self.rows))

    def test_rejects_wrong_magic(self):
        with self.assertRaisesRegex(AuditError, "magic"):
            parse_qd_bank(b"BADMAGIC" + self.bank[8:])

    def test_rejects_truncated_header(self):
        with self.assertRaisesRegex(AuditError, "header"):
            parse_qd_bank(self.bank[:12])

    def test_rejects_duplicate_or_unsorted_ids(self):
        with self.assertRaisesRegex(AuditError, "duplicate or unsorted"):
            parse_qd_bank(make_bank([(2, bytes(336)), (2, bytes(336)),
                                     (3, bytes(336)), (4, bytes(336))]))

    def test_rejects_truncated_record(self):
        with self.assertRaisesRegex(AuditError, "truncated QD payload"):
            parse_qd_bank(self.bank[:-1])

    def test_rejects_trailing_bytes(self):
        with self.assertRaisesRegex(AuditError, "trailing bytes"):
            parse_qd_bank(self.bank + b"x")

    def test_rejects_wrong_payload_size(self):
        with self.assertRaisesRegex(AuditError, "record size"):
            parse_qd_bank(make_bank([(1, bytes(335)), (2, bytes(336)),
                                     (3, bytes(336)), (4, bytes(336))]))


class QdCandidateAuditTests(unittest.TestCase):
    def setUp(self):
        self.expectations = {}
        self.remaps = {}
        rows = []
        report_rows = []
        for qd, model, skeleton, animation in (
            (1, 0x77546F51, 0x9916F278, 0xE0B4E568),
            (2, 0x77546F51, 0x9916F278, 0x0EBA8444),
            (3, 0x77546F51, 0x9916F278, 0xCF0B82EB),
            (4, 0x77546F51, 0x9916F278, 0x97B3D5FE),
        ):
            payload = bytearray(336)
            struct.pack_into("<I", payload, 116, skeleton)
            struct.pack_into("<I", payload, 136, animation)
            struct.pack_into("<I", payload, 188, model)
            payload = bytes(payload)
            digest = sha256(payload)
            self.expectations[qd] = {"sha256": digest, "model": model,
                                     "skeleton": skeleton, "animation": animation}
            self.remaps[qd] = [[188, "0dca625c", f"{model:08x}"],
                               [116, "7527206c", f"{skeleton:08x}"],
                               [136, f"{animation:08x}", f"{animation:08x}"]]
            if qd == 3:
                self.remaps[qd][2][1] = "f8d249fa"
            rows.append((qd, payload))
            report_rows.append({"qd": f"{qd:08x}", "sha256": digest,
                                "bytes": len(payload), "remaps": self.remaps[qd]})
        self.bank = make_bank(rows)
        self.report = {"bank_sha256": sha256(self.bank),
                       "model_sha256": MODEL_EXPECTATION["native_sha256"],
                       "records": report_rows, "skeleton_bones": 123,
                       "rig_verified": False, "latest_archive_integrated": False,
                       "runtime_verified": False}

    def test_valid_qd_candidate_passes_exact_typed_fields(self):
        result = audit_qd_candidate(self.bank, self.report,
                                   expected_qds=self.expectations,
                                   expected_remaps=self.remaps,
                                   expected_bank_sha256=None)
        self.assertEqual(len(result["records"]), 4)
        self.assertFalse(result["runtime_verified"])

    def test_rejects_field_that_does_not_match_reported_target(self):
        damaged = bytearray(self.bank)
        struct.pack_into("<I", damaged, 16 + 8 + 188, 0x11111111)
        bad_report = dict(self.report)
        bad_report["bank_sha256"] = sha256(bytes(damaged))
        with self.assertRaisesRegex(AuditError, "payload hash mismatch"):
            audit_qd_candidate(bytes(damaged), bad_report,
                               expected_qds=self.expectations,
                               expected_remaps=self.remaps,
                               expected_bank_sha256=None)

    def test_rejects_report_that_claims_runtime_success(self):
        bad = dict(self.report)
        bad["runtime_verified"] = True
        with self.assertRaisesRegex(AuditError, "must not claim runtime"):
            audit_qd_candidate(self.bank, bad, expected_qds=self.expectations,
                               expected_remaps=self.remaps,
                               expected_bank_sha256=None)

    def test_rejects_report_remap_offset_drift(self):
        bad = dict(self.report)
        bad["records"] = [dict(x) for x in self.report["records"]]
        bad["records"][0]["remaps"] = [[184, "0dca625c", "77546f51"]]
        with self.assertRaisesRegex(AuditError, "typed-field remap report"):
            audit_qd_candidate(self.bank, bad, expected_qds=self.expectations,
                               expected_remaps=self.remaps,
                               expected_bank_sha256=None)


class ModelCandidateAuditTests(unittest.TestCase):
    def test_model_candidate_checks_digest_and_explicit_nonpromotion(self):
        payload = b"model-test" + bytes(64)
        expected = {
            "source": "source", "alias": "alias", "source_sha256": "source-digest",
            "native_sha256": sha256(payload), "model_name": b"model-test",
            "counts": {"meshes": 1}, "retail_uv1_witnesses": {"meshes": 1},
            "palette_sizes": [2], "required_textures": ["tex"],
            "required_qd_skeleton_alias": "skeleton",
        }
        report = {k: v for k, v in expected.items() if k != "model_name"}
        report.update({"legacy_projection_only": True, "rig_verified": False,
                       "latest_archive_integrated": False, "runtime_verified": False})
        result = audit_model_candidate(payload, report, expected=expected)
        self.assertEqual(result["model_sha256"], sha256(payload))
        report["rig_verified"] = True
        with self.assertRaisesRegex(AuditError, "rig verification"):
            audit_model_candidate(payload, report, expected=expected)


class LevelCandidateAuditTests(unittest.TestCase):
    def test_four_level_outputs_are_hash_pinned_and_not_promoted(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            ids = ("a", "b", "c", "d")
            expected = {}
            rows = []
            for level_id in ids:
                data = (level_id * 19).encode()
                (root / f"{level_id}.bin").write_bytes(data)
                digest = sha256(data)
                expected[level_id] = digest
                rows.append({"id": level_id, "output_sha256": digest})
            report = {"actual_levels": 4, "qd_copies": 7,
                      "inserted": {"Skeletons": 4, "Havoks": 5,
                                   "Models": 6, "Animations": 5},
                      "latest_archive_integrated": False, "popup_legacy_flag": True,
                      "runtime_verified": False, "levels": rows}
            result = audit_level_candidates(root, report, expected=expected)
            self.assertEqual(len(result["levels"]), 4)
            (root / "a.bin").write_bytes(b"tampered")
            with self.assertRaisesRegex(AuditError, "SHA-256 mismatch"):
                audit_level_candidates(root, report, expected=expected)


if __name__ == "__main__":
    unittest.main(verbosity=2)
