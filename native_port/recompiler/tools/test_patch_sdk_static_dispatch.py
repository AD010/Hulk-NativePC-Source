import sys
import tempfile
import unittest
from pathlib import Path

SDK_ROOT = Path(sys.argv.pop(1)) if len(sys.argv) > 1 else None
PROJECT_ROOT = Path(__file__).resolve().parents[1]

from patch_sdk_static_dispatch import (
    patch_boot,
    patch_cmake,
    patch_dispatch,
    patch_game_code,
    patch_game_files,
    patch_header,
    patch_ppc_ops,
    patch_sdk,
)


HEADER = """#pragma once
#include <filesystem>
namespace dispatch {
#ifdef _WIN32
bool Load(const std::filesystem::path& dll);  // the game code DLL
#endif
void Init();
uint32_t EntryPoint();
bool InCode(uint32_t va);
}
"""

DISPATCH = """#include "cpu/dispatch.h"
namespace {
uint32_t g_lo = 0;
uint32_t g_hi = 0;
#ifdef _WIN32
const PPCFuncMapping* g_mappings = nullptr;
const PPCImport* g_import_list = nullptr;
PPCFunc* const* g_bodies = nullptr;
const uint8_t* g_exact = nullptr;
const uint32_t* g_symbols = nullptr;
uint32_t g_entry = 0;
#else
const PPCFuncMapping* g_mappings = PPCFuncMappings;
const PPCImport* g_import_list = PPCImports;
PPCFunc* const* g_bodies = PPCBodies;
const uint32_t* g_symbols = PPCSymbols;
uint32_t g_entry = PPCEntryPoint;
#endif
}
namespace dispatch {
#ifdef _WIN32
// the game code DLL and its tables; data comes by name, as the delay loaded imports carry only functions
bool Load(const std::filesystem::path& dll) {
    HMODULE m = LoadLibraryW(dll.c_str());
    if (!m) return false;
    g_mappings = reinterpret_cast<const PPCFuncMapping*>(GetProcAddress(m, "PPCFuncMappings"));
    g_import_list = reinterpret_cast<const PPCImport*>(GetProcAddress(m, "PPCImports"));
    auto* lo = reinterpret_cast<const uint32_t*>(GetProcAddress(m, "PPCCodeBase"));
    auto* hi = reinterpret_cast<const uint32_t*>(GetProcAddress(m, "PPCCodeEnd"));
    auto* entry = reinterpret_cast<const uint32_t*>(GetProcAddress(m, "PPCEntryPoint"));
    g_bodies = reinterpret_cast<PPCFunc* const*>(GetProcAddress(m, "PPCBodies"));
    g_exact = reinterpret_cast<const uint8_t*>(GetProcAddress(m, "PPCExactCallees"));
    g_symbols = reinterpret_cast<const uint32_t*>(GetProcAddress(m, "PPCSymbols"));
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

uint32_t EntryPoint() { return g_entry; }
bool InCode(uint32_t va) { return va >= g_lo && va < g_hi; }

void Init() {
#ifndef _WIN32
    g_lo = PPCCodeBase;
    g_hi = PPCCodeEnd;
#ifdef IMAGE_LAYOUT_KEYS
    if (!TakeLayout(PPCLayout)) std::abort();
#endif
#endif
}
}
"""

PPC_OPS = """#include "ppc_context.h"
// The recompiled code is built into a host executable.
#ifdef PPC_GAME_CODE
#define PPC_HOST_API __declspec(dllimport)
#define PPC_HOST_EXPORT
#define PPC_WEAK_FUNC(name, impl) __pragma(comment(linker, "/alternatename:" #name "=" #impl))
extern "C" __attribute__((used)) inline int _fltused = 0;
#elif defined(_WIN32)
#define PPC_HOST_API __declspec(dllexport)
#define PPC_HOST_EXPORT __declspec(dllexport)
#else
#define PPC_HOST_API
#define PPC_HOST_EXPORT
#endif
"""

GAME_CODE = """#include "hook_exports.h"  // exports the [[hook]] functions the DLL imports
bool PrepareGameCode(const GameFiles& game) {
    // one build at a time: a second copy of the game started meanwhile waits for the DLL
    std::wstring mutex_name = std::wstring(kGame.name) + L"-GameCode";
    HANDLE lock = CreateMutexW(nullptr, FALSE, mutex_name.c_str());
    WaitForSingleObject(lock, INFINITE);
    std::vector<Image> images = Images();
    std::vector<Target> stale = StaleTargets(game, images);
    auto others = std::remove_if(stale.begin(), stale.end(), [](const Target& t) { return !IsThisExe(*t.image); });
    g_others_unbuilt = others != stale.end();
    stale.erase(others, stale.end());
    for (const Target& target : stale) LOGR("Game code: building %ls.dll", target.image->exe.c_str());
    bool built = stale.empty() || BuildWithWindow(stale);
    ReleaseMutex(lock);
    CloseHandle(lock);
    if (!built) return false;
    for (const Image& image : images)
        if (IsThisExe(image) && dispatch::Load(CodeDll(image))) return true;
    MessageBoxW(nullptr, L"The game's code could not be loaded.", kGame.title, MB_ICONERROR);
    return false;
}

}  // namespace app
"""

BOOT = """#include "xex/package.h"
bool Boot(const std::vector<uint8_t>& xex, const std::vector<uint8_t>& update,
          const std::string& xex_name, const std::string& game_dir, const std::string& data_dir) {
    xex::Package package;
    if (!g_image.Load(xex, err)) {
        LOGE("boot: %s: %s", xex_name.c_str(), err.c_str());
        return false;
    }
    if (!update.empty() && (!package.Load(update, err) ||
        !xex::ApplyUpdate(package, xex_name, g_image, err))) {
        LOGE("boot: title update: %s", err.c_str());
        return false;
    }
    const xex::Image& img = g_image;
    if (img.entry != dispatch::EntryPoint()) {
        LOGE("boot: %s entry %08X does not match the recompiled entry %08X, wrong executable",
             xex_name.c_str(), img.entry, dispatch::EntryPoint());
        return false;
    }
    LogImage(img);
    std::memcpy(g_base + img.base, img.memory.data(), img.memory.size());
    InitKernelData(img);
    dispatch::Init();
    return true;
}
"""

GAME_FILES = """#include "app/app.h"
#include <filesystem>
#include <fstream>
namespace app {
namespace fs = std::filesystem;
bool FindGame(GameFiles& game) {
    fs::path assets = FindFolder("assets");
    std::vector<uint8_t> xex;
    bool extracted = !assets.empty() && ReadHostFile(assets / IMAGE_XEX, xex);
    if (extracted && consider(assets, std::move(xex), nullptr)) {
        AddUpdate(assets, game);
        return true;
    }
    MessageBoxW(nullptr, kGame.missing, kGame.short_title, MB_ICONERROR);
    return false;
}

}  // namespace app
"""

XEX_CMAKE = """add_custom_target(compiler_files ALL
    COMMAND copy-tool
    VERBATIM)

file(GLOB XEX_RUNTIME_SOURCES CONFIGURE_DEPENDS ${XEX_SDK_DIR}/runtime/*/*.cpp)
function(add_xex_image target xex config partitions game_dir)
    set(GEN ${CMAKE_CURRENT_SOURCE_DIR}/generated/${game_dir})
    add_custom_command(
        OUTPUT ${GEN}/codegen.stamp
        BYPRODUCTS ${GEN_SOURCES} ${GEN}/host_bodies.cpp ${GEN}/ppc_recomp_shared.h ${GEN}/image_symbols.h
                   ${GEN}/hook_exports.h ${GEN}/exports.def ${GEN}/imports.def ${GEN}/code.lib ${GEN}/overrides.txt
                   ${GEN}/stubs.txt ${GEN}/image_sha1.cpp
        COMMAND xex_recomp config/${config} --xdk ${XEX_SDK_DIR}/xdk
        COMMAND ${XEX_LLVM_BIN}/lld-link.exe /lib /machine:x64 /def:${GEN}/imports.def /out:${GEN}/code.lib
        COMMAND ${CMAKE_COMMAND} -E touch ${GEN}/codegen.stamp
        VERBATIM)
    add_custom_target(recompile_${target} DEPENDS ${GEN}/codegen.stamp)
    set_source_files_properties(${GEN}/host_bodies.cpp ${GEN}/image_sha1.cpp PROPERTIES GENERATED TRUE)
    add_executable(${target} WIN32 ${XEX_RUNTIME_SOURCES} ${XEX_HOST_SOURCES} ${GAME_SOURCES} ${XEX_IMGUI_SOURCES}
        ${GEN}/image_sha1.cpp ${GEN}/host_bodies.cpp)
    add_dependencies(${target} recompile_${target} compiler_files)
    set_target_properties(${target} PROPERTIES ENABLE_EXPORTS ON ARCHIVE_OUTPUT_DIRECTORY ${XEX_COMPILER_DIR})
    target_include_directories(${target} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src ${XEX_SDK_DIR}/runtime ${GEN})
    target_compile_options(${target} PRIVATE -fno-strict-aliasing)
    target_compile_definitions(${target} PRIVATE UNICODE _UNICODE _CRT_SECURE_NO_WARNINGS IMGUI_IMPL_VULKAN_NO_PROTOTYPES)
    target_link_libraries(${target} PRIVATE ${GEN}/code.lib delayimp)
    target_link_options(${target} PRIVATE -fuse-ld=lld -g -Wl,/delayload:${target}.dll)
    # without a C runtime: the executable passes on what the code calls.
    add_library(${target}_code SHARED ${GEN_SOURCES})
    set_source_files_properties(${GEN_SOURCES} PROPERTIES GENERATED TRUE)
    add_dependencies(${target}_code recompile_${target})
endfunction()
"""


class StaticDispatchPatchTests(unittest.TestCase):
    def test_static_dispatch_checks_code_and_image_ranges(self):
        header = patch_header(HEADER)
        source = patch_dispatch(DISPATCH)
        self.assertIn("#if defined(HULK_XEX_STATIC_BUILTIN)", header)
        self.assertIn("bool LoadBuiltin();", header)
        self.assertIn("uint32_t ImageBase();", header)
        self.assertIn("uint32_t ImageEnd();", header)
        self.assertIn("#if defined(_WIN32) && !defined(HULK_XEX_STATIC_BUILTIN)", source)
        self.assertIn("#if defined(_WIN32) && defined(HULK_XEX_STATIC_BUILTIN)", source)
        for token in (
            "g_mappings = PPCFuncMappings;",
            "g_import_list = PPCImports;",
            "g_bodies = PPCBodies;",
            "g_exact = PPCExactCallees;",
            "g_symbols = PPCSymbols;",
            "g_lo = PPCCodeBase;",
            "g_hi = PPCCodeEnd;",
            "g_image_lo = PPCImageBase;",
            "g_image_hi = PPCImageEnd;",
            "g_entry = PPCEntryPoint;",
            "g_lo < g_image_lo",
            "g_hi > g_image_hi",
            "g_entry < g_lo",
            "uint32_t ImageBase() { return g_image_lo; }",
            "uint32_t ImageEnd() { return g_image_hi; }",
        ):
            self.assertIn(token, source)
        self.assertEqual(source.count("uint32_t EntryPoint() { return g_entry; }"), 1)
        self.assertIn('GetProcAddress(m, "PPCImageBase")', source)
        self.assertIn('GetProcAddress(m, "PPCImageEnd")', source)
        dll_guard = source.index("#if defined(_WIN32) && !defined(HULK_XEX_STATIC_BUILTIN)")
        static_guard = source.index("#if defined(_WIN32) && defined(HULK_XEX_STATIC_BUILTIN)")
        self.assertLess(dll_guard, source.index("LoadLibraryW"))
        self.assertLess(dll_guard, source.index("GetProcAddress"))
        self.assertGreater(static_guard, source.index("GetProcAddress"))

    def test_boot_rejects_xex_with_different_loaded_image_extent(self):
        source = patch_boot(BOOT)
        self.assertIn("dispatch::ImageBase()", source)
        self.assertIn("dispatch::ImageEnd()", source)
        self.assertIn("img.memory.empty()", source)
        self.assertIn("image_end > 0xFFFFFFFFull", source)
        self.assertLess(source.index("dispatch::ImageEnd()"),
                        source.index("if (img.entry != dispatch::EntryPoint())"))
        self.assertLess(source.index("img.memory.empty()"),
                        source.index("std::memcpy(g_base + img.base"))
        self.assertEqual(patch_boot(source), source)

    def test_static_abi_does_not_import_host_hooks_from_a_dll(self):
        source = patch_ppc_ops(PPC_OPS)
        self.assertIn("#ifdef HULK_XEX_STATIC_BUILTIN", source)
        self.assertIn("#define PPC_HOST_API\n#define PPC_HOST_EXPORT", source)
        self.assertIn("PPC_WEAK_FUNC(name, impl)", source)
        self.assertLess(source.index("#ifdef HULK_XEX_STATIC_BUILTIN"),
                        source.index("#elif defined(PPC_GAME_CODE)"))
        self.assertEqual(patch_ppc_ops(source), source)

    def test_prepare_game_code_uses_only_the_embedded_image_on_static_path(self):
        source = patch_game_code(GAME_CODE)
        static_path = source.split("#else", 1)[0]
        self.assertIn("(void)game;", static_path)
        self.assertIn("dispatch::LoadBuiltin()", static_path)
        self.assertNotIn("Sha1(game.xex)", static_path)
        self.assertIn("#ifndef HULK_XEX_STATIC_BUILTIN", source)
        self.assertIn("#endif", source)
        self.assertIn("#else", source)
        self.assertIn("dispatch::Load(CodeDll(image))", source)
        self.assertEqual(patch_game_code(source), source)

    def test_static_game_discovery_requires_assets_but_not_default_xex(self):
        source = patch_game_files(GAME_FILES)
        static_path = source.split("#else", 1)[0]
        self.assertIn("USA guest image is embedded in this executable", static_path)
        self.assertIn("incredible_hulk.exe", static_path)
        self.assertNotIn("HulkXexNative.exe", static_path)
        self.assertIn('fs::path assets = FindFolder("assets");', static_path)
        self.assertIn("game = {assets, {}, {}, nullptr};", static_path)
        self.assertNotIn("ReadHostFile(assets / IMAGE_XEX", static_path)
        self.assertIn("ReadHostFile(assets / IMAGE_XEX", source.split("#else", 1)[1])
        self.assertEqual(patch_game_files(source), source)

    def test_cmake_links_generated_guest_sources_into_one_executable(self):
        source = patch_cmake(XEX_CMAKE)
        self.assertIn("${GEN_SOURCES} ${GEN}/image_sha1.cpp", source)
        self.assertIn("HULK_XEX_STATIC_BUILTIN", source)
        self.assertIn("-mllvm;-inline-threshold=500", source)
        self.assertIn("-march=x86-64-v2", source)
        self.assertIn('list(FILTER XEX_RUNTIME_SOURCES EXCLUDE REGEX', source)
        self.assertIn('/runtime/gpu/(d3d11|d3d12|backend_common|renderer|compiler)\\.cpp        self.assertIn(
            'set_source_files_properties(${GEN_SOURCES} PROPERTIES\n        INCLUDE_DIRECTORIES "${XEX_SDK_DIR}/runtime/cpu/freestanding"',
            source,
        )
        self.assertNotIn(
            "target_include_directories(${target} SYSTEM PRIVATE ${XEX_SDK_DIR}/runtime/cpu/freestanding)",
            source,
        )
        self.assertIn("add_dependencies(${target} recompile_${target})", source)
        self.assertIn('list(FILTER XEX_RUNTIME_SOURCES EXCLUDE REGEX', source)
        self.assertIn('/runtime/gpu/(d3d11|d3d12|backend_common|renderer|compiler)\\.cpp
        self.assertNotIn("ENABLE_EXPORTS ON", source)
        self.assertNotIn("delayimp", source)
        self.assertNotIn("/delayload:", source)
        self.assertNotIn("${GEN}/code.lib", source)
        self.assertNotIn("add_library(${target}_code SHARED", source)
        self.assertEqual(patch_cmake(source), source)

    def test_direct_product_uses_the_established_nativepc_target_name(self):
        source = (PROJECT_ROOT / "CMakeLists.txt").read_text(encoding="utf-8")
        self.assertIn("project(incredible_hulk LANGUAGES C CXX)", source)
        self.assertIn("add_xex_image(incredible_hulk default.xex game.toml", source)
        self.assertNotIn("HulkXexNative", source)
        self.assertNotIn("OUTPUT_NAME incredible_hulk", source)
        self.assertNotIn("add_executable(incredible_hulk", source)

    def test_rejects_unrecognised_upstream_anchors(self):
        for function, invalid in (
            (patch_header, "namespace dispatch { void Init(); }\n"),
            (patch_dispatch, "namespace dispatch { void Init(); }\n"),
            (patch_ppc_ops, "namespace ppc { }\n"),
            (patch_game_code, "bool PrepareGameCode() { return true; }\n"),
            (patch_boot, "bool Boot() { return true; }\n"),
            (patch_cmake, "function(add_xex_image target)\nendfunction()\n"),
        ):
            with self.subTest(function=function.__name__):
                with self.assertRaises(ValueError):
                    function(invalid)

    def test_pinned_sdk_static_patch_is_idempotent(self):
        if SDK_ROOT is None:
            self.skipTest("CMake SDK root argument not provided")
        paths = (
            SDK_ROOT / "runtime/cpu/dispatch.cpp",
            SDK_ROOT / "runtime/cpu/dispatch.h",
            SDK_ROOT / "runtime/cpu/ppc_ops.h",
            SDK_ROOT / "runtime/app/game_code.cpp",
            SDK_ROOT / "runtime/app/game_files.cpp",
            SDK_ROOT / "runtime/kernel/boot.cpp",
            SDK_ROOT / "cmake/XexRecomp.cmake",
        )
        before = {path: path.read_text(encoding="utf-8") for path in paths}
        patch_sdk(SDK_ROOT)
        after = {path: path.read_text(encoding="utf-8") for path in paths}
        self.assertEqual(before, after)
        self.assertIn("g_image_lo = PPCImageBase;", after[paths[0]])
        self.assertIn("g_image_hi = PPCImageEnd;", after[paths[0]])
        self.assertIn("bool LoadBuiltin()", after[paths[0]])
        self.assertIn("dispatch::LoadBuiltin()", after[paths[3]])
        self.assertNotIn("Sha1(game.xex)", after[paths[3]].split("#else", 1)[0])
        self.assertIn("USA guest image is embedded in this executable", after[paths[4]])
        self.assertIn("dispatch::ImageEnd()", after[paths[5]])
        self.assertNotIn("add_library(${target}_code SHARED", after[paths[5]])
        self.assertNotIn("/delayload:${target}.dll", after[paths[5]])

    def test_patch_sdk_updates_all_pinned_boundaries_and_is_idempotent(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            files = {
                root / "runtime/cpu/dispatch.cpp": DISPATCH,
                root / "runtime/cpu/dispatch.h": HEADER,
                root / "runtime/cpu/ppc_ops.h": PPC_OPS,
                root / "runtime/app/game_code.cpp": GAME_CODE,
                root / "runtime/app/game_files.cpp": GAME_FILES,
                root / "runtime/kernel/boot.cpp": BOOT,
                root / "cmake/XexRecomp.cmake": XEX_CMAKE,
            }
            for path, content in files.items():
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_text(content, encoding="utf-8")
            patch_sdk(root)
            patched = {path: path.read_text(encoding="utf-8") for path in files}
            self.assertIn("bool LoadBuiltin();", patched[root / "runtime/cpu/dispatch.h"])
            self.assertIn("dispatch::LoadBuiltin()", patched[root / "runtime/app/game_code.cpp"])
            self.assertNotIn("Sha1(game.xex)", patched[root / "runtime/app/game_code.cpp"].split("#else", 1)[0])
            self.assertIn("USA guest image is embedded in this executable", patched[root / "runtime/app/game_files.cpp"])
            self.assertIn("LoadBuiltinGuestImage(g_image, err)", patched[root / "runtime/kernel/boot.cpp"])
            self.assertIn("dispatch::ImageEnd()", patched[root / "runtime/kernel/boot.cpp"])
            self.assertIn("${GEN_SOURCES}", patched[root / "cmake/XexRecomp.cmake"])
            patch_sdk(root)
            for path in files:
                self.assertEqual(path.read_text(encoding="utf-8"), patched[path])


if __name__ == "__main__":
    unittest.main()
, source)
        self.assertNotIn("compiler_files ALL", source)
        self.assertNotIn("ENABLE_EXPORTS ON", source)
        self.assertNotIn("delayimp", source)
        self.assertNotIn("/delayload:", source)
        self.assertNotIn("${GEN}/code.lib", source)
        self.assertNotIn("add_library(${target}_code SHARED", source)
        self.assertEqual(patch_cmake(source), source)

    def test_direct_product_uses_the_established_nativepc_target_name(self):
        source = (PROJECT_ROOT / "CMakeLists.txt").read_text(encoding="utf-8")
        self.assertIn("project(incredible_hulk LANGUAGES C CXX)", source)
        self.assertIn("add_xex_image(incredible_hulk default.xex game.toml", source)
        self.assertNotIn("HulkXexNative", source)
        self.assertNotIn("OUTPUT_NAME incredible_hulk", source)
        self.assertNotIn("add_executable(incredible_hulk", source)

    def test_rejects_unrecognised_upstream_anchors(self):
        for function, invalid in (
            (patch_header, "namespace dispatch { void Init(); }\n"),
            (patch_dispatch, "namespace dispatch { void Init(); }\n"),
            (patch_ppc_ops, "namespace ppc { }\n"),
            (patch_game_code, "bool PrepareGameCode() { return true; }\n"),
            (patch_boot, "bool Boot() { return true; }\n"),
            (patch_cmake, "function(add_xex_image target)\nendfunction()\n"),
        ):
            with self.subTest(function=function.__name__):
                with self.assertRaises(ValueError):
                    function(invalid)

    def test_pinned_sdk_static_patch_is_idempotent(self):
        if SDK_ROOT is None:
            self.skipTest("CMake SDK root argument not provided")
        paths = (
            SDK_ROOT / "runtime/cpu/dispatch.cpp",
            SDK_ROOT / "runtime/cpu/dispatch.h",
            SDK_ROOT / "runtime/cpu/ppc_ops.h",
            SDK_ROOT / "runtime/app/game_code.cpp",
            SDK_ROOT / "runtime/app/game_files.cpp",
            SDK_ROOT / "runtime/kernel/boot.cpp",
            SDK_ROOT / "cmake/XexRecomp.cmake",
        )
        before = {path: path.read_text(encoding="utf-8") for path in paths}
        patch_sdk(SDK_ROOT)
        after = {path: path.read_text(encoding="utf-8") for path in paths}
        self.assertEqual(before, after)
        self.assertIn("g_image_lo = PPCImageBase;", after[paths[0]])
        self.assertIn("g_image_hi = PPCImageEnd;", after[paths[0]])
        self.assertIn("bool LoadBuiltin()", after[paths[0]])
        self.assertIn("dispatch::LoadBuiltin()", after[paths[3]])
        self.assertNotIn("Sha1(game.xex)", after[paths[3]].split("#else", 1)[0])
        self.assertIn("USA guest image is embedded in this executable", after[paths[4]])
        self.assertIn("dispatch::ImageEnd()", after[paths[5]])
        self.assertNotIn("add_library(${target}_code SHARED", after[paths[5]])
        self.assertNotIn("/delayload:${target}.dll", after[paths[5]])

    def test_patch_sdk_updates_all_pinned_boundaries_and_is_idempotent(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            files = {
                root / "runtime/cpu/dispatch.cpp": DISPATCH,
                root / "runtime/cpu/dispatch.h": HEADER,
                root / "runtime/cpu/ppc_ops.h": PPC_OPS,
                root / "runtime/app/game_code.cpp": GAME_CODE,
                root / "runtime/app/game_files.cpp": GAME_FILES,
                root / "runtime/kernel/boot.cpp": BOOT,
                root / "cmake/XexRecomp.cmake": XEX_CMAKE,
            }
            for path, content in files.items():
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_text(content, encoding="utf-8")
            patch_sdk(root)
            patched = {path: path.read_text(encoding="utf-8") for path in files}
            self.assertIn("bool LoadBuiltin();", patched[root / "runtime/cpu/dispatch.h"])
            self.assertIn("dispatch::LoadBuiltin()", patched[root / "runtime/app/game_code.cpp"])
            self.assertNotIn("Sha1(game.xex)", patched[root / "runtime/app/game_code.cpp"].split("#else", 1)[0])
            self.assertIn("USA guest image is embedded in this executable", patched[root / "runtime/app/game_files.cpp"])
            self.assertIn("LoadBuiltinGuestImage(g_image, err)", patched[root / "runtime/kernel/boot.cpp"])
            self.assertIn("dispatch::ImageEnd()", patched[root / "runtime/kernel/boot.cpp"])
            self.assertIn("${GEN_SOURCES}", patched[root / "cmake/XexRecomp.cmake"])
            patch_sdk(root)
            for path in files:
                self.assertEqual(path.read_text(encoding="utf-8"), patched[path])


if __name__ == "__main__":
    unittest.main()
, source)
        self.assertIn(
            'set_source_files_properties(${GEN_SOURCES} PROPERTIES\n        INCLUDE_DIRECTORIES "${XEX_SDK_DIR}/runtime/cpu/freestanding"',
            source,
        )
        self.assertNotIn(
            "target_include_directories(${target} SYSTEM PRIVATE ${XEX_SDK_DIR}/runtime/cpu/freestanding)",
            source,
        )
        self.assertIn("add_dependencies(${target} recompile_${target})", source)
        self.assertIn('list(FILTER XEX_RUNTIME_SOURCES EXCLUDE REGEX', source)
        self.assertIn('/runtime/gpu/(d3d11|d3d12|backend_common|renderer|compiler)\\.cpp
        self.assertNotIn("ENABLE_EXPORTS ON", source)
        self.assertNotIn("delayimp", source)
        self.assertNotIn("/delayload:", source)
        self.assertNotIn("${GEN}/code.lib", source)
        self.assertNotIn("add_library(${target}_code SHARED", source)
        self.assertEqual(patch_cmake(source), source)

    def test_direct_product_uses_the_established_nativepc_target_name(self):
        source = (PROJECT_ROOT / "CMakeLists.txt").read_text(encoding="utf-8")
        self.assertIn("project(incredible_hulk LANGUAGES C CXX)", source)
        self.assertIn("add_xex_image(incredible_hulk default.xex game.toml", source)
        self.assertNotIn("HulkXexNative", source)
        self.assertNotIn("OUTPUT_NAME incredible_hulk", source)
        self.assertNotIn("add_executable(incredible_hulk", source)

    def test_rejects_unrecognised_upstream_anchors(self):
        for function, invalid in (
            (patch_header, "namespace dispatch { void Init(); }\n"),
            (patch_dispatch, "namespace dispatch { void Init(); }\n"),
            (patch_ppc_ops, "namespace ppc { }\n"),
            (patch_game_code, "bool PrepareGameCode() { return true; }\n"),
            (patch_boot, "bool Boot() { return true; }\n"),
            (patch_cmake, "function(add_xex_image target)\nendfunction()\n"),
        ):
            with self.subTest(function=function.__name__):
                with self.assertRaises(ValueError):
                    function(invalid)

    def test_pinned_sdk_static_patch_is_idempotent(self):
        if SDK_ROOT is None:
            self.skipTest("CMake SDK root argument not provided")
        paths = (
            SDK_ROOT / "runtime/cpu/dispatch.cpp",
            SDK_ROOT / "runtime/cpu/dispatch.h",
            SDK_ROOT / "runtime/cpu/ppc_ops.h",
            SDK_ROOT / "runtime/app/game_code.cpp",
            SDK_ROOT / "runtime/app/game_files.cpp",
            SDK_ROOT / "runtime/kernel/boot.cpp",
            SDK_ROOT / "cmake/XexRecomp.cmake",
        )
        before = {path: path.read_text(encoding="utf-8") for path in paths}
        patch_sdk(SDK_ROOT)
        after = {path: path.read_text(encoding="utf-8") for path in paths}
        self.assertEqual(before, after)
        self.assertIn("g_image_lo = PPCImageBase;", after[paths[0]])
        self.assertIn("g_image_hi = PPCImageEnd;", after[paths[0]])
        self.assertIn("bool LoadBuiltin()", after[paths[0]])
        self.assertIn("dispatch::LoadBuiltin()", after[paths[3]])
        self.assertNotIn("Sha1(game.xex)", after[paths[3]].split("#else", 1)[0])
        self.assertIn("USA guest image is embedded in this executable", after[paths[4]])
        self.assertIn("dispatch::ImageEnd()", after[paths[5]])
        self.assertNotIn("add_library(${target}_code SHARED", after[paths[5]])
        self.assertNotIn("/delayload:${target}.dll", after[paths[5]])

    def test_patch_sdk_updates_all_pinned_boundaries_and_is_idempotent(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            files = {
                root / "runtime/cpu/dispatch.cpp": DISPATCH,
                root / "runtime/cpu/dispatch.h": HEADER,
                root / "runtime/cpu/ppc_ops.h": PPC_OPS,
                root / "runtime/app/game_code.cpp": GAME_CODE,
                root / "runtime/app/game_files.cpp": GAME_FILES,
                root / "runtime/kernel/boot.cpp": BOOT,
                root / "cmake/XexRecomp.cmake": XEX_CMAKE,
            }
            for path, content in files.items():
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_text(content, encoding="utf-8")
            patch_sdk(root)
            patched = {path: path.read_text(encoding="utf-8") for path in files}
            self.assertIn("bool LoadBuiltin();", patched[root / "runtime/cpu/dispatch.h"])
            self.assertIn("dispatch::LoadBuiltin()", patched[root / "runtime/app/game_code.cpp"])
            self.assertNotIn("Sha1(game.xex)", patched[root / "runtime/app/game_code.cpp"].split("#else", 1)[0])
            self.assertIn("USA guest image is embedded in this executable", patched[root / "runtime/app/game_files.cpp"])
            self.assertIn("LoadBuiltinGuestImage(g_image, err)", patched[root / "runtime/kernel/boot.cpp"])
            self.assertIn("dispatch::ImageEnd()", patched[root / "runtime/kernel/boot.cpp"])
            self.assertIn("${GEN_SOURCES}", patched[root / "cmake/XexRecomp.cmake"])
            patch_sdk(root)
            for path in files:
                self.assertEqual(path.read_text(encoding="utf-8"), patched[path])


if __name__ == "__main__":
    unittest.main()
, source)
        self.assertNotIn("compiler_files ALL", source)
        self.assertNotIn("ENABLE_EXPORTS ON", source)
        self.assertNotIn("delayimp", source)
        self.assertNotIn("/delayload:", source)
        self.assertNotIn("${GEN}/code.lib", source)
        self.assertNotIn("add_library(${target}_code SHARED", source)
        self.assertEqual(patch_cmake(source), source)

    def test_direct_product_uses_the_established_nativepc_target_name(self):
        source = (PROJECT_ROOT / "CMakeLists.txt").read_text(encoding="utf-8")
        self.assertIn("project(incredible_hulk LANGUAGES C CXX)", source)
        self.assertIn("add_xex_image(incredible_hulk default.xex game.toml", source)
        self.assertNotIn("HulkXexNative", source)
        self.assertNotIn("OUTPUT_NAME incredible_hulk", source)
        self.assertNotIn("add_executable(incredible_hulk", source)

    def test_rejects_unrecognised_upstream_anchors(self):
        for function, invalid in (
            (patch_header, "namespace dispatch { void Init(); }\n"),
            (patch_dispatch, "namespace dispatch { void Init(); }\n"),
            (patch_ppc_ops, "namespace ppc { }\n"),
            (patch_game_code, "bool PrepareGameCode() { return true; }\n"),
            (patch_boot, "bool Boot() { return true; }\n"),
            (patch_cmake, "function(add_xex_image target)\nendfunction()\n"),
        ):
            with self.subTest(function=function.__name__):
                with self.assertRaises(ValueError):
                    function(invalid)

    def test_pinned_sdk_static_patch_is_idempotent(self):
        if SDK_ROOT is None:
            self.skipTest("CMake SDK root argument not provided")
        paths = (
            SDK_ROOT / "runtime/cpu/dispatch.cpp",
            SDK_ROOT / "runtime/cpu/dispatch.h",
            SDK_ROOT / "runtime/cpu/ppc_ops.h",
            SDK_ROOT / "runtime/app/game_code.cpp",
            SDK_ROOT / "runtime/app/game_files.cpp",
            SDK_ROOT / "runtime/kernel/boot.cpp",
            SDK_ROOT / "cmake/XexRecomp.cmake",
        )
        before = {path: path.read_text(encoding="utf-8") for path in paths}
        patch_sdk(SDK_ROOT)
        after = {path: path.read_text(encoding="utf-8") for path in paths}
        self.assertEqual(before, after)
        self.assertIn("g_image_lo = PPCImageBase;", after[paths[0]])
        self.assertIn("g_image_hi = PPCImageEnd;", after[paths[0]])
        self.assertIn("bool LoadBuiltin()", after[paths[0]])
        self.assertIn("dispatch::LoadBuiltin()", after[paths[3]])
        self.assertNotIn("Sha1(game.xex)", after[paths[3]].split("#else", 1)[0])
        self.assertIn("USA guest image is embedded in this executable", after[paths[4]])
        self.assertIn("dispatch::ImageEnd()", after[paths[5]])
        self.assertNotIn("add_library(${target}_code SHARED", after[paths[5]])
        self.assertNotIn("/delayload:${target}.dll", after[paths[5]])

    def test_patch_sdk_updates_all_pinned_boundaries_and_is_idempotent(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            files = {
                root / "runtime/cpu/dispatch.cpp": DISPATCH,
                root / "runtime/cpu/dispatch.h": HEADER,
                root / "runtime/cpu/ppc_ops.h": PPC_OPS,
                root / "runtime/app/game_code.cpp": GAME_CODE,
                root / "runtime/app/game_files.cpp": GAME_FILES,
                root / "runtime/kernel/boot.cpp": BOOT,
                root / "cmake/XexRecomp.cmake": XEX_CMAKE,
            }
            for path, content in files.items():
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_text(content, encoding="utf-8")
            patch_sdk(root)
            patched = {path: path.read_text(encoding="utf-8") for path in files}
            self.assertIn("bool LoadBuiltin();", patched[root / "runtime/cpu/dispatch.h"])
            self.assertIn("dispatch::LoadBuiltin()", patched[root / "runtime/app/game_code.cpp"])
            self.assertNotIn("Sha1(game.xex)", patched[root / "runtime/app/game_code.cpp"].split("#else", 1)[0])
            self.assertIn("USA guest image is embedded in this executable", patched[root / "runtime/app/game_files.cpp"])
            self.assertIn("LoadBuiltinGuestImage(g_image, err)", patched[root / "runtime/kernel/boot.cpp"])
            self.assertIn("dispatch::ImageEnd()", patched[root / "runtime/kernel/boot.cpp"])
            self.assertIn("${GEN_SOURCES}", patched[root / "cmake/XexRecomp.cmake"])
            patch_sdk(root)
            for path in files:
                self.assertEqual(path.read_text(encoding="utf-8"), patched[path])


if __name__ == "__main__":
    unittest.main()
