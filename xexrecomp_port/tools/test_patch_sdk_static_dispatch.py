import tempfile
import unittest
from pathlib import Path

from patch_sdk_static_dispatch import patch_dispatch, patch_header, patch_sdk


HEADER = """#pragma once
#include <filesystem>
namespace dispatch {
#ifdef _WIN32
bool Load(const std::filesystem::path& dll);  // the game code DLL
#endif
void Init();
}
"""

DISPATCH = """#include "cpu/dispatch.h"
namespace dispatch {
#ifdef _WIN32
bool Load(const std::filesystem::path& dll) {
    g_mappings = nullptr;
    g_import_list = nullptr;
    auto* lo = nullptr;
    auto* hi = nullptr;
    auto* entry = nullptr;
    g_bodies = nullptr;
    g_exact = nullptr;
    g_symbols = nullptr;
    if (!g_mappings || !g_import_list || !lo || !hi || !entry || !g_bodies || !g_exact || !g_symbols) return false;
#ifdef IMAGE_LAYOUT_KEYS
    if (!TakeLayout(reinterpret_cast<const uint32_t*>(GetProcAddress(m, "PPCLayout")))) return false;
#endif
    g_lo = *lo;
    g_hi = *hi;
    g_entry = *entry;
    return true;
}
#endif

uint32_t EntryPoint();
}
"""


class StaticDispatchPatchTests(unittest.TestCase):
    def test_declarations_and_windows_builtin_binding(self):
        header = patch_header(HEADER)
        source = patch_dispatch(DISPATCH)
        self.assertIn("bool LoadBuiltin();", header)
        self.assertIn("generated PPC code linked into this runtime module", header)
        self.assertIn("bool Load(const std::filesystem::path& dll)", header)
        self.assertIn("g_mappings = PPCFuncMappings;", source)
        self.assertIn("g_import_list = PPCImports;", source)
        self.assertIn("g_bodies = PPCBodies;", source)
        self.assertIn("g_exact = PPCExactCallees;", source)
        self.assertIn("g_symbols = PPCSymbols;", source)
        self.assertIn("const uint32_t* lo = &PPCCodeBase;", source)
        self.assertIn("const uint32_t* hi = &PPCCodeEnd;", source)
        self.assertIn("const uint32_t* entry = &PPCEntryPoint;", source)
        self.assertIn("if (!TakeLayout(PPCLayout)) return false;", source)
        self.assertIn("g_entry = *entry;", source)
        self.assertIn("*entry < *lo || *entry >= *hi", source)
        self.assertIn("!g_mappings[0].host", source)
        self.assertIn("bool Load(const std::filesystem::path& dll)", source)

    def test_patch_is_idempotent(self):
        h = patch_header(HEADER)
        c = patch_dispatch(DISPATCH)
        self.assertEqual(patch_header(h), h)
        self.assertEqual(patch_dispatch(c), c)

    def test_rejects_unrecognised_upstream_anchors(self):
        with self.assertRaises(ValueError):
            patch_header("namespace dispatch { void Init(); }\n")
        with self.assertRaises(ValueError):
            patch_dispatch("namespace dispatch { void Init(); }\n")

    def test_patch_sdk_updates_only_the_two_dispatch_files(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            cpu = root / "runtime" / "cpu"
            cpu.mkdir(parents=True)
            (cpu / "dispatch.h").write_text(HEADER, encoding="utf-8")
            (cpu / "dispatch.cpp").write_text(DISPATCH, encoding="utf-8")
            patch_sdk(root)
            h = (cpu / "dispatch.h").read_text(encoding="utf-8")
            c = (cpu / "dispatch.cpp").read_text(encoding="utf-8")
            self.assertIn("bool LoadBuiltin();", h)
            self.assertIn("g_mappings = PPCFuncMappings;", c)
            patch_sdk(root)
            self.assertEqual((cpu / "dispatch.h").read_text(encoding="utf-8"), h)
            self.assertEqual((cpu / "dispatch.cpp").read_text(encoding="utf-8"), c)


if __name__ == "__main__":
    unittest.main()
