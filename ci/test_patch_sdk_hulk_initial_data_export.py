#!/usr/bin/env python3
import unittest
from patch_sdk_hulk_initial_data_export import CHANGES, patch_text

class InitialDataExportPatchTest(unittest.TestCase):
    def test_exact_idempotent_patch(self):
        source = "\n".join(old for old, _ in CHANGES)
        patched = patch_text(source)
        self.assertEqual(patch_text(patched), patched)
        for _, new in CHANGES:
            self.assertIn(new, patched)
        self.assertIn('section.executable', patched)
        self.assertIn('cleared_import_slots', patched)
        self.assertIn('import_libraries()', patched)
        self.assertIn('{"native_loader_ready", false}', patched)
    def test_drift_and_partial_rejected(self):
        source = "\n".join(old for old, _ in CHANGES)
        with self.assertRaises(ValueError):
            patch_text(source + CHANGES[0][0])
        with self.assertRaises(ValueError):
            patch_text(source.replace(*CHANGES[0]))
        with self.assertRaises(ValueError):
            patch_text(source.replace(CHANGES[-1][0], "changed"))

if __name__ == "__main__":
    unittest.main()
