import unittest
from hulk_release_inventory import runtime_files, check_inventory, LEGACY_GPU, BASE_FILES


class InventoryTests(unittest.TestCase):
    def test_explicit_runtime_modes(self):
        ordinary = runtime_files()
        embedded = runtime_files(True)
        self.assertEqual(ordinary, set(BASE_FILES))
        self.assertEqual(embedded, ordinary)
        self.assertEqual(check_inventory(ordinary, ordinary), ordinary)
        self.assertEqual(check_inventory(embedded, embedded), embedded)
        with self.assertRaisesRegex(ValueError, LEGACY_GPU):
            check_inventory(ordinary | {LEGACY_GPU}, ordinary)
        with self.assertRaisesRegex(ValueError, 'rexruntime.dll'):
            check_inventory(ordinary | {'rexruntime.dll'}, ordinary)

    def test_no_wildcard_runtime_dlls(self):
        for embedded in (False, True):
            required = runtime_files(embedded)
            for name in ('stale.dll', 'rexgpu-xenosd.dll', 'rexgpu-xenosrd.dll'):
                with self.assertRaises(ValueError):
                    check_inventory(required | {name}, required)
            with self.assertRaises(ValueError):
                check_inventory(list(required) + ['INCREDIBLE_HULK.EXE'], required)
            for name in required:
                with self.assertRaises(ValueError):
                    check_inventory(required - {name}, required)

    def test_private_bank_inventory(self):
        for embedded in (False, True):
            required = runtime_files(embedded) | {'eor_offline/bank.bin', 'build_manifest.json'}
            self.assertEqual(check_inventory(required, required), required)
            self.assertEqual(check_inventory(required | {'reviewed.dll'}, required, {'reviewed.dll'}), required | {'reviewed.dll'})
            with self.assertRaises(ValueError):
                check_inventory(required - {'eor_offline/bank.bin'}, required)


if __name__ == '__main__':
    unittest.main()
