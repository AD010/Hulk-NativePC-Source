#!/usr/bin/env python3
"""Verify the pinned SDK VMX fallback patch and its SSE2 compatibility contract."""
from __future__ import annotations

import re
import sys
import unittest
from pathlib import Path

from patch_sdk_vm_intrinsics import BANNED, HEADER_RELATIVE, UPSTREAM_BLOB, patch_source

SDK_ROOT = Path(sys.argv.pop(1)) if len(sys.argv) > 1 else None
ROOT = Path(__file__).resolve().parents[3]


class PinnedSdkVmxIntrinsicTests(unittest.TestCase):
    def test_patch_is_bound_to_the_exact_sdk_revision(self):
        cmake = ROOT / "native_port" / "recompiler" / "CMakeLists.txt"
        source = cmake.read_text(encoding="utf-8")
        match = re.search(r"set\(HULK_XEX_SDK_REV ([0-9a-f]{40})\)", source)
        self.assertIsNotNone(match)
        self.assertEqual(match.group(1), "f1893f38e089cff4c3e60e44d6e0c8a8f0a0066e")
        self.assertEqual(UPSTREAM_BLOB, "324d01d5b9aefbff32dcd31982b55ab02cc06274")

    def test_patched_sdk_header_is_exact_and_idempotent(self):
        if SDK_ROOT is None:
            self.skipTest("CMake SDK root was not provided")
        path = SDK_ROOT / HEADER_RELATIVE
        self.assertTrue(path.is_file())
        source = path.read_text(encoding="utf-8")
        self.assertEqual(patch_source(source), source)
        self.assertEqual(patch_source(patch_source(source)), source)
        for token in BANNED:
            self.assertNotIn(token, source)
        self.assertIn("ppc_round_nearest_even", source)
        self.assertIn("ppc_vpkswus", source)
        self.assertIn("ppc_vpkuwus", source)
        self.assertIn("ppc_vmsum3fp", source)
        self.assertIn("ppc_vmsum4fp", source)
        self.assertIn("std::isnan(value)", source)
        self.assertIn("std::isinf(value)", source)
        self.assertIn("std::signbit(value)", source)
        self.assertNotIn("std::isfinite", source)
        self.assertNotIn("std::copysign", source)

    def test_freestanding_cmath_exposes_every_fallback_dependency(self):
        if SDK_ROOT is None:
            self.skipTest("CMake SDK root was not provided")
        cmath = (SDK_ROOT / "runtime" / "cpu" / "freestanding" / "cmath").read_text(encoding="utf-8")
        for name in ("floor", "ceil", "trunc", "fmod", "isnan", "isinf", "signbit"):
            self.assertRegex(cmath, rf"\\b{name}\\b")
        for name in ("isfinite", "copysign"):
            self.assertNotIn(name, cmath)


if __name__ == "__main__":
    unittest.main(argv=[sys.argv[0]], verbosity=2)
