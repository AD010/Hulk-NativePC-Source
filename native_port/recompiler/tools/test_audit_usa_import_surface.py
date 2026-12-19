#!/usr/bin/env python3
import tempfile
import unittest
from pathlib import Path

from audit_usa_import_surface import audit_import_surface, parse_imports

MAPPING = r"""
#include "ppc_recomp_shared.h"
const PPCImport PPCImports[] = {
    {"xboxkrnl.exe", 16},
    {"xam.xex", 0x1F6},
    {"xboxkrnl.exe", 16},
    {"xboxkrnl.exe", 17},
    {"xbdm.xex", 5},
    {"unknown.xex", 0x99},
    {nullptr, 0},
};
"""

class UsaImportSurfaceTests(unittest.TestCase):
    def test_parse_mapping_preserves_duplicate_import_slots_and_sentinel(self):
        rows = parse_imports(MAPPING)
        self.assertEqual(len(rows), 6)
        self.assertEqual(rows[0], {"library": "xboxkrnl.exe", "ordinal": 16})
        self.assertEqual(rows[1], {"library": "xam.xex", "ordinal": 0x1F6})
        self.assertEqual(rows[2], {"library": "xboxkrnl.exe", "ordinal": 16})
        self.assertEqual(rows[-1], {"library": "unknown.xex", "ordinal": 0x99})

    def test_reports_missing_library_ordinal_pairs_and_duplicate_registrations(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            runtime = root / "runtime"
            (runtime / "kernel").mkdir(parents=True)
            (runtime / "xam").mkdir(parents=True)
            (runtime / "kernel" / "exports.cpp").write_text(
                '// KERNEL_EXPORT(0x17, CommentOnly) { }\n'
                'KERNEL_EXPORT(0x10, KeExample) { return 0; }\n'
                'XBDM_EXPORT(5, DmExample) { return 0; }\n'
                'KERNEL_EXPORT(0x10, KeDuplicate) { return 0; }\n',
                encoding="utf-8")
            (runtime / "xam" / "xam.cpp").write_text(
                'XAM_EXPORT(0x1F6, XMsgExample) { return 0; }\n',
                encoding="utf-8")
            mapping = root / "ppc_func_mapping.cpp"
            mapping.write_text(MAPPING, encoding="utf-8")
            result = audit_import_surface(root, mapping)
            self.assertEqual(result["imports_total"], 6)
            self.assertEqual(result["imports_with_source_export"], 4)
            self.assertEqual(result["imports_without_source_export"], 2)
            self.assertEqual(result["duplicate_export_keys"], 1)
            self.assertEqual(
                [(x["library"], x["ordinal"]) for x in result["missing"]],
                [("xboxkrnl.exe", 17), ("unknown.xex", 0x99)],
            )

    def test_missing_or_malformed_mapping_is_rejected(self):
        with self.assertRaises(ValueError):
            parse_imports("const PPCImport PPCImports[] = {};\n")
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            with self.assertRaises(ValueError):
                audit_import_surface(root, root / "missing.cpp")

if __name__ == "__main__":
    unittest.main()
