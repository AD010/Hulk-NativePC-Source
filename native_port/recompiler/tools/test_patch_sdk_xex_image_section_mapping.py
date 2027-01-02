#!/usr/bin/env python3
from __future__ import annotations

import re
import sys
import tempfile
import unittest
from pathlib import Path

from patch_sdk_xex_image_section_mapping import (
    CPP_MARKER, HEADER_MARKER, IMPORT_OLD, IMPORT_NEW, READ_IMPORTS_OLD,
    READ_IMPORTS_NEW, UPSTREAM_CPP_BLOB, UPSTREAM_HEADER_BLOB,
    patch_import_struct, patch_read_imports, patch_header, patch_cpp,
    patch_sdk, verify_sdk,
)

class XexBasefileImportTests(unittest.TestCase):
    def test_import_struct_preserves_source_word_only(self):
        out = patch_import_struct(IMPORT_OLD)
        self.assertEqual(out, IMPORT_NEW)
        self.assertIn(HEADER_MARKER, out)
        self.assertNotIn("file_image", out)
        self.assertNotIn("raw_pointer", out)
        self.assertEqual(patch_import_struct(out), out)

    def test_read_imports_uses_base_relative_image_read_and_retains_word(self):
        out = patch_read_imports(READ_IMPORTS_OLD)
        self.assertEqual(out, READ_IMPORTS_NEW)
        self.assertIn("img.Read32(im.record, value)", out)
        self.assertIn("im.source_word = value;", out)
        self.assertIn(CPP_MARKER, out)
        # Check executable C++ tokens, not explanatory comments. The patch
        # documents why PE raw-pointer mapping is forbidden for XEX basefile
        # guest addresses, so scanning comments would reject the correct code.
        implementation = re.sub(r"//[^\r\n]*|/\*[\s\S]*?\*/", "", out)
        for forbidden in ("MapBasefileToLoadedImage", "ReadImportDescriptorWord",
                          "PointerToRawData", "file_image_layout"):
            self.assertNotIn(forbidden, implementation)
        self.assertEqual(patch_read_imports(out), out)

    def test_patch_rejects_modified_or_partially_patched_source(self):
        with self.assertRaisesRegex(ValueError, "anchor mismatch"):
            patch_read_imports(READ_IMPORTS_OLD.replace("img.Read32", "img.Read64"))
        partial = READ_IMPORTS_NEW.replace("im.source_word = value;", "")
        with self.assertRaisesRegex(ValueError, "partial or duplicate"):
            patch_read_imports(partial)

    def test_upstream_blob_pins_are_sha1_sized(self):
        self.assertEqual(len(UPSTREAM_CPP_BLOB), 40)
        self.assertEqual(len(UPSTREAM_HEADER_BLOB), 40)

    def test_verify_sdk_ignores_comments_but_rejects_executable_pe_remapping(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            sdk_xex = root / "runtime/xex"
            sdk_xex.mkdir(parents=True)
            cpp = READ_IMPORTS_NEW.replace(
                "uint32_t value = 0;",
                "uint32_t value = 0; // PointerToRawData is only forbidden in executable code",
            )
            header = IMPORT_NEW.replace(
                "HULK_IMPORT_DESCRIPTOR_SOURCE_WORD_V1",
                "HULK_IMPORT_DESCRIPTOR_SOURCE_WORD_V1 PointerToRawData is comment-only",
            )
            (sdk_xex / "xex.cpp").write_text(cpp, encoding="utf-8")
            (sdk_xex / "xex.h").write_text(header, encoding="utf-8")

            # CP401 uses basefile[guest_VA - LoadAddress]. A comment may explain
            # why PE PointerToRawData is not involved, but code must not use it.
            verify_sdk(root)

            executable_remap = READ_IMPORTS_NEW.replace(
                "uint32_t value = 0;",
                "uint32_t value = 0; const auto raw = PointerToRawData;",
            )
            (sdk_xex / "xex.cpp").write_text(executable_remap, encoding="utf-8")
            with self.assertRaisesRegex(ValueError, "incorrect PE layout remapping"):
                verify_sdk(root)

    def test_sdk_patch_is_idempotent_when_sdk_root_is_supplied(self):
        if len(sys.argv) < 2:
            self.skipTest("SDK root not supplied")
        root = Path(sys.argv[1])
        cpp = root / "runtime/xex/xex.cpp"
        hdr = root / "runtime/xex/xex.h"
        before_cpp = cpp.read_text(encoding="utf-8")
        before_header = hdr.read_text(encoding="utf-8")
        verify_sdk(root)
        patch_sdk(root)
        patch_sdk(root)
        self.assertEqual(cpp.read_text(encoding="utf-8"), before_cpp)
        self.assertEqual(hdr.read_text(encoding="utf-8"), before_header)
        verify_sdk(root)

if __name__ == "__main__":
    unittest.main(argv=[sys.argv[0]], verbosity=2)
