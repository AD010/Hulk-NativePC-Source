import sys
import unittest
from pathlib import Path

from patch_sdk_hulk_privilege import MARKER, NEW, OLD, SIGNATURE, patch_sdk, patch_source


FIXTURE = """uint32_t XexHeaderField(uint32_t key) { return HeaderField(g_xex_header, key); }

""" + OLD + "\n"


class HulkXexPrivilegePatchTests(unittest.TestCase):
    def test_privilege_is_a_bit_position_in_loaded_xex_system_flags(self):
        out = patch_source(FIXTURE)
        self.assertIn("constexpr uint32_t kXexHeaderSystemFlags = 0x00030000u;", out)
        self.assertIn("XexHeaderField(kXexHeaderSystemFlags)", out)
        self.assertIn("const uint32_t granted = privilege < 32u ? ((system_flags >> privilege) & 1u) : 0u;", out)
        self.assertIn("return granted;", out)
        self.assertIn("system_flags=%08X", out)

    def test_handles_pal50_privilege_without_forcing_it_on_or_off(self):
        out = patch_source(FIXTURE)
        self.assertIn("privilege = a[0]", out)
        self.assertIn("system_flags >> privilege", out)
        self.assertIn("XexCheckExecutablePrivilege %u -> %u", out)
        self.assertNotIn("return 0;", out)

    def test_idempotent_and_rejects_drift_or_partial_patch(self):
        out = patch_source(FIXTURE.replace("\n", "\r\n"))
        self.assertNotIn("\r", out)
        self.assertEqual(patch_source(out), out)
        partial = FIXTURE.replace(OLD, OLD + "\n" + MARKER)
        with self.assertRaises(ValueError):
            patch_source(partial)
        changed = FIXTURE.replace("return 0;", "return 1;")
        with self.assertRaises(ValueError):
            patch_source(changed)

    def test_pinned_sdk_patch_is_idempotent(self):
        roots = [Path(arg) for arg in sys.argv[1:] if Path(arg).is_dir()]
        if not roots:
            self.skipTest("SDK root not supplied")
        root = roots[0]
        path = root / "runtime/kernel/xboxkrnl.cpp"
        patch_sdk(root)
        once = path.read_text(encoding="utf-8")
        patch_sdk(root)
        self.assertEqual(path.read_text(encoding="utf-8"), once)
        self.assertIn(NEW, once)


if __name__ == "__main__":
    unittest.main(argv=[sys.argv[0]])
