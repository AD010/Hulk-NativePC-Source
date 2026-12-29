from __future__ import annotations

import json
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

from crosswalk_gamma_decomp import FunctionIndex, crosswalk_records, load_repository_sets
from import_gamma_decomp_archive import load_archive
from test_import_gamma_decomp_archive import build_zip


def record(address, size, category, name=None, jump_target=None):
    status = {
        "matched": "matched",
        "draft": "open",
        "open": "open",
        "library": "library",
        "jump_stub": "jump stub",
        "matched_parent_emitted": "matched (emitted by its parent)",
    }[category]
    return {
        "function": name or f"fn_{address:08X}",
        "ppc_address": f"0x{address:08X}",
        "size_bytes": size,
        "status": status,
        "category": category,
        "names": [name] if name else [],
        "source_file": "",
        "draft_similarity_percent": "80" if category == "draft" else "",
        "jump_target": jump_target,
    }


class FunctionIndexTests(unittest.TestCase):
    def test_half_open_intervals_and_absent(self):
        index = FunctionIndex([
            record(0x1000, 16, "matched", "fA"),
            record(0x1010, 32, "draft", "fB"),
        ])
        self.assertEqual(index.locate(0x1000)["kind"], "exact")
        top = index.locate(0x1010)
        self.assertEqual(top["kind"], "exact")
        self.assertEqual(top["entry"]["function"], "fB")
        inside = index.locate(0x100C)
        self.assertEqual(inside["kind"], "interior")
        self.assertEqual(inside["offset_bytes"], 12)
        self.assertEqual(inside["enclosing"]["function"], "fA")
        self.assertEqual(index.locate(0x1030)["kind"], "absent")

    def test_rejects_overlapping_intervals(self):
        with self.assertRaisesRegex(ValueError, "Overlapping"):
            FunctionIndex([
                record(0x1000, 32, "matched"),
                record(0x1010, 16, "open"),
            ])

    def test_stub_chains_cycles_interiors_absent_and_hop_limit(self):
        index = FunctionIndex([
            record(0x1000, 16, "matched", "fA"),
            record(0x1040, 16, "jump_stub", jump_target="0x1050"),
            record(0x1050, 16, "jump_stub", jump_target="0x1000"),
            record(0x1060, 16, "jump_stub", jump_target="0x1070"),
            record(0x1070, 16, "jump_stub", jump_target="0x1060"),
            record(0x1080, 16, "jump_stub", jump_target="0x1008"),
            record(0x1090, 16, "jump_stub", jump_target="0x2000"),
            record(0x10A0, 16, "jump_stub"),
        ])
        chain = index.resolve_stub(0x1040)
        self.assertEqual(chain["outcome"], "terminal_function")
        self.assertEqual(chain["hops"], 2)
        self.assertEqual(chain["terminal"]["function"], "fA")
        self.assertEqual(index.resolve_stub(0x1060)["outcome"], "cycle")
        self.assertEqual(index.resolve_stub(0x1080)["outcome"], "interior_target")
        self.assertEqual(index.resolve_stub(0x1090)["outcome"], "absent_target")
        self.assertEqual(index.resolve_stub(0x10A0)["outcome"], "unresolved_stub_target")
        self.assertEqual(index.resolve_stub(0x1008)["outcome"], "initial_interior")
        self.assertEqual(index.resolve_stub(0x2000)["outcome"], "initial_absent")
        self.assertEqual(index.resolve_stub(0x1040, max_hops=1)["outcome"], "max_hops_exceeded")
        with self.assertRaises(ValueError):
            index.resolve_stub(0x1040, max_hops=-1)

    def test_crosswalk_counts_new_terminal_targets_without_mutation_policy(self):
        records = [
            record(0x1000, 16, "matched", "fA"),
            record(0x1020, 16, "open", "fOpen"),
            record(0x1040, 16, "jump_stub", jump_target="0x1000"),
            record(0x1050, 16, "jump_stub", jump_target="0x1020"),
        ]
        report = crosswalk_records(records, {
            "mixed": {"ExactGame": 0x1000, "ViaStubOpen": 0x1050, "Inside": 0x1004},
            "list_form": [0x1040],
        })
        summary = report["sets"]["mixed"]
        self.assertEqual(summary["address_count"], 3)
        self.assertEqual(summary["exact_category_counts"], {"jump_stub": 1, "matched": 1})
        self.assertEqual(summary["interior_enclosing_category_counts"], {"matched": 1})
        self.assertEqual(summary["unique_terminal_game_targets"], 2)
        self.assertEqual(summary["terminal_draft_or_open_targets"], 1)
        self.assertEqual(summary["new_terminal_game_targets"], 1)
        self.assertEqual(summary["labels_by_address"]["0x00001000"], ["ExactGame"])
        self.assertEqual(
            report["sets"]["list_form"]["resolution_outcome_counts"],
            {"terminal_function": 1},
        )
        self.assertFalse(report["policy"]["auto_edits_codegen_lists"])


class RepositoryAndCliTests(unittest.TestCase):
    def test_load_repository_sets_and_cli_refuses_overwrite(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td) / "repo"
            (root / "native_port/recompiler/config").mkdir(parents=True)
            (root / "native_port/src").mkdir(parents=True)
            (root / "native_port/recompiler/config/game.toml").write_text(
                '[symbols]\nDrawIndexedVerticesUP = 0x8288DE90\nHexString = "0x8288E318"\n',
                encoding="utf-8",
            )
            (root / "native_port/src/xex_guest_runtime_api.h").write_text(
                "#define HULK_XEX_D3DDEVICE_SWAP UINT32_C(0x82880778)\n"
                "#define IGNORED_OTHER 0x1234\n",
                encoding="utf-8",
            )
            (root / "native_port/missing_funcs.toml").write_text(
                '[functions]\n0x82000010 = {}\n0x82000020 = {}\n', encoding="utf-8"
            )
            (root / "native_port/indirect_funcs.toml").write_text(
                '[functions]\n0x82100000 = {}\n', encoding="utf-8"
            )
            sets = load_repository_sets(root)
            self.assertEqual(
                sets["game_toml_symbols"]["DrawIndexedVerticesUP"], 0x8288DE90
            )
            self.assertEqual(sets["game_toml_symbols"]["HexString"], 0x8288E318)
            self.assertEqual(
                sets["xex_bridge_constants"],
                {"HULK_XEX_D3DDEVICE_SWAP": 0x82880778},
            )
            self.assertEqual(len(sets["missing_funcs_toml"]), 2)
            self.assertEqual(len(sets["indirect_funcs_toml"]), 1)

            archive_path = root / "fixture.zip"
            digest = build_zip(archive_path)
            archive = load_archive(archive_path, digest)
            report = crosswalk_records(
                archive["functions"], sets,
                source={"archive_sha256": archive["source"]["archive_sha256"]},
            )
            self.assertEqual(
                report["source"]["archive_sha256"],
                archive["source"]["archive_sha256"],
            )

            real_root = Path(__file__).resolve().parents[1]
            output = root / "out.json"
            command = [
                sys.executable, str(real_root / "ci/crosswalk_gamma_decomp.py"),
                str(archive_path), "--root", str(root), "--expected-sha256", digest,
                "--json-out", str(output), "--address", "0x821D0770",
            ]
            run = subprocess.run(command, capture_output=True, text=True, check=False)
            self.assertEqual(run.returncode, 0, run.stderr)
            data = json.loads(output.read_text(encoding="utf-8"))
            self.assertIn("cli_extra_addresses", data["sets"])
            self.assertIn("0x821D0770", data["locations"])
            second = subprocess.run(command, capture_output=True, text=True, check=False)
            self.assertNotEqual(second.returncode, 0)
            self.assertIn("--replace", second.stderr)


if __name__ == "__main__":
    unittest.main(verbosity=2)
