#!/usr/bin/env python3
"""Protect the original portable NativePC exe + game/ directory layout."""
from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[1]


class NativePcFolderLayoutTests(unittest.TestCase):
    def test_runtime_discovers_game_next_to_the_executable(self):
        locator = (ROOT / "native_port/src/assets_locator.cpp").read_text()
        self.assertIn('exe / "game"', locator)
        self.assertIn('exe.parent_path() / "game"', locator)
        self.assertIn("ContainsUsaIndex", locator)
        self.assertIn("kPinnedUsaIndexSha256", locator)
        self.assertIn("SelectUsaIndex", locator)
        self.assertNotIn("ContainsXex", locator)
        self.assertNotIn("default.xex", locator)

    def test_windows_stager_keeps_exe_at_root_and_game_as_data_folder(self):
        script = (ROOT / "native_port/BUILD_WINDOWS.ps1").read_text()
        self.assertIn("$DeliverGame = Join-Path $Deliver 'game'", script)
        self.assertIn("Get-ChildItem -LiteralPath $GameRoot -Force", script)
        self.assertIn("Copy-Item -LiteralPath $item.FullName -Destination $destination -Recurse -Force", script)
        self.assertIn("$StagedXex = Join-Path $DeliverGame 'default.xex'", script)
        self.assertIn("$StagedXexSha -ne $ExpectedUsaXex", script)
        self.assertIn("$ExpectedUsaIndexSha256", script)
        self.assertIn("$ForbiddenGameExtensions = @('.xex', '.xbe', '.iso', '.xiso')", script)
        self.assertIn("$RemainingXboxPayload.Count -ne 0", script)
        self.assertIn("$ExpectedDirectories = @('game')", script)
        self.assertIn("incredible_hulk.exe + game", script)
        self.assertNotIn("HulkXexNative.exe", script)


if __name__ == "__main__":
    unittest.main()
