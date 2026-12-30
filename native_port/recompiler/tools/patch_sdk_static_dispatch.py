#!/usr/bin/env python3
"""Patch the pinned XEXRecomp SDK for a single-executable, statically linked USA guest image."""
from pathlib import Path
import sys

DISPATCH_DECL_OLD = """#ifdef _WIN32
bool Load(const std::filesystem::path& dll);  // the game code DLL
#endif"""
DISPATCH_DECL_NEW = """#ifdef _WIN32
#if defined(HULK_XEX_STATIC_BUILTIN)
bool LoadBuiltin();                          // generated PPC code linked into this executable
#else
bool Load(const std::filesystem::path& dll);  // optional development DLL loader
#endif
#endif"""

DISPATCH_GLOBALS_OLD = """uint32_t g_lo = 0;
uint32_t g_hi = 0;
#ifdef _WIN32"""
DISPATCH_GLOBALS_NEW = """uint32_t g_lo = 0;
uint32_t g_hi = 0;
uint32_t g_image_lo = 0;
uint32_t g_image_hi = 0;
#ifdef _WIN32"""

DISPATCH_LOAD_START_OLD = """#ifdef _WIN32
// the game code DLL and its tables; data comes by name, as the delay loaded imports carry only functions
bool Load(const std::filesystem::path& dll) {"""
DISPATCH_LOAD_START_NEW = """#if defined(_WIN32) && !defined(HULK_XEX_STATIC_BUILTIN)
// Optional development loader. The shipped Hulk target compiles this path out.
bool Load(const std::filesystem::path& dll) {"""

DISPATCH_DLL_IMAGE_OLD = """    auto* hi = reinterpret_cast<const uint32_t*>(GetProcAddress(m, "PPCCodeEnd"));
    auto* entry = reinterpret_cast<const uint32_t*>(GetProcAddress(m, "PPCEntryPoint"));"""
DISPATCH_DLL_IMAGE_NEW = """    auto* hi = reinterpret_cast<const uint32_t*>(GetProcAddress(m, "PPCCodeEnd"));
    auto* image_lo = reinterpret_cast<const uint32_t*>(GetProcAddress(m, "PPCImageBase"));
    auto* image_hi = reinterpret_cast<const uint32_t*>(GetProcAddress(m, "PPCImageEnd"));
    auto* entry = reinterpret_cast<const uint32_t*>(GetProcAddress(m, "PPCEntryPoint"));"""

DISPATCH_DLL_VALIDATE_OLD = """    if (!g_mappings || !g_import_list || !lo || !hi || !entry || !g_bodies || !g_exact || !g_symbols) return false;"""
DISPATCH_DLL_VALIDATE_NEW = """    if (!g_mappings || !g_import_list || !lo || !hi || !image_lo || !image_hi ||
        !entry || !g_bodies || !g_exact || !g_symbols) return false;"""

LOAD_FUNCTION_OLD = """    g_lo = *lo;
    g_hi = *hi;
    g_entry = *entry;
    return true;
}
#endif

uint32_t EntryPoint()"""
LOAD_FUNCTION_NEW = """    g_lo = *lo;
    g_hi = *hi;
    g_image_lo = *image_lo;
    g_image_hi = *image_hi;
    g_entry = *entry;
    if (g_image_hi <= g_image_lo || g_lo < g_image_lo || g_hi > g_image_hi ||
        g_hi <= g_lo || g_entry < g_lo || g_entry >= g_hi)
        return false;
    return true;
}
#endif

#if defined(_WIN32) && defined(HULK_XEX_STATIC_BUILTIN)
// The generated PPC tables and bodies are part of this executable. Bind the
// exact link-time symbols; no LoadLibrary/GetProcAddress or sidecar game DLL.
bool LoadBuiltin() {
    g_mappings = PPCFuncMappings;
    g_import_list = PPCImports;
    g_bodies = PPCBodies;
    g_exact = PPCExactCallees;
    g_symbols = PPCSymbols;
    g_lo = PPCCodeBase;
    g_hi = PPCCodeEnd;
    g_image_lo = PPCImageBase;
    g_image_hi = PPCImageEnd;
    g_entry = PPCEntryPoint;
    if (!g_mappings[0].host || g_image_hi <= g_image_lo ||
        g_lo < g_image_lo || g_hi > g_image_hi || g_hi <= g_lo ||
        (g_lo & 3u) || (g_hi & 3u) ||
        g_entry < g_lo || g_entry >= g_hi || (g_entry & 3u))
        return false;
#ifdef IMAGE_LAYOUT_KEYS
    if (!TakeLayout(PPCLayout)) return false;
#endif
    return true;
}
#endif

uint32_t EntryPoint()"""

DISPATCH_ACCESSORS_TAIL_OLD = """uint32_t EntryPoint() { return g_entry; }
bool InCode(uint32_t va)"""
DISPATCH_ACCESSORS_TAIL_NEW = """uint32_t EntryPoint() { return g_entry; }
uint32_t ImageBase() { return g_image_lo; }
uint32_t ImageEnd() { return g_image_hi; }
bool InCode(uint32_t va)"""

DISPATCH_INIT_OLD = """#ifndef _WIN32
    g_lo = PPCCodeBase;
    g_hi = PPCCodeEnd;
#ifdef IMAGE_LAYOUT_KEYS"""
DISPATCH_INIT_NEW = """#ifndef _WIN32
    g_lo = PPCCodeBase;
    g_hi = PPCCodeEnd;
    g_image_lo = PPCImageBase;
    g_image_hi = PPCImageEnd;
    if (g_image_hi <= g_image_lo || g_lo < g_image_lo ||
        g_hi > g_image_hi || g_hi <= g_lo)
        std::abort();
#ifdef IMAGE_LAYOUT_KEYS"""

DISPATCH_HEADER_ACCESSORS_OLD = """uint32_t EntryPoint();
bool InCode(uint32_t va);"""
DISPATCH_HEADER_ACCESSORS_NEW = """uint32_t EntryPoint();
uint32_t ImageBase();
uint32_t ImageEnd();
bool InCode(uint32_t va);"""

BOOT_IMAGE_ANCHOR = """    const xex::Image& img = g_image;
    if (img.entry != dispatch::EntryPoint())"""
BOOT_IMAGE_NEW = """    const xex::Image& img = g_image;
    const uint64_t image_end = uint64_t(img.base) + img.memory.size();
    if (img.memory.empty() || image_end > 0xFFFFFFFFull ||
        img.base != dispatch::ImageBase() ||
        uint32_t(image_end) != dispatch::ImageEnd()) {
        LOGE("boot: %s image range %08X..%08X does not match compiled USA image %08X..%08X",
             xex_name.c_str(), img.base, uint32_t(image_end),
             dispatch::ImageBase(), dispatch::ImageEnd());
        return false;
    }
    if (img.entry != dispatch::EntryPoint())"""
BOOT_IMAGE_ALREADY = "does not match compiled USA image"

PPC_OPS_BRANCH_OLD = "#ifdef PPC_GAME_CODE"
PPC_OPS_BRANCH_NEW = """#ifdef HULK_XEX_STATIC_BUILTIN
#define PPC_HOST_API
#define PPC_HOST_EXPORT
#define PPC_WEAK_FUNC(name, impl) __pragma(comment(linker, "/alternatename:" #name "=" #impl))
#elif defined(PPC_GAME_CODE)"""

GAME_CODE_HOOK_EXPORTS_OLD = '#include "hook_exports.h"  // exports the [[hook]] functions the DLL imports'
GAME_CODE_HOOK_EXPORTS_NEW = """#ifndef HULK_XEX_STATIC_BUILTIN
#include "hook_exports.h"  // exports the [[hook]] functions the DLL imports
#endif"""

GAME_CODE_START = "bool PrepareGameCode(const GameFiles& game) {"
GAME_CODE_END = "\n}\n\n}  // namespace app"
GAME_CODE_STATIC = """bool PrepareGameCode(const GameFiles& game) {
#ifdef HULK_XEX_STATIC_BUILTIN
    // The USA image is embedded as a validated memory image resource. This
    // path never opens or hashes a separate default.xex file at run time.
    (void)game;
    if (!dispatch::LoadBuiltin()) {
        LOGE("Game code: static USA PPC tables or guest image bounds are invalid");
        return false;
    }
    LOGR("Game code: authenticated USA PPC image linked into the executable");
    return true;
#else
"""

CMAKE_COMPILER_ALL_OLD = "add_custom_target(compiler_files ALL"
CMAKE_COMPILER_ALL_NEW = "add_custom_target(compiler_files"
CMAKE_BYPRODUCTS_OLD = """${GEN}/hook_exports.h ${GEN}/exports.def ${GEN}/imports.def ${GEN}/code.lib ${GEN}/overrides.txt"""
CMAKE_BYPRODUCTS_NEW = """${GEN}/hook_exports.h ${GEN}/exports.def ${GEN}/imports.def ${GEN}/overrides.txt"""
CMAKE_CODELIB_COMMAND = """        COMMAND ${XEX_LLVM_BIN}/lld-link.exe /lib /machine:x64 /def:${GEN}/imports.def /out:${GEN}/code.lib
"""
CMAKE_EXE_OLD = """    add_executable(${target} WIN32 ${XEX_RUNTIME_SOURCES} ${XEX_HOST_SOURCES} ${GAME_SOURCES} ${XEX_IMGUI_SOURCES}
        ${GEN}/image_sha1.cpp ${GEN}/host_bodies.cpp)"""
CMAKE_EXE_NEW = """    # Static guest functions are defined by GEN_SOURCES. host_bodies.cpp contains
    # DLL-mode __imp__sub_* trampolines and would define every body a second time.
    add_executable(${target} WIN32 ${XEX_RUNTIME_SOURCES} ${XEX_HOST_SOURCES} ${GAME_SOURCES}
        ${GEN_SOURCES} ${GEN}/image_sha1.cpp)"""
CMAKE_GENERATED_OLD = """    set_source_files_properties(${GEN}/host_bodies.cpp ${GEN}/image_sha1.cpp PROPERTIES GENERATED TRUE)"""
CMAKE_GENERATED_NEW = """    set_source_files_properties(${GEN}/host_bodies.cpp ${GEN}/image_sha1.cpp ${GEN_SOURCES} PROPERTIES GENERATED TRUE)
    # The original PPC translation units are compiled into the host EXE using
    # the SDK's freestanding ABI and SSSE3/SSE4.1 operations emitted for PPC VMX.
    # These apply only to generated guest sources; AVX and AVX2 stay disabled.
    set_source_files_properties(${GEN_SOURCES} PROPERTIES
        INCLUDE_DIRECTORIES "${XEX_SDK_DIR}/runtime/cpu/freestanding"
        COMPILE_DEFINITIONS HULK_XEX_STATIC_BUILTIN
        COMPILE_OPTIONS "-fms-compatibility-version=19.40;-O2;-march=x86-64;-mssse3;-msse4.1;-mno-avx;-mno-avx2;-ffp-contract=off;-fno-math-errno;-mno-stack-arg-probe;-fno-strict-aliasing;-nostdinc;-nostdinc++;-w;-mllvm;-inline-threshold=500")"""
CMAKE_DEPENDENCY_OLD = "    add_dependencies(${target} recompile_${target} compiler_files)"
CMAKE_DEPENDENCY_NEW = "    add_dependencies(${target} recompile_${target})"
CMAKE_EXPORTS_OLD = "    set_target_properties(${target} PROPERTIES ENABLE_EXPORTS ON ARCHIVE_OUTPUT_DIRECTORY ${XEX_COMPILER_DIR})"
CMAKE_DEFINES_OLD = "    target_compile_definitions(${target} PRIVATE UNICODE _UNICODE _CRT_SECURE_NO_WARNINGS IMGUI_IMPL_VULKAN_NO_PROTOTYPES)"
CMAKE_DEFINES_NEW = "    target_compile_definitions(${target} PRIVATE UNICODE _UNICODE _CRT_SECURE_NO_WARNINGS HULK_XEX_STATIC_BUILTIN)"
CMAKE_CODELIB_LINK = "    target_link_libraries(${target} PRIVATE ${GEN}/code.lib delayimp)"
CMAKE_LINK_OPTIONS_OLD = "    target_link_options(${target} PRIVATE -fuse-ld=lld -g -Wl,/delayload:${target}.dll)"
CMAKE_LINK_OPTIONS_NEW = "    target_link_options(${target} PRIVATE -fuse-ld=lld -g -Wl,/opt:noicf)"
CMAKE_IMGUI_DECLARE_OLD = "FetchContent_Declare(imgui GIT_REPOSITORY https://github.com/ocornut/imgui.git GIT_TAG v1.91.0 GIT_SHALLOW TRUE)\n"
CMAKE_IMGUI_AVAILABLE_OLD = "FetchContent_MakeAvailable(tomlplusplus imgui SDL3 ffmpeg vulkan_headers dxc)"
CMAKE_IMGUI_SOURCES_OLD = """set(XEX_IMGUI_SOURCES
    ${imgui_SOURCE_DIR}/imgui.cpp
    ${imgui_SOURCE_DIR}/imgui_draw.cpp
    ${imgui_SOURCE_DIR}/imgui_tables.cpp
    ${imgui_SOURCE_DIR}/imgui_widgets.cpp
    ${imgui_SOURCE_DIR}/backends/imgui_impl_win32.cpp
    ${imgui_SOURCE_DIR}/backends/imgui_impl_dx11.cpp
    ${imgui_SOURCE_DIR}/backends/imgui_impl_dx12.cpp
    ${imgui_SOURCE_DIR}/backends/imgui_impl_vulkan.cpp)"""
CMAKE_IMGUI_INCLUDE_OLD = "    target_include_directories(${target} SYSTEM PRIVATE ${imgui_SOURCE_DIR})\n"

MAIN_IMGUI_INCLUDES_OLD = "#include <imgui.h>\n#include <backends/imgui_impl_win32.h>\n"
MAIN_IMGUI_EXTERN_OLD = "extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND, UINT, WPARAM, LPARAM);\n"
MAIN_IMGUI_WNDPROC_OLD = """    {
        std::lock_guard lock(UiLock());
        if (ImGui::GetCurrentContext() && ImGui_ImplWin32_WndProcHandler(hwnd, msg, wp, lp)) return 1;
    }
"""
MAIN_IMGUI_INIT_OLD = """    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard | ImGuiConfigFlags_NavEnableGamepad;
    ImGui_ImplWin32_Init(app::g_hwnd);

"""

CMAKE_RUNTIME_GLOB_OLD = "file(GLOB XEX_RUNTIME_SOURCES CONFIGURE_DEPENDS ${XEX_SDK_DIR}/runtime/*/*.cpp)"
CMAKE_RUNTIME_GLOB_NEW = """file(GLOB XEX_RUNTIME_SOURCES CONFIGURE_DEPENDS ${XEX_SDK_DIR}/runtime/*/*.cpp)
# The EoR Diligent/Vulkan host is the only renderer. Retain only the SDK's
# CPU-side shader translator and Xenos format metadata used by source capture.
list(FILTER XEX_RUNTIME_SOURCES EXCLUDE REGEX
    "/runtime/gpu/.*\\.cpp$")
list(APPEND XEX_RUNTIME_SOURCES
    "${XEX_SDK_DIR}/runtime/gpu/shader_object.cpp"
    "${XEX_SDK_DIR}/runtime/gpu/shaders.cpp"
    "${XEX_SDK_DIR}/runtime/gpu/xenos_format.cpp")
"""
SETTINGS_GPU_INCLUDE_OLD = '#include "gpu/backend.h"\n'
SETTINGS_DEFAULT_RENDERER_OLD = """Renderer DefaultRenderer() {
    if (OnWine() && gpu::Supported(Renderer::Vulkan)) return Renderer::Vulkan;
    return gpu::Supported(Renderer::D3D12) ? Renderer::D3D12 : Renderer::D3D11;
}"""
SETTINGS_DEFAULT_RENDERER_NEW = """Renderer DefaultRenderer() {
    // Direct NativePC uses the independent EoR host as its only renderer.
    return Renderer::Vulkan;
}"""
SETTINGS_LOAD_RENDERER_OLD = """    std::string renderer = t["renderer"].value_or(std::string(kRenderers[uint32_t(s.renderer)]));
    for (uint32_t i = 0; i < 3; i++)
        if (renderer == kRenderers[i]) s.renderer = Renderer(i);"""
SETTINGS_LOAD_RENDERER_NEW = """    // Ignore legacy renderer selections; only the native EoR Vulkan host is linked.
    s.renderer = Renderer::Vulkan;"""

CMAKE_DLL_BLOCK_MARKER = "# Without a C runtime: the executable passes on what the code calls."

def _replace_once(source: str, old: str, new: str, label: str) -> str:
    count = source.count(old)
    if count != 1:
        raise ValueError(f"Pinned {label} anchor mismatch (found {count}, expected 1)")
    return source.replace(old, new, 1)

def patch_header(source: str) -> str:
    modern_load = "bool Load(const std::filesystem::path& dll);  // the game code DLL"
    builtin_load = "bool LoadBuiltin();  // generated PPC code linked into this executable"
    static_body = """#if defined(HULK_XEX_STATIC_BUILTIN)
bool LoadBuiltin();                          // generated PPC code linked into this executable
#else
bool Load(const std::filesystem::path& dll);  // optional development DLL loader
#endif"""
    unguarded_pair = modern_load + "\n" + builtin_load

    if static_body not in source:
        if source.count(unguarded_pair) == 1:
            source = source.replace(unguarded_pair, static_body, 1)
        elif source.count(modern_load) == 1:
            source = _replace_once(
                source, modern_load, static_body,
                "dispatch.h current upstream static/DLL loader selection")
        else:
            source = _replace_once(
                source, DISPATCH_DECL_OLD, DISPATCH_DECL_NEW, "dispatch.h")

    if source.count(DISPATCH_HEADER_ACCESSORS_NEW) == 1:
        return source
    return _replace_once(
        source, DISPATCH_HEADER_ACCESSORS_OLD,
        DISPATCH_HEADER_ACCESSORS_NEW, "dispatch.h image accessors")


def patch_dispatch_current(source: str) -> str:
    source = _replace_once(source,
        "uint32_t g_lo = 0;\nuint32_t g_hi = 0;\n",
        "uint32_t g_lo = 0;\nuint32_t g_hi = 0;\nuint32_t g_image_lo = 0;\nuint32_t g_image_hi = 0;\n",
        "dispatch.cpp current image bounds")
    load_comment = ("// the game code DLL and its tables; data comes by name, as the delay loaded imports carry only functions\n"
                    "bool Load(const std::filesystem::path& dll) {")
    source = _replace_once(source, load_comment,
        "#if defined(_WIN32) && !defined(HULK_XEX_STATIC_BUILTIN)\n" + load_comment,
        "dispatch.cpp current DLL loader guard")
    source = _replace_once(source,
        '    auto* hi = reinterpret_cast<const uint32_t*>(GetProcAddress(m, "PPCCodeEnd"));\n',
        '    auto* hi = reinterpret_cast<const uint32_t*>(GetProcAddress(m, "PPCCodeEnd"));\n'
        '    auto* image_lo = reinterpret_cast<const uint32_t*>(GetProcAddress(m, "PPCImageBase"));\n'
        '    auto* image_hi = reinterpret_cast<const uint32_t*>(GetProcAddress(m, "PPCImageEnd"));\n',
        "dispatch.cpp current image export lookup")
    source = _replace_once(source,
        "    if (!g_mappings || !g_import_list || !lo || !hi || !entry || !g_bodies || !g_exact || !g_symbols) return false;",
        "    if (!g_mappings || !g_import_list || !lo || !hi || !image_lo || !image_hi || !entry || !g_bodies || !g_exact || !g_symbols) return false;",
        "dispatch.cpp current image export validation")
    source = _replace_once(source,
        "    g_lo = *lo;\n    g_hi = *hi;\n    g_entry = *entry;\n    return true;\n}\n\nuint32_t EntryPoint()",
        """    g_lo = *lo;
    g_hi = *hi;
    g_image_lo = *image_lo;
    g_image_hi = *image_hi;
    g_entry = *entry;
    if (g_image_hi <= g_image_lo || g_lo < g_image_lo || g_hi > g_image_hi ||
        g_hi <= g_lo || (g_lo & 3u) || (g_hi & 3u) ||
        g_entry < g_lo || g_entry >= g_hi || (g_entry & 3u))
        return false;
    return true;
}
#endif

#if defined(_WIN32) && defined(HULK_XEX_STATIC_BUILTIN)
bool LoadBuiltin() {
    g_mappings = PPCFuncMappings;
    g_import_list = PPCImports;
    g_bodies = PPCBodies;
    g_exact = PPCExactCallees;
    g_symbols = PPCSymbols;
    g_resume_points = PPCResumePoints;
    g_resume_count = 0;
    g_lo = PPCCodeBase;
    g_hi = PPCCodeEnd;
    g_image_lo = PPCImageBase;
    g_image_hi = PPCImageEnd;
    g_entry = PPCEntryPoint;
    if (!g_mappings[0].host || !g_import_list || !g_bodies || !g_exact ||
        !g_symbols || !g_resume_points || g_image_hi <= g_image_lo ||
        g_lo < g_image_lo || g_hi > g_image_hi || g_hi <= g_lo ||
        (g_lo & 3u) || (g_hi & 3u) ||
        g_entry < g_lo || g_entry >= g_hi || (g_entry & 3u))
        return false;
    while (g_resume_points[g_resume_count].at) g_resume_count++;
#ifdef IMAGE_LAYOUT_KEYS
    if (!TakeLayout(PPCLayout)) return false;
#endif
    return true;
}
#endif

uint32_t EntryPoint()""",
        "dispatch.cpp current static builtin loader")
    source = _replace_once(source,
        "uint32_t EntryPoint() { return g_entry; }\nbool InCode(uint32_t va)",
        "uint32_t EntryPoint() { return g_entry; }\nuint32_t ImageBase() { return g_image_lo; }\nuint32_t ImageEnd() { return g_image_hi; }\nbool InCode(uint32_t va)",
        "dispatch.cpp current image accessors")
    return source


def patch_dispatch(source: str) -> str:
    if "bool LoadBuiltin()" in source:
        required = (
            "#if defined(_WIN32) && !defined(HULK_XEX_STATIC_BUILTIN)",
            "#if defined(_WIN32) && defined(HULK_XEX_STATIC_BUILTIN)",
            "g_mappings = PPCFuncMappings;",
            "g_import_list = PPCImports;",
            "g_bodies = PPCBodies;",
            "g_exact = PPCExactCallees;",
            "g_symbols = PPCSymbols;",
            "g_image_lo = PPCImageBase;",
            "g_image_hi = PPCImageEnd;",
            "g_hi > g_image_hi",
            "g_entry < g_lo",
            'GetProcAddress(m, "PPCImageBase")',
            'GetProcAddress(m, "PPCImageEnd")',
            "uint32_t ImageBase() { return g_image_lo; }",
            "uint32_t ImageEnd() { return g_image_hi; }",
        )
        resume_table_valid = (
            "g_resume_points" not in source or
            "g_resume_points = PPCResumePoints;" in source
        )
        if all(token in source for token in required) and resume_table_valid:
            return source
        raise ValueError("A partial or conflicting dispatch.cpp static-image patch already exists")
    if "g_resume_points = reinterpret_cast<const PPCResumePoint*>" in source and \
       "bool Load(const std::filesystem::path& dll)" in source:
        return patch_dispatch_current(source)
    source = _replace_once(source, DISPATCH_GLOBALS_OLD, DISPATCH_GLOBALS_NEW, "dispatch.cpp image state")
    source = _replace_once(source, DISPATCH_LOAD_START_OLD, DISPATCH_LOAD_START_NEW, "dispatch.cpp DLL-loader guard")
    source = _replace_once(source, DISPATCH_DLL_IMAGE_OLD, DISPATCH_DLL_IMAGE_NEW, "dispatch.cpp DLL image exports")
    source = _replace_once(source, DISPATCH_DLL_VALIDATE_OLD, DISPATCH_DLL_VALIDATE_NEW, "dispatch.cpp DLL image validation")
    source = _replace_once(source, LOAD_FUNCTION_OLD, LOAD_FUNCTION_NEW, "dispatch.cpp static builtin binding")
    source = _replace_once(source, DISPATCH_ACCESSORS_TAIL_OLD, DISPATCH_ACCESSORS_TAIL_NEW, "dispatch.cpp image accessors")
    return _replace_once(source, DISPATCH_INIT_OLD, DISPATCH_INIT_NEW, "dispatch.cpp linked image state")


def patch_boot(source: str) -> str:
    if BOOT_IMAGE_ALREADY in source:
        required = (
            '#include "xex/package.h"\n#ifdef HULK_XEX_STATIC_BUILTIN\n#include "hulk_builtin_guest_image.h"\n#endif',
            '#ifdef HULK_XEX_STATIC_BUILTIN\n    if (!update.empty()) {',
            'boot: static USA image does not accept a runtime XEXP update',
            "hulk::xexrecomp::LoadBuiltinGuestImage(g_image, err)",
            '#else\n    if (!g_image.Load(xex, err)) {',
            '#endif\n    const xex::Image& img = g_image;',
            "const uint64_t image_end = uint64_t(img.base) + img.memory.size();",
            "img.memory.empty()",
            "image_end > 0xFFFFFFFFull",
            "dispatch::ImageBase()",
            "dispatch::ImageEnd()",
            "uint32_t(image_end) != dispatch::ImageEnd()",
            "boot: %s image range",
        )
        if all(token in source for token in required):
            return source
        raise ValueError("A partial or conflicting kernel boot embedded-image patch already exists")
    source = _replace_once(source, '#include "xex/package.h"',
        '#include "xex/package.h"\n#ifdef HULK_XEX_STATIC_BUILTIN\n#include "hulk_builtin_guest_image.h"\n#endif',
        "kernel/boot.cpp embedded image include")
    start = source.find("    if (!g_image.Load(xex, err)) {")
    end = source.find("    const xex::Image& img = g_image;", start)
    if start < 0 or end < 0 or source.find("    if (!g_image.Load(xex, err)) {", start + 1) >= 0:
        raise ValueError("Pinned kernel/boot.cpp XEX load block mismatch")
    old_block = source[start:end]
    new_block = """#ifdef HULK_XEX_STATIC_BUILTIN
    if (!update.empty()) {
        LOGE("boot: static USA image does not accept a runtime XEXP update");
        return false;
    }
    if (!hulk::xexrecomp::LoadBuiltinGuestImage(g_image, err)) {
        LOGE("boot: embedded USA image: %s", err.c_str());
        return false;
    }
#else
""" + old_block + """#endif
"""
    source = source[:start] + new_block + source[end:]
    return _replace_once(source, BOOT_IMAGE_ANCHOR, BOOT_IMAGE_NEW,
                         "kernel/boot.cpp compiled image range")

def patch_game_files(source: str) -> str:
    source = source.replace("\r\n", "\n").replace("\r", "\n")
    marker = "LocateOrSelectGameData("
    if marker in source:
        required = (
            "#ifdef HULK_XEX_STATIC_BUILTIN",
            '#include "assets_locator.h"',
            '#include "eor_native_archive_source.h"',
            'hulk::assets::LocateOrSelectGameData(',
            'rex::cvar::Query<std::string>("game_data_root")',
            'FindPinnedUsaIndex(candidate).has_value()',
            'app::ExeDir() / kGame.settings',
            "game = {*game_root, {}, {}, nullptr};",
            "incredible_hulk.exe",
        )
        if all(token in source for token in required):
            return source
        raise ValueError("A partial or conflicting game_files.cpp USA data-root locator patch already exists")
    source = _replace_once(
        source, '#include "app/app.h"\n',
        '#include "assets_locator.h"\n#include "eor_native_archive_source.h"\n#include <rex/cvar.h>\n#include "app/app.h"\n',
        "app/game_files.cpp authenticated NativePC asset locator dependencies")
    signature = "bool FindGame(GameFiles& game) {"
    end_marker = "\n}\n\n}  // namespace app"
    start = source.find(signature)
    end = source.find(end_marker, start)
    if start < 0 or end < 0 or source.count(signature) != 1:
        raise ValueError("Pinned game_files.cpp FindGame anchor mismatch")
    original = source[start:end + 2]
    body = original[len(signature):-2]
    static = """bool FindGame(GameFiles& game) {
#ifdef HULK_XEX_STATIC_BUILTIN
    const auto game_root = hulk::assets::LocateOrSelectGameData(
        fs::u8path(rex::cvar::Query<std::string>("game_data_root")),
        FindFolder("assets"),
        app::ExeDir() / kGame.settings,
        hulk::assets::AssetDiscoveryServices{
            [](std::string_view name, std::string_view value) {
                return rex::cvar::SetFlagByName(name, value);
            },
            [](bool warning, std::string_view message) {
                const int size = static_cast<int>(message.size());
                if (warning) LOGW("[HULK/ASSETS] %.*s", size, message.data());
                else LOGR("[HULK/ASSETS] %.*s", size, message.data());
            },
            [](const fs::path& candidate) {
                return hulk::eor::source::FindPinnedUsaIndex(candidate).has_value();
            }});
    if (!game_root) {
        LOGE("Game: original USA data root was not verified or selected");
        return false;
    }
    // The USA XEX is authenticated and embedded in this EXE. Only the
    // external DATA/ARC/IND root is resolved here; no loose XEX is opened.
    game = {*game_root, {}, {}, nullptr};
    LOGR("Game: USA guest image is embedded in incredible_hulk.exe; game data from %s",
         game.dir.string().c_str());
    return true;
#else
""" + body + """
#endif
}"""
    return source[:start] + static + source[end + 2:]
def patch_ppc_ops(source: str) -> str:
    if "HULK_XEX_STATIC_BUILTIN" in source:
        if "#define PPC_HOST_API\n#define PPC_HOST_EXPORT" in source and "PPC_WEAK_FUNC(name, impl)" in source:
            return source
        raise ValueError("A partial or conflicting ppc_ops.h static ABI patch already exists")
    return _replace_once(source, PPC_OPS_BRANCH_OLD, PPC_OPS_BRANCH_NEW, "ppc_ops.h import/export ABI")

def patch_game_code(source: str) -> str:
    if "dispatch::LoadBuiltin()" in source:
        required = (
            "(void)game;",
            "dispatch::LoadBuiltin()",
            "#ifndef HULK_XEX_STATIC_BUILTIN\n#include \"hook_exports.h\"",
        )
        static_path = source.split("#else", 1)[0]
        if "Sha1(game.xex)" in static_path:
            raise ValueError("Static embedded-image startup still reads an external XEX")
        if all(token in source for token in required):
            return source
        raise ValueError("A partial or conflicting game_code.cpp static startup patch already exists")
    source = _replace_once(source, GAME_CODE_HOOK_EXPORTS_OLD,
                           GAME_CODE_HOOK_EXPORTS_NEW, "game_code.cpp DLL hook exports")
    start = source.find(GAME_CODE_START)
    if start < 0 or source.count(GAME_CODE_START) != 1:
        raise ValueError("Pinned game_code.cpp PrepareGameCode anchor mismatch")
    end = source.find(GAME_CODE_END, start)
    if end < 0:
        raise ValueError("Pinned game_code.cpp PrepareGameCode end anchor mismatch")
    old_function = source[start:end + 2]
    body = old_function[len(GAME_CODE_START):-1]
    new_function = GAME_CODE_STATIC + body + "#endif\n}"
    return source[:start] + new_function + source[end + 2:]

def patch_cmake(source: str) -> str:
    source = source.replace("\r\n", "\n").replace("\r", "\n")
    if "HULK_XEX_STATIC_BUILTIN" in source:
        required = (
            "${GEN_SOURCES} ${GEN}/image_sha1.cpp",
            "-march=x86-64",
            "-mssse3",
            "-msse4.1",
            "-mno-avx",
            "-mno-avx2",
            "-mllvm;-inline-threshold=500",
            'set_source_files_properties(${GEN_SOURCES} PROPERTIES\n        INCLUDE_DIRECTORIES "${XEX_SDK_DIR}/runtime/cpu/freestanding"\n        COMPILE_DEFINITIONS HULK_XEX_STATIC_BUILTIN',
            "add_dependencies(${target} recompile_${target})",
            'list(FILTER XEX_RUNTIME_SOURCES EXCLUDE REGEX',
            '"/runtime/gpu/.*\\.cpp$"',
            'runtime/gpu/shader_object.cpp',
            'runtime/gpu/shaders.cpp',
            'runtime/gpu/xenos_format.cpp',
        )
        executable_start = source.find("    add_executable(${target} WIN32")
        executable_end = source.find("\n    add_dependencies(${target} recompile_${target})", executable_start)
        executable_sources = source[executable_start:executable_end] if executable_start >= 0 and executable_end > executable_start else ""
        if (all(token in source for token in required) and
            "${GEN_SOURCES}" in executable_sources and
            "${GEN}/image_sha1.cpp" in executable_sources and
            "${GEN}/host_bodies.cpp" not in executable_sources and
            "${XEX_IMGUI_SOURCES}" not in executable_sources and
            "target_include_directories(${target} SYSTEM PRIVATE ${XEX_SDK_DIR}/runtime/cpu/freestanding)" not in source and
            "compiler_files ALL" not in source and
            "ENABLE_EXPORTS ON" not in source and
            "delayimp" not in source and
            "add_library(${target}_code SHARED" not in source and
            "${GEN}/code.lib" not in source and
            "/delayload:${target}.dll" not in source and
            "imgui" not in source.lower()):
            return source
        raise ValueError("A partial or conflicting XexRecomp.cmake static-link patch already exists")
    if source.count("function(add_xex_image target xex config partitions game_dir)") != 1:
        raise ValueError("Pinned XexRecomp.cmake add_xex_image anchor mismatch")
    source = _replace_once(source, CMAKE_IMGUI_DECLARE_OLD, "", "ImGui FetchContent declaration")
    source = _replace_once(source, CMAKE_IMGUI_AVAILABLE_OLD,
                           "FetchContent_MakeAvailable(tomlplusplus SDL3 ffmpeg vulkan_headers dxc)",
                           "ImGui FetchContent population")
    source = _replace_once(source, CMAKE_IMGUI_SOURCES_OLD, "", "ImGui source list")
    source = _replace_once(source, CMAKE_IMGUI_INCLUDE_OLD, "", "ImGui include directory")
    source = _replace_once(source, CMAKE_RUNTIME_GLOB_OLD, CMAKE_RUNTIME_GLOB_NEW,
                           "NativePC EoR-only runtime source selection")
    source = _replace_once(source, CMAKE_COMPILER_ALL_OLD, CMAKE_COMPILER_ALL_NEW, "compiler_files target")
    source = _replace_once(source, CMAKE_BYPRODUCTS_OLD, CMAKE_BYPRODUCTS_NEW, "code.lib byproduct")
    source = _replace_once(source, CMAKE_CODELIB_COMMAND, "", "code.lib import-library command")
    source = _replace_once(source, CMAKE_GENERATED_OLD, CMAKE_GENERATED_NEW, "generated-source list")
    source = _replace_once(source, CMAKE_EXE_OLD, CMAKE_EXE_NEW, "single-executable sources")
    source = _replace_once(source, CMAKE_DEPENDENCY_OLD, CMAKE_DEPENDENCY_NEW, "host build dependencies")
    source = _replace_once(source, CMAKE_EXPORTS_OLD, "", "executable import-library setting")
    source = _replace_once(source, CMAKE_DEFINES_OLD, CMAKE_DEFINES_NEW, "static guest ABI define")
    source = _replace_once(source, CMAKE_CODELIB_LINK, "", "code.lib/delayimp link")
    source = _replace_once(source, CMAKE_LINK_OPTIONS_OLD, CMAKE_LINK_OPTIONS_NEW, "delay-load linker option")
    start = source.find(CMAKE_DLL_BLOCK_MARKER)
    if start < 0:
        # Legacy fixture compatibility; current upstream capitalized this comment.
        start = source.find("    # without a C runtime: the executable passes on what the code calls.")
    end = source.find("\nendfunction()", start) if start >= 0 else -1
    if start < 0 or end < 0 or source.find(CMAKE_DLL_BLOCK_MARKER, start + 1) >= 0:
        raise ValueError("Pinned XexRecomp.cmake generated-DLL target block mismatch")
    source = source[:start] + source[end:]
    if "add_library(${target}_code SHARED" in source or "${GEN}/code.lib" in source:
        raise ValueError("XexRecomp.cmake still contains a generated game-code DLL target")
    return source

def patch_settings(source: str) -> str:
    if "s.renderer = Renderer::Vulkan;" in source:
        if ('#include "gpu/backend.h"' not in source and
            "gpu::Supported(" not in source and
            "return Renderer::Vulkan;" in source):
            return source
        raise ValueError("A partial or conflicting NativePC Vulkan-only settings patch already exists")
    source = _replace_once(
        source, SETTINGS_GPU_INCLUDE_OLD, "", "app/settings.cpp SDK GPU include")
    source = _replace_once(
        source, SETTINGS_DEFAULT_RENDERER_OLD, SETTINGS_DEFAULT_RENDERER_NEW,
        "app/settings.cpp NativePC renderer default")
    return _replace_once(
        source, SETTINGS_LOAD_RENDERER_OLD, SETTINGS_LOAD_RENDERER_NEW,
        "app/settings.cpp NativePC renderer selection")


def patch_main(source: str) -> str:
    source = source.replace("\r\n", "\n").replace("\r", "\n")
    if "ImGui" not in source and "imgui" not in source:
        if "input::NoteKey(msg, wp, lp);" in source and "kGame.message" in source and "kGame.window" in source:
            return source
        raise ValueError("Native Win32 message/input path is incomplete after ImGui removal")
    anchors = (
        ("ImGui includes", MAIN_IMGUI_INCLUDES_OLD),
        ("ImGui WndProc declaration", MAIN_IMGUI_EXTERN_OLD),
        ("ImGui WndProc dispatch", MAIN_IMGUI_WNDPROC_OLD),
        ("ImGui context startup", MAIN_IMGUI_INIT_OLD),
    )
    mismatches = [name for name, token in anchors if source.count(token) != 1]
    if mismatches:
        raise ValueError("Pinned app/main.cpp anchor mismatch: " + ", ".join(mismatches))
    source = _replace_once(source, MAIN_IMGUI_INCLUDES_OLD, "", "app/main.cpp ImGui includes")
    source = _replace_once(source, MAIN_IMGUI_EXTERN_OLD, "", "app/main.cpp ImGui WndProc declaration")
    source = _replace_once(source, MAIN_IMGUI_WNDPROC_OLD, "", "app/main.cpp ImGui WndProc dispatch")
    source = _replace_once(source, MAIN_IMGUI_INIT_OLD, "", "app/main.cpp ImGui context startup")
    if "ImGui" in source or "imgui" in source:
        raise ValueError("app/main.cpp still references the removed ImGui runtime")
    if "input::NoteKey(msg, wp, lp);" not in source or "kGame.message" not in source or "kGame.window" not in source:
        raise ValueError("Native Win32 message/input path changed during ImGui removal")
    return source


def patch_sdk(root: Path) -> None:
    paths = {
        "dispatch.cpp": root / "runtime" / "cpu" / "dispatch.cpp",
        "dispatch.h": root / "runtime" / "cpu" / "dispatch.h",
        "ppc_ops.h": root / "runtime" / "cpu" / "ppc_ops.h",
        "game_code.cpp": root / "runtime" / "app" / "game_code.cpp",
        "boot.cpp": root / "runtime" / "kernel" / "boot.cpp",
        "game_files.cpp": root / "runtime" / "app" / "game_files.cpp",
        "settings.cpp": root / "runtime" / "app" / "settings.cpp",
        "main.cpp": root / "runtime" / "app" / "main.cpp",
        "XexRecomp.cmake": root / "cmake" / "XexRecomp.cmake",
    }
    for name, path in paths.items():
        if not path.is_file():
            raise ValueError(f"Pinned XEXRecomp source is missing: {name}")
    old = {name: path.read_text(encoding="utf-8") for name, path in paths.items()}
    new = {
        "dispatch.cpp": patch_dispatch(old["dispatch.cpp"]),
        "dispatch.h": patch_header(old["dispatch.h"]),
        "ppc_ops.h": patch_ppc_ops(old["ppc_ops.h"]),
        "game_code.cpp": patch_game_code(old["game_code.cpp"]),
        "boot.cpp": patch_boot(old["boot.cpp"]),
        "game_files.cpp": patch_game_files(old["game_files.cpp"]),
        "settings.cpp": patch_settings(old["settings.cpp"]),
        "main.cpp": patch_main(old["main.cpp"]),
        "XexRecomp.cmake": patch_cmake(old["XexRecomp.cmake"]),
    }
    for name, path in paths.items():
        if new[name] != old[name]:
            path.write_text(new[name], encoding="utf-8", newline="\n")

def main() -> int:
    if len(sys.argv) != 2:
        print("usage: patch_sdk_static_dispatch.py SDK_ROOT", file=sys.stderr)
        return 2
    try:
        patch_sdk(Path(sys.argv[1]))
    except (OSError, ValueError) as error:
        print(f"XEXRecomp static single-executable patch rejected: {error}", file=sys.stderr)
        return 1
    print("XEXRecomp static USA single-executable image binding verified")
    return 0

if __name__ == "__main__":
    raise SystemExit(main())
