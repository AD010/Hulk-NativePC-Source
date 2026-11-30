#!/usr/bin/env python3
"""Source-only Hulk save-root regression: no private saves/code required."""
import pathlib
import shutil
import subprocess
import sys
import tempfile
import unittest
from patch_sdk_hulk_native_save_root import (
    INCLUDE_ANCHOR, NS_ANCHOR, ROOT_OLD, HEADER_OLD,
    ROOT_NEW, HEADER_NEW, LIST_OLD, LIST_NEW, patch_cpp, SOURCE,
    RUNTIME_SOURCE, RUNTIME_INCLUDE, RUNTIME_OLD, RUNTIME_NEW, patch_runtime
)

SDK = pathlib.Path(sys.argv.pop(1)) if len(sys.argv)>1 and not sys.argv[1].startswith("-") else None

class TestHulkNativeSaveRoot(unittest.TestCase):
    def test_atomic_patch_against_real_sdk_or_fixture(self):
        cpp=(SDK/SOURCE).read_text(encoding="utf-8") if SDK else (
            INCLUDE_ANCHOR+NS_ANCHOR+ROOT_OLD+"\n"+HEADER_OLD+"\n"+LIST_OLD)
        installed,changed=patch_cpp(cpp)
        self.assertTrue(changed)
        self.assertEqual(patch_cpp(installed),(installed,False))
        self.assertIn('REXCVAR_DEFINE_BOOL(hulk_native_pc_saves, true',installed)
        self.assertIn("HULK/NATIVE-PC-SAVE-ROOT",installed)
        self.assertIn("HULK/NATIVE-PC-SAVE-HEADER",installed)
        self.assertIn(LIST_NEW, installed)
        self.assertIn("return native / \"Headers\" /",installed)
        self.assertLess(installed.index(ROOT_NEW),installed.index(HEADER_NEW))
        with self.assertRaises(ValueError):
            patch_cpp(INCLUDE_ANCHOR+NS_ANCHOR+ROOT_NEW+HEADER_OLD)
        with self.assertRaises(ValueError):
            patch_cpp("unknown upstream content manager")

    def test_runtime_session_gate(self):
        source=(SDK/RUNTIME_SOURCE).read_text(encoding="utf-8") if SDK else (
            RUNTIME_INCLUDE+"\n"+RUNTIME_OLD)
        installed,changed=patch_runtime(source)
        self.assertTrue(changed)
        self.assertEqual(patch_runtime(installed),(installed,False))
        self.assertIn(RUNTIME_NEW,installed)
        self.assertIn("if (!config.tool_mode && !hulk::native_save::PrepareWindowsRoot(true))", installed)
        app=(pathlib.Path(__file__).resolve().parents[1]/"native_port/src/incredible_hulk_app.h").read_text(encoding="utf-8")
        self.assertNotIn("MigrateLegacyProgressOnce(",app)
        self.assertNotIn('#include "native_pc_save_migration.h"',app)
        self.assertIn('SetFlagByName("hulk_native_pc_saves","true")',app)
        self.assertIn('return fail(X_STATUS_UNSUCCESSFUL, "native Windows saved-game root unavailable")',installed)
        with self.assertRaises(ValueError):
            patch_runtime(RUNTIME_OLD)

    def test_actual_cpp_path_and_title_gate(self):
        compiler=shutil.which("clang++") or shutil.which("g++")
        if not compiler:
            self.skipTest("No C++ compiler")
        root=pathlib.Path(__file__).resolve().parents[1]
        header=root/"native_port/src/native_windows_save_root.h"
        code=r'''
#include <cassert>
#include <filesystem>
#include <string>
#include "native_windows_save_root.h"
int main() {
  using namespace hulk::native_save;
  assert(IsMetadataDirectory("Headers", true));
  assert(IsMetadataDirectory("HEADERS", true));
  assert(IsMetadataDirectory("headers", true));
  assert(!IsMetadataDirectory("Headers", false));
  assert(!IsMetadataDirectory("HULK.SAV", true));
  assert(!IsMetadataDirectory("Headers2", true));
  assert(!IsMetadataDirectory("", true));
  const std::filesystem::path documents = std::filesystem::path("C:/Users/Test/OneDrive/Documents");
  const auto saved=RootUnderDocuments(documents,0x534507F1,1);
  assert(saved ==
    documents/"SEGA"/"The Incredible Hulk"/"NativePC"/"SavedGames");
  assert(saved.filename() == "SavedGames");
  assert(saved.string().find("B13EBABEBABEBABE")==std::string::npos);
  assert(RootUnderDocuments(documents,0x534507F2,1).empty());
  assert(RootUnderDocuments(documents,0x534507F1,2).empty());
  assert(RootUnderDocuments({},0x534507F1,1).empty());
#ifndef _WIN32
  assert(WindowsRoot(0x534507F1,1,true).empty());
#endif
  assert(WindowsRoot(0x534507F1,1,false).empty());
  const auto absolute=std::filesystem::temp_directory_path()/"Hulk-NativePC-Saves";
  SessionSaveRoot session;
  assert(!session.Configured());
  assert(!session.Configure(true,{}));
  assert(!session.Configure(true,"relative"));
  assert(!session.Configured());
  assert(session.Configure(true,absolute));
  assert(session.Enabled() && session.Configured());
  assert(session.Resolve(kHulkTitle,kSavedGame)==absolute);
  assert(session.Resolve(kHulkTitle+1,kSavedGame).empty());
  assert(session.Resolve(kHulkTitle,2).empty());
  assert(!session.Configure(false,{}));
  assert(session.Configure(true,absolute/"changed"));
  assert(session.Resolve(kHulkTitle,kSavedGame)==absolute);
  SessionSaveRoot compatibility;
  assert(compatibility.Configure(false,{}));
  assert(!compatibility.Configure(true,absolute));
  assert(compatibility.Resolve(kHulkTitle,kSavedGame).empty());
}
'''
        with tempfile.TemporaryDirectory() as temp:
            p=pathlib.Path(temp)
            source=p/"main.cpp";source.write_text(code,encoding="utf-8")
            out=p/"native_save_path_test"
            command=[compiler,"-std=c++17","-I",str(header.parent),
                     str(source),"-o",str(out)]
            # Windows SDK known-folder APIs have three separate import libs.
            # The standalone link must not accidentally succeed because of
            # another application's transitive linker dependencies.
            if sys.platform == "win32":
                command += ["-lshell32", "-lole32", "-luuid"]
            subprocess.run(command,check=True)
            subprocess.run([str(out)],check=True)

if __name__=="__main__":
    unittest.main()
