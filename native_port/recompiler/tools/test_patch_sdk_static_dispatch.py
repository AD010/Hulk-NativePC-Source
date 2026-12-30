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
    patch_main,
    patch_header,
    patch_ppc_ops,
    patch_sdk,
    patch_settings,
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


CURRENT_HEADER = """#pragma once
#include <cstdint>
#include <filesystem>
#include "cpu/ppc_context.h"
namespace dispatch {
bool Load(const std::filesystem::path& dll);  // the game code DLL
void Init();
uint32_t EntryPoint();
bool InCode(uint32_t va);
}
"""

CURRENT_DISPATCH = """#include "cpu/dispatch.h"
#include <windows.h>
namespace {
uint32_t g_lo = 0;
uint32_t g_hi = 0;
const PPCFuncMapping* g_mappings = nullptr;
const PPCImport* g_import_list = nullptr;
PPCFunc* const* g_bodies = nullptr;
const uint8_t* g_exact = nullptr;
const uint32_t* g_symbols = nullptr;
const PPCResumePoint* g_resume_points = nullptr;
size_t g_resume_count = 0;
uint32_t g_entry = 0;
}
namespace dispatch {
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
    g_resume_points = reinterpret_cast<const PPCResumePoint*>(GetProcAddress(m, "PPCResumePoints"));
    if (!g_mappings || !g_import_list || !lo || !hi || !entry || !g_bodies || !g_exact || !g_symbols) return false;
    if (!g_resume_points) return false;
    while (g_resume_points[g_resume_count].at) g_resume_count++;
#ifdef IMAGE_LAYOUT_KEYS
    if (!TakeLayout(reinterpret_cast<const uint32_t*>(GetProcAddress(m, "PPCLayout")))) return false;
#endif
    g_lo = *lo;
    g_hi = *hi;
    g_entry = *entry;
    return true;
}

uint32_t EntryPoint() { return g_entry; }
bool InCode(uint32_t va) { return InTitle(va) || ModuleAt(va); }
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

SETTINGS = """#include "gpu/backend.h"
namespace app {
Renderer DefaultRenderer() {
    if (OnWine() && gpu::Supported(Renderer::Vulkan)) return Renderer::Vulkan;
    return gpu::Supported(Renderer::D3D12) ? Renderer::D3D12 : Renderer::D3D11;
}
void Load() {
    std::string renderer = t["renderer"].value_or(std::string(kRenderers[uint32_t(s.renderer)]));
    for (uint32_t i = 0; i < 3; i++)
        if (renderer == kRenderers[i]) s.renderer = Renderer(i);
}
}
"""


XEX_CMAKE = """FetchContent_Declare(imgui GIT_REPOSITORY https://github.com/ocornut/imgui.git GIT_TAG v1.91.0 GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(tomlplusplus imgui SDL3 ffmpeg vulkan_headers dxc)
set(XEX_IMGUI_SOURCES
    ${imgui_SOURCE_DIR}/imgui.cpp
    ${imgui_SOURCE_DIR}/imgui_draw.cpp
    ${imgui_SOURCE_DIR}/imgui_tables.cpp
    ${imgui_SOURCE_DIR}/imgui_widgets.cpp
    ${imgui_SOURCE_DIR}/backends/imgui_impl_win32.cpp
    ${imgui_SOURCE_DIR}/backends/imgui_impl_dx11.cpp
    ${imgui_SOURCE_DIR}/backends/imgui_impl_dx12.cpp
    ${imgui_SOURCE_DIR}/backends/imgui_impl_vulkan.cpp)
add_custom_target(compiler_files ALL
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
    target_include_directories(${target} SYSTEM PRIVATE ${imgui_SOURCE_DIR})
    target_include_directories(${target} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src ${XEX_SDK_DIR}/runtime ${GEN})
    target_compile_options(${target} PRIVATE -fno-strict-aliasing)
    target_compile_definitions(${target} PRIVATE UNICODE _UNICODE _CRT_SECURE_NO_WARNINGS IMGUI_IMPL_VULKAN_NO_PROTOTYPES)
    target_link_libraries(${target} PRIVATE ${GEN}/code.lib delayimp)
    target_link_options(${target} PRIVATE -fuse-ld=lld -g -Wl,/delayload:${target}.dll)
# Without a C runtime: the executable passes on what the code calls.
    add_library(${target}_code SHARED ${GEN_SOURCES})
    set_source_files_properties(${GEN_SOURCES} PROPERTIES GENERATED TRUE)
    add_dependencies(${target}_code recompile_${target})
endfunction()
"""


MAIN = """#include <windows.h>
#include <imgui.h>
#include <backends/imgui_impl_win32.h>
#include "app/app.h"
extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND, UINT, WPARAM, LPARAM);
std::recursive_mutex& UiLock() { static std::recursive_mutex m; return m; }
LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    {
        std::lock_guard lock(UiLock());
        if (ImGui::GetCurrentContext() && ImGui_ImplWin32_WndProcHandler(hwnd, msg, wp, lp)) return 1;
    }
    input::NoteKey(msg, wp, lp);
    if (intptr_t result = 0; kGame.message && kGame.message(hwnd, msg, wp, lp, &result)) return result;
    return DefWindowProcW(hwnd, msg, wp, lp);
}
int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, PWSTR, int) {
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard | ImGuiConfigFlags_NavEnableGamepad;
    ImGui_ImplWin32_Init(app::g_hwnd);

    input::Init();
    if (app::kGame.window) app::kGame.window(app::g_hwnd);
    return 0;
}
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

    def test_current_upstream_dispatch_exports_static_image_and_resume_tables(self):
        header = patch_header(CURRENT_HEADER)
        source = patch_dispatch(CURRENT_DISPATCH)
        self.assertIn("bool LoadBuiltin();", header)
        self.assertIn("uint32_t ImageBase();", header)
        self.assertIn("uint32_t ImageEnd();", header)
        for token in (
            "g_mappings = PPCFuncMappings;",
            "g_import_list = PPCImports;",
            "g_bodies = PPCBodies;",
            "g_exact = PPCExactCallees;",
            "g_symbols = PPCSymbols;",
            "g_resume_points = PPCResumePoints;",
            "while (g_resume_points[g_resume_count].at) g_resume_count++;",
            "g_image_lo = PPCImageBase;",
            "g_image_hi = PPCImageEnd;",
            "GetProcAddress(m, \"PPCImageBase\")",
            "GetProcAddress(m, \"PPCImageEnd\")",
            "uint32_t ImageBase() { return g_image_lo; }",
            "uint32_t ImageEnd() { return g_image_hi; }",
        ):
            self.assertIn(token, source)
        self.assertEqual(patch_header(header), header)
        self.assertEqual(patch_dispatch(source), source)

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

    def test_static_game_discovery_uses_embedded_xex_and_authenticated_asset_locator(self):
        source = patch_game_files(GAME_FILES)
        static_path = source.split("#else", 1)[0]
        self.assertIn("USA guest image is embedded in incredible_hulk.exe", static_path)
        self.assertIn("incredible_hulk.exe", static_path)
        self.assertNotIn("HulkXexNative.exe", static_path)
        self.assertIn('#include "assets_locator.h"', source)
        self.assertIn('hulk::assets::LocateOrSelectGameData(', static_path)
        self.assertIn('rex::cvar::Query<std::string>("game_data_root")', static_path)
        self.assertIn('app::ExeDir() / kGame.settings', static_path)
        self.assertIn("AssetDiscoveryServices{", static_path)
        self.assertIn("FindPinnedUsaIndex(candidate).has_value()", static_path)
        self.assertNotIn("FindTextureArchives(candidate)", static_path)
        self.assertIn("game = {*game_root, {}, {}, nullptr};", static_path)
        self.assertNotIn("SHBrowseForFolderW", static_path)
        self.assertNotIn("ReadHostFile(assets / IMAGE_XEX", static_path)
        self.assertIn("ReadHostFile(assets / IMAGE_XEX", source.split("#else", 1)[1])
        self.assertIn("}  // namespace app", source)
        self.assertEqual(patch_game_files(source), source)
        crlf = patch_game_files(GAME_FILES.replace("\n", "\r\n"))
        self.assertNotIn("\r", crlf)
        self.assertIn("LocateOrSelectGameData(", crlf)
        self.assertEqual(patch_game_files(crlf), crlf)

    def test_native_settings_cannot_select_an_sdk_renderer(self):
        source = patch_settings(SETTINGS)
        self.assertNotIn('#include "gpu/backend.h"', source)
        self.assertNotIn("gpu::Supported(", source)
        self.assertIn("return Renderer::Vulkan;", source)
        self.assertIn("s.renderer = Renderer::Vulkan;", source)
        self.assertEqual(patch_settings(source), source)

    def test_native_window_runtime_has_no_imgui_or_imgui_input_backend(self):
        source = patch_main(MAIN)
        self.assertNotIn("imgui", source.lower())
        self.assertIn("input::NoteKey(msg, wp, lp);", source)
        self.assertIn("kGame.message", source)
        self.assertIn("kGame.window", source)
        self.assertIn("input::Init();", source)
        self.assertIn("std::recursive_mutex& UiLock()", source)
        self.assertEqual(patch_main(source), source)
        crlf = patch_main(MAIN.replace("\n", "\r\n"))
        self.assertNotIn("\r", crlf)
        self.assertNotIn("imgui", crlf.lower())
        self.assertIn("input::NoteKey(msg, wp, lp);", crlf)
        self.assertEqual(patch_main(crlf), crlf)

    def test_cmake_does_not_fetch_compile_or_link_imgui(self):
        source = patch_cmake(XEX_CMAKE)
        self.assertNotIn("imgui", source.lower())
        self.assertNotIn("XEX_IMGUI_SOURCES", source)
        self.assertIn("add_executable(${target} WIN32", source)
        self.assertEqual(patch_cmake(source), source)
        crlf = patch_cmake(XEX_CMAKE.replace("\n", "\r\n"))
        self.assertNotIn("\r", crlf)
        self.assertNotIn("imgui", crlf.lower())
        self.assertIn("add_executable(${target} WIN32", crlf)
        self.assertEqual(patch_cmake(crlf), crlf)

    def test_cmake_links_generated_guest_sources_into_one_executable(self):
        source = patch_cmake(XEX_CMAKE)
        self.assertIn("${GEN_SOURCES} ${GEN}/image_sha1.cpp", source)
        exe_start = source.index("add_executable(${target} WIN32")
        exe_end = source.index("\n    add_dependencies(${target} recompile_${target})", exe_start)
        exe_sources = source[exe_start:exe_end]
        self.assertIn("${GEN_SOURCES}", exe_sources)
        self.assertIn("${GEN}/image_sha1.cpp", exe_sources)
        self.assertNotIn("${GEN}/host_bodies.cpp", exe_sources)
        # The pinned SDK still produces this byproduct, but static NativePC
        # must never compile the old DLL trampoline definitions into its EXE.
        byproducts = source.split("BYPRODUCTS ", 1)[1].split("\n        COMMAND ", 1)[0]
        self.assertIn("${GEN}/host_bodies.cpp", byproducts)
        self.assertIn("HULK_XEX_STATIC_BUILTIN", source)
        self.assertIn("-mllvm;-inline-threshold=500", source)
        self.assertIn("-march=x86-64", source)
        self.assertNotIn("-march=x86-64-v2", source)
        # Xenon VMX lowering emits PSHUFB and DPPS; confine the required
        # SSSE3/SSE4.1 flags to the generated guest translation units.
        self.assertIn("-mssse3", source)
        self.assertIn("-msse4.1", source)
        self.assertIn("-mno-avx", source)
        self.assertIn("-mno-avx2", source)
        self.assertNotIn("-mavx", source)
        self.assertNotIn("-mavx2", source)
        self.assertIn("list(FILTER XEX_RUNTIME_SOURCES EXCLUDE REGEX", source)
        self.assertIn('/runtime/gpu/.*\\.cpp$', source)
        self.assertIn('runtime/gpu/shader_object.cpp', source)
        self.assertIn('runtime/gpu/shaders.cpp', source)
        self.assertIn('runtime/gpu/xenos_format.cpp', source)
        self.assertNotIn('/runtime/gpu/(d3d11|d3d12|backend_common|renderer|compiler)', source)
        self.assertNotIn("imgui", source.lower())
        self.assertNotIn("XEX_IMGUI_SOURCES", source)
        self.assertIn(
            'set_source_files_properties(${GEN_SOURCES} PROPERTIES\n        INCLUDE_DIRECTORIES "${XEX_SDK_DIR}/runtime/cpu/freestanding"',
            source,
        )
        self.assertNotIn(
            "target_include_directories(${target} SYSTEM PRIVATE ${XEX_SDK_DIR}/runtime/cpu/freestanding)",
            source,
        )
        self.assertIn("add_dependencies(${target} recompile_${target})", source)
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
        native_port_cmake = (PROJECT_ROOT.parent / "CMakeLists.txt").read_text(encoding="utf-8")
        self.assertIn("src/assets_locator.cpp", native_port_cmake)
        self.assertIn("hulk_eor_native_resources hulk_native_core", native_port_cmake)
        bridge_link_start = source.index("target_link_libraries(hulk_xex_eor_bridge PUBLIC")
        bridge_link_end = source.index(")", bridge_link_start)
        bridge_link = source[bridge_link_start:bridge_link_end]
        for dependency in (
            "hulk_eor_native_gpu",
            "hulk_xex_compat_core",
            "hulk_xbox_audio_compat",
            "hulk_original_archive_compat",
        ):
            self.assertIn(dependency, bridge_link)

    def test_rejects_unrecognised_upstream_anchors(self):
        for function, invalid in (
            (patch_header, "namespace dispatch { void Init(); }\n"),
            (patch_dispatch, "namespace dispatch { void Init(); }\n"),
            (patch_ppc_ops, "namespace ppc { }\n"),
            (patch_game_code, "bool PrepareGameCode() { return true; }\n"),
            (patch_main, "int main() { return 0; }\n"),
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
            SDK_ROOT / "runtime/app/settings.cpp",
            SDK_ROOT / "runtime/app/main.cpp",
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
        self.assertIn("USA guest image is embedded in incredible_hulk.exe", after[paths[4]])
        self.assertIn("s.renderer = Renderer::Vulkan;", after[paths[5]])
        self.assertNotIn("imgui", after[paths[6]].lower())
        self.assertIn("dispatch::ImageEnd()", after[paths[7]])
        self.assertNotIn("add_library(${target}_code SHARED", after[paths[8]])
        self.assertNotIn("/delayload:${target}.dll", after[paths[8]])

    def test_patch_sdk_updates_all_pinned_boundaries_and_is_idempotent(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            files = {
                root / "runtime/cpu/dispatch.cpp": DISPATCH,
                root / "runtime/cpu/dispatch.h": HEADER,
                root / "runtime/cpu/ppc_ops.h": PPC_OPS,
                root / "runtime/app/game_code.cpp": GAME_CODE,
                root / "runtime/app/game_files.cpp": GAME_FILES,
                root / "runtime/app/settings.cpp": SETTINGS,
                root / "runtime/app/main.cpp": MAIN,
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
            self.assertIn("LocateOrSelectGameData(", patched[root / "runtime/app/game_files.cpp"])
            self.assertIn('#include "assets_locator.h"', patched[root / "runtime/app/game_files.cpp"])
            self.assertIn('rex::cvar::Query<std::string>("game_data_root")',
                          patched[root / "runtime/app/game_files.cpp"])
            self.assertIn("s.renderer = Renderer::Vulkan;", patched[root / "runtime/app/settings.cpp"])
            self.assertNotIn("gpu::Supported(", patched[root / "runtime/app/settings.cpp"])
            self.assertNotIn("imgui", patched[root / "runtime/app/main.cpp"].lower())
            self.assertIn("input::NoteKey(msg, wp, lp);", patched[root / "runtime/app/main.cpp"])
            self.assertIn("kGame.window", patched[root / "runtime/app/main.cpp"])
            self.assertIn("LoadBuiltinGuestImage(g_image, err)", patched[root / "runtime/kernel/boot.cpp"])
            self.assertIn("dispatch::ImageEnd()", patched[root / "runtime/kernel/boot.cpp"])
            self.assertIn("${GEN_SOURCES}", patched[root / "cmake/XexRecomp.cmake"])
            self.assertIn("list(FILTER XEX_RUNTIME_SOURCES EXCLUDE REGEX", patched[root / "cmake/XexRecomp.cmake"])
            self.assertIn('/runtime/gpu/.*\\.cpp$', patched[root / "cmake/XexRecomp.cmake"])
            self.assertIn('runtime/gpu/shader_object.cpp', patched[root / "cmake/XexRecomp.cmake"])
            self.assertIn('runtime/gpu/shaders.cpp', patched[root / "cmake/XexRecomp.cmake"])
            self.assertIn('runtime/gpu/xenos_format.cpp', patched[root / "cmake/XexRecomp.cmake"])
            self.assertNotIn('/runtime/gpu/(d3d11|d3d12|backend_common|renderer|compiler)',
                             patched[root / "cmake/XexRecomp.cmake"])
            patch_sdk(root)
            for path in files:
                self.assertEqual(path.read_text(encoding="utf-8"), patched[path])


if __name__ == "__main__":
    unittest.main()
