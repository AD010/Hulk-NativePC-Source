#!/usr/bin/env python3
"""Regression tests for non-null fail-fast thunks in unresolved function import-variable slots."""
from __future__ import annotations

import sys
import unittest
from pathlib import Path

SDK_ROOT = Path(sys.argv[1]) if len(sys.argv) > 1 and not sys.argv[1].startswith("-") else None

from patch_sdk_missing_variable_thunks import (
    BIND_END,
    EXPORT_ADDRESS_NEW,
    EXPORT_ADDRESS_OLD,
    MARKER,
    patch_sdk,
    patch_source,
)

FIXTURE = """namespace {
const PPCImport* g_import_list = nullptr;
std::vector<PPCFunc*> g_imports;
void BindImports() {
    size_t missing = 0;
    LOGR("imports: %zu bound, %zu missing", g_imports.size() - missing, missing);
}
}
namespace kernel {
uint32_t ExportAddress(Library lib, uint32_t ordinal) {
    const Export* e = FindEntry(lib, ordinal);
    if (!e) return 0;
    if (e->data) return e->data;
    return e->fn ? dispatch::HostThunk(e->fn) : 0;
}
}
"""


class MissingVariableThunkTests(unittest.TestCase):
    def test_preserves_real_data_and_function_exports(self):
        out = patch_source(FIXTURE)
        self.assertIn("if (e->data) return e->data;", out)
        self.assertIn("if (e->fn) return dispatch::HostThunk(e->fn);", out)
        self.assertIn("return dispatch::HostThunk(missing);", out)
        self.assertIn("if (!g_import_list) return nullptr;", out)

    def test_matches_both_library_and_ordinal(self):
        out = patch_source(FIXTURE)
        self.assertIn("im.ordinal != ordinal || kernel::LibraryFromName(im.library) != lib", out)
        self.assertIn("!kernel::FindExport(lib, ordinal)", out)
        self.assertIn("i < g_imports.size()", out)

    def test_patch_is_idempotent_and_crlf_safe(self):
        out = patch_source(FIXTURE.replace("\n", "\r\n"))
        self.assertNotIn("\r", out)
        self.assertEqual(patch_source(out), out)
        self.assertEqual(out.count(MARKER), 1)
        self.assertEqual(out.count("uses its fail-fast indirect-call thunk"), 1)

    def test_partial_or_modified_source_fails_closed(self):
        with self.assertRaises(ValueError):
            patch_source(FIXTURE + "\n" + MARKER + " {}\n")
        with self.assertRaises(ValueError):
            patch_source(FIXTURE.replace(EXPORT_ADDRESS_OLD, EXPORT_ADDRESS_OLD.replace("return 0;", "return 1;")))

    def test_pinned_sdk_integration(self):
        if SDK_ROOT is None:
            self.skipTest("SDK root not supplied")
        root = SDK_ROOT
        patch_sdk(root)
        patch_sdk(root)
        source = (root / "runtime/cpu/dispatch.cpp").read_text(encoding="utf-8")
        self.assertEqual(source.count(MARKER), 1)
        self.assertEqual(source.count("uses its fail-fast indirect-call thunk"), 1)


if __name__ == "__main__":
    unittest.main(argv=[sys.argv[0]])
