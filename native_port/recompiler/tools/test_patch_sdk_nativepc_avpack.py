import sys
import unittest
from pathlib import Path
from patch_sdk_nativepc_avpack import (
    AVPACK_VALUES_ACCEPTED_BY_USA_STARTUP,
    HDMI_AVPACK,
    NEW,
    OLD,
    SIGNATURE,
    patch_sdk,
    patch_source,
)

FIXTURE = """#include "xam/xam.h"
namespace xam {
XAM_EXPORT(0x3CD, XGetLanguage) { return app::BootLanguage(); }
XAM_EXPORT(0x3CC, XGetGameRegion) { return 0xFF; }  // North America
XAM_EXPORT(0x3CB, XGetAVPack) { return 1; }  // component, high definition
}
"""

class NativePcAvPackPatchTests(unittest.TestCase):
    def test_fixture_has_one_pinned_xam_export(self):
        self.assertEqual(FIXTURE.count(OLD), 1)
        self.assertEqual(FIXTURE.count(SIGNATURE), 1)

    def test_hdmi_is_in_the_original_us_title_accepted_set(self):
        self.assertEqual(AVPACK_VALUES_ACCEPTED_BY_USA_STARTUP, (3, 6, 8, 4))
        self.assertEqual(HDMI_AVPACK, 8)
        self.assertIn(HDMI_AVPACK, AVPACK_VALUES_ACCEPTED_BY_USA_STARTUP)

    def test_maps_to_supported_digital_desktop_value(self):
        updated = patch_source(FIXTURE)
        self.assertIn("XAM_EXPORT(0x3CB, XGetAVPack) { return 8; }", updated)
        self.assertNotIn(OLD, updated)
        self.assertEqual(updated.count(SIGNATURE), 1)

    def test_rejects_drift_and_partial_or_duplicate_patch(self):
        with self.assertRaises(ValueError):
            patch_source(FIXTURE.replace("return 1;", "return 0;"))
        with self.assertRaises(ValueError):
            patch_source(FIXTURE + NEW + "\n")
        partial = FIXTURE.replace(OLD, SIGNATURE + " { return 8; }")
        with self.assertRaises(ValueError):
            patch_source(partial)

    def test_crlf_normalization_and_idempotence(self):
        once = patch_source(FIXTURE.replace("\n", "\r\n"))
        self.assertNotIn("\r", once)
        self.assertEqual(patch_source(once), once)

    def test_pinned_sdk_patch_is_idempotent(self):
        roots = [Path(arg) for arg in sys.argv[1:] if Path(arg).is_dir()]
        if not roots:
            self.skipTest("SDK root not supplied")
        root = roots[0]
        path = root / "runtime/xam/xam.cpp"
        patch_sdk(root)
        first = path.read_text(encoding="utf-8")
        patch_sdk(root)
        self.assertEqual(path.read_text(encoding="utf-8"), first)
        self.assertEqual(first.count(SIGNATURE), 1)
        self.assertEqual(first.count(NEW), 1)

if __name__ == "__main__":
    unittest.main(argv=[sys.argv[0]])
