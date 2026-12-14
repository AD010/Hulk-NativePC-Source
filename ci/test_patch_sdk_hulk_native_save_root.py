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
        direct_patch=(pathlib.Path(__file__).resolve().parents[1]/"xexrecomp_port/tools/patch_sdk_6534_saves.py").read_text(encoding="utf-8")
        self.assertIn("PrepareFlatWindowsRoot(true)", direct_patch)
        self.assertIn("ActiveFlatSessionSaveRoot()", direct_patch)
        app=(pathlib.Path(__file__).resolve().parents[1]/"native_port/src/incredible_hulk_app.h").read_text(encoding="utf-8")
        self.assertNotIn("MigrateLegacyProgressOnce(",app)
        self.assertNotIn('#include "native_pc_save_migration.h"',app)
        self.assertIn('SetFlagByName("hulk_native_pc_saves","true")',app)
        self.assertIn('return fail(X_STATUS_UNSUCCESSFUL, "native Windows saved-game root unavailable")',installed)
        with self.assertRaises(ValueError):
            patch_runtime(RUNTIME_OLD)

    def test_native_storage_device_source(self):
        from patch_sdk_hulk_native_save_root import (
            DEVICE_SOURCE, UI_SOURCE, DEVICE_PAIRS, UI_PAIRS, DEVICE_QUERY_OLD,
            patch_device, patch_ui)
        for path,pairs,patch in ((DEVICE_SOURCE,DEVICE_PAIRS,patch_device),
                                 (UI_SOURCE,UI_PAIRS,patch_ui)):
            source=(SDK/path).read_text(encoding="utf-8") if SDK else "\n".join(
                old for old,new in pairs for _ in range(3 if old==DEVICE_QUERY_OLD else 1))
            installed,changed=patch(source)
            self.assertTrue(changed)
            self.assertEqual(patch(installed),(installed,False))
            for old,new in pairs:
                self.assertIn(new,installed)
                with self.assertRaises(ValueError):patch(source.replace(old,"missing",1))
                with self.assertRaises(ValueError):patch(installed.replace(new,old,1))

    def test_actual_native_device_selection(self):
        from patch_sdk_hulk_native_save_root import DEVICE_HELPER, UI_SELECT_NEW
        compiler=shutil.which("clang++") or shutil.which("g++")
        if not compiler:self.fail("Native storage regression requires a compiler")
        root=pathlib.Path(__file__).resolve().parents[1]/"native_port/src"
        # Compile the exact generated device query and headless selection
        # code. Kernel title, guest memory output and completion are mocked;
        # disk queries use the real host filesystem and session owner.
        prefix=r'''#include "native_windows_save_root.h"
#include <cassert>
#include <string_view>
using namespace hulk::native_save;
enum class DeviceType:uint32_t {HDD=1,ODD=4};
enum class DummyDeviceId:uint32_t {HDD=1,ODD=2};
struct DummyDeviceInfo {DummyDeviceId device_id;DeviceType device_type;
 uint64_t total_bytes,free_bytes;const std::u16string_view name;};
static const DummyDeviceInfo* GetDummyDeviceInfo(uint32_t id) {
 static const DummyDeviceInfo a{DummyDeviceId::HDD,DeviceType::HDD,20,3,u"Dummy HDD"};
 static const DummyDeviceInfo b{DummyDeviceId::ODD,DeviceType::ODD,7,0,u"Dummy ODD"};
 return id==1?&a:(id==2?&b:nullptr);
}
struct Kernel {uint32_t title=kHulkTitle;uint32_t title_id() const{return title;}};
static Kernel kernel;
#define REX_KERNEL_STATE() (&kernel)
using X_RESULT=uint32_t;
constexpr uint32_t X_ERROR_INVALID_PARAMETER=87,X_ERROR_DEVICE_NOT_CONNECTED=1167,X_ERROR_SUCCESS=0;
#define X_RESULT_FROM_WIN32(x) static_cast<X_RESULT>(x)
struct Overlap {uint32_t guest_address() const {return 123;}};
template<class F> X_RESULT xeXamDispatchHeadless(F call,uint32_t address) {
 assert(address==123);return call();
}
'''
        selector=r'''static X_RESULT Select(uint32_t content_type,uint64_t total_requested,
 uint32_t* device_id_ptr,Overlap overlapped={}) {
'''+UI_SELECT_NEW+r'''
        *device_id_ptr=1;
        return X_ERROR_SUCCESS;
      },overlapped.guest_address());
}
'''
        main=r'''int main(int argc,char** argv) {
 assert(argc==2);
 namespace fs=std::filesystem;
 const auto root=fs::absolute(argv[1]);
 assert(!QuerySaveVolume({}) && !QuerySaveVolume("relative"));
 assert(!fs::exists(root));
 assert(ActiveSessionSaveRoot().Configure(true,root));
 // The not-yet-created save root resolves capacity through its existing
 // Documents parent without creating the title-specific directory tree.
 const auto observed=QuerySaveVolume(root);
 const auto actual=fs::space(root.parent_path());
 assert(observed && observed->capacity==actual.capacity && observed->available<=observed->capacity);
 assert(!fs::exists(root));
 const auto device=HulkCurrentDeviceInfo(1);
 assert(device && device->name==u"Windows Documents" && device->total_bytes==actual.capacity);
 assert(device->free_bytes<=device->total_bytes);
 assert(HulkCurrentDeviceInfo(2)->name==u"Dummy ODD" && !HulkCurrentDeviceInfo(99));
 uint32_t result=1234;
 assert(Select(1,0,&result)==0 && result==1);
 result=1234;
 assert(Select(1,UINT64_MAX,&result)==112 && result==1234);
 assert(Select(1,0,nullptr)==87);
 assert(Select(2,UINT64_MAX,&result)==0 && result==1);
 kernel.title=kHulkTitle+1;
 assert(HulkCurrentDeviceInfo(1)->name==u"Dummy HDD");
 assert(Select(1,UINT64_MAX,&result)==0);
 kernel.title=kHulkTitle;
 fs::remove_all(root);
 // Enumeration and free-space checks continue to work without creating the
 // selected save directory. A file blocking the root is still rejected.
 assert(HulkCurrentDeviceInfo(1));
 result=1234;
 assert(Select(1,0,&result)==0 && result==1);
 std::ofstream(root).put('X');
 assert(!QuerySaveVolume(root));
 fs::remove(root);
}
'''
        with tempfile.TemporaryDirectory() as td:
            directory=pathlib.Path(td)
            source=directory/"volume.cpp"
            source.write_text("#include <fstream>\n"+prefix+DEVICE_HELPER+selector+main,encoding="utf-8")
            output=directory/"volume.exe"
            command=[compiler,"-std=c++17","-Wall","-Wextra","-Werror","-I",str(root),str(source),"-o",str(output)]
            if sys.platform=="win32":command += ["-lshell32","-lole32","-luuid"]
            subprocess.run(command,check=True)
            subprocess.run([str(output),str(directory/"new-save-volume")],check=True)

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
  const auto flat=FlatRootUnderDocuments(documents,0x534507F1,1);
  assert(flat==documents/"SEGA"/"The Incredible Hulk");
  assert(flat.filename()=="The Incredible Hulk");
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
