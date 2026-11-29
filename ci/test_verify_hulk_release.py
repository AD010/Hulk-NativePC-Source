#!/usr/bin/env python3
"""Synthetic Windows ZIP regression; no game code or copyrighted assets."""
import tempfile
import unittest
import zipfile
from pathlib import Path
from verify_hulk_release import CORE, verify

CONFIG = """hulk_eor_exclusive_vulkan = true
hulk_eor_vulkan_replay = true
hulk_eor_xdk_capture = true
window_width = 0
window_height = 0
hulk_world_anisotropy = 16
"""

class NativeReleaseTests(unittest.TestCase):
    def check(self, config=CONFIG, extra=None, valid=True):
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "release.zip"
            with zipfile.ZipFile(path, "w") as archive:
                for name in sorted(CORE):
                    archive.writestr(name, config if name.endswith(".toml") else b"test")
                if extra:
                    archive.writestr(extra, b"test")
            if valid:
                self.assertEqual(set(verify(path)), CORE)
            else:
                with self.assertRaises(ValueError):
                    verify(path)

    def test_native_only(self):
        self.check()
        for key in ("video_mode_height", "resolution_scale", "native_x_renderer",
                    "native_x_renderer_resolution_scale", "anisotropic_override"):
            self.check(CONFIG + key + " = 1\n", valid=False)
        for dll in ("amd_fidelityfx_vk.dll", "nvngx_dlss.dll", "native_x_renderer.dll"):
            self.check(extra=dll, valid=False)
        self.check(CONFIG.replace("window_height = 0", "window_height = 720"), valid=False)
        self.check(CONFIG.replace("hulk_eor_vulkan_replay = true",
                                  "hulk_eor_vulkan_replay = false"), valid=False)

if __name__ == "__main__":
    unittest.main()
