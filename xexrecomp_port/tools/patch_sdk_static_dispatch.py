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

DISPATCH_LOAD_START_OLD = """#ifdef _WIN32
// the recompiled code DLL and its tables; data comes by name, as the delay loaded imports carry only functions
bool Load(const std::filesystem::path& dll) {"""
DISPATCH_LOAD_START_NEW = """#if defined(_WIN32) && !defined(HULK_XEX_STATIC_BUILTIN)
// Optional development loader. The shipped Hulk target compiles this path out.
bool Load(const std::filesystem::path& dll) {"""

LOAD_FUNCTION_OLD = """    g_lo = *lo;
    g_hi = *hi;
    g_entry = *entry;
    return true;
}
#endif

uint32_t EntryPoint()"""
LOAD_FUNCTION_NEW = """    g_lo = *lo;
    g_hi = *hi;
    g_entry = *entry;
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
    const uint32_t* lo = &PPCCodeBase;
    const uint32_t* hi = &PPCCodeEnd;
    const uint32_t* entry = &PPCEntryPoint;
    if (!g_mappings[0].host || *hi <= *lo || (*lo & 3u) || (*hi & 3u) ||
        *entry < *lo || *entry >= *hi || (*entry & 3u))
        return false;
#ifdef IMAGE_LAYOUT_KEYS
    if (!TakeLayout(PPCLayout)) return false;
#endif
    g_lo = *lo;
    g_hi = *hi;
    g_entry = *entry;
    return true;
}
#endif

uint32_t EntryPoint()"""

PPC_OPS_BRANCH_OLD = "#ifdef PPC_GAME_CODE"
PPC_OPS_BRANCH_NEW = """#ifdef PPC_XEX_STATIC_BUILTIN
#define PPC_HOST_API
#define PPC_HOST_EXPORT
#define PPC_WEAK_FUNC(name, impl) __pragma(comment(linker, "/alternatename:" #name "=" #impl))
#elif defined(PPC_GAME_CODE)"""

GAME_CODE_START = "bool PrepareGameCode(const GameFiles& game) {"
GAME_CODE_END = "\n}\n\n}  // namespace app"
GAME_CODE_STATIC = """bool PrepareGameCode(const GameFiles& game) {
#ifdef HULK_XEX_STATIC_BUILTIN
    // FindGame has already matched the original XEX fingerprint. Check it
    // again at the boundary where the statically compiled image is admitted.
    if (Sha1(game.xex) != kImageSha1) {
        LOGE("Game code: selected XEX does not match the statically linked USA image");
        return false;
    }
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
CMAKE_EXE_NEW = """    add_executable(${target} WIN32 ${XEX_RUNTIME_SOURCES} ${XEX_HOST_SOURCES} ${GAME_SOURCES} ${XEX_IMGUI_SOURCES}
        ${GEN_SOURCES} ${GEN}/image_sha1.cpp ${GEN}/host_bodies.cpp)"""
CMAKE_GENERATED_OLD = """    set_source_files_properties(${GEN}/host_bodies.cpp ${GEN}/image_sha1.cpp PROPERTIES GENERATED TRUE)"""
CMAKE_GENERATED_NEW = """    set_source_files_properties(${GEN}/host_bodies.cpp ${GEN}/image_sha1.cpp ${GEN_SOURCES} PROPERTIES GENERATED TRUE)
    # The original PPC translation units are compiled into the host EXE using
    # the SDK's freestanding ABI and a portable CPU baseline. They are not a DLL.
    set_source_files_properties(${GEN_SOURCES} PROPERTIES
        COMPILE_OPTIONS "-fms-compatibility-version=19.40;-O2;-march=x86-64-v2;-ffp-contract=off;-fno-math-errno;-mno-stack-arg-probe;-fno-strict-aliasing;-nostdinc;-nostdinc++;-w;SHELL:-mllvm -inline-threshold=500")"""
CMAKE_DEPENDENCY_OLD = "    add_dependencies(${target} recompile_${target} compiler_files)"
CMAKE_DEPENDENCY_NEW = "    add_dependencies(${target} recompile_${target})"
CMAKE_EXPORTS_OLD = "    set_target_properties(${target} PROPERTIES ENABLE_EXPORTS ON ARCHIVE_OUTPUT_DIRECTORY ${XEX_COMPILER_DIR})"
CMAKE_INCLUDE_OLD = "    target_include_directories(${target} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src ${XEX_SDK_DIR}/runtime ${GEN})"
CMAKE_INCLUDE_NEW = CMAKE_INCLUDE_OLD + "\n    target_include_directories(${target} SYSTEM PRIVATE ${XEX_SDK_DIR}/runtime/cpu/freestanding)"
CMAKE_DEFINES_OLD = "    target_compile_definitions(${target} PRIVATE UNICODE _UNICODE _CRT_SECURE_NO_WARNINGS IMGUI_IMPL_VULKAN_NO_PROTOTYPES)"
CMAKE_DEFINES_NEW = "    target_compile_definitions(${target} PRIVATE UNICODE _UNICODE _CRT_SECURE_NO_WARNINGS IMGUI_IMPL_VULKAN_NO_PROTOTYPES HULK_XEX_STATIC_BUILTIN)"
CMAKE_CODELIB_LINK = "    target_link_libraries(${target} PRIVATE ${GEN}/code.lib delayimp)"
CMAKE_LINK_OPTIONS_OLD = "    target_link_options(${target} PRIVATE -fuse-ld=lld -g -Wl,/delayload:${target}.dll)"
CMAKE_LINK_OPTIONS_NEW = "    target_link_options(${target} PRIVATE -fuse-ld=lld -g -Wl,/opt:noicf)"
CMAKE_DLL_BLOCK_MARKER = "    # without a C runtime: the executable passes on what the code calls."

def _replace_once(source: str, old: str, new: str, label: str) -> str:
    count = source.count(old)
    if count != 1:
        raise ValueError(f"Pinned {label} anchor mismatch (found {count}, expected 1)")
    return source.replace(old, new, 1)

def patch_header(source: str) -> str:
    if "bool LoadBuiltin();" in source:
        if "HULK_XEX_STATIC_BUILTIN" in source and "optional development DLL loader" in source:
            return source
        raise ValueError("A partial or conflicting dispatch.h patch already exists")
    return _replace_once(source, DISPATCH_DECL_OLD, DISPATCH_DECL_NEW, "dispatch.h")

def patch_dispatch(source: str) -> str:
    if "bool LoadBuiltin()" in source:
        if ("g_mappings = PPCFuncMappings;" in source and
            "#if defined(_WIN32) && !defined(HULK_XEX_STATIC_BUILTIN)" in source and
            "#if defined(_WIN32) && defined(HULK_XEX_STATIC_BUILTIN)" in source):
            return source
        raise ValueError("A partial or conflicting dispatch.cpp patch already exists")
    source = _replace_once(source, DISPATCH_LOAD_START_OLD, DISPATCH_LOAD_START_NEW, "dispatch.cpp DLL-loader guard")
    return _replace_once(source, LOAD_FUNCTION_OLD, LOAD_FUNCTION_NEW, "dispatch.cpp static builtin binding")

def patch_ppc_ops(source: str) -> str:
    if "PPC_XEX_STATIC_BUILTIN" in source:
        if "#define PPC_HOST_API\n#define PPC_HOST_EXPORT" in source and "PPC_WEAK_FUNC(name, impl)" in source:
            return source
        raise ValueError("A partial or conflicting ppc_ops.h static ABI patch already exists")
    return _replace_once(source, PPC_OPS_BRANCH_OLD, PPC_OPS_BRANCH_NEW, "ppc_ops.h import/export ABI")

def patch_game_code(source: str) -> str:
    if "dispatch::LoadBuiltin()" in source:
        if "HULK_XEX_STATIC_BUILTIN" in source and "Sha1(game.xex) != kImageSha1" in source:
            return source
        raise ValueError("A partial or conflicting game_code.cpp static startup patch already exists")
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
    if "HULK_XEX_STATIC_BUILTIN" in source:
        required = (
            "${GEN_SOURCES} ${GEN}/image_sha1.cpp",
            "-march=x86-64-v2",
            "add_dependencies(${target} recompile_${target})",
        )
        if (all(token in source for token in required) and
            "add_library(${target}_code SHARED" not in source and
            "${GEN}/code.lib" not in source and
            "/delayload:${target}.dll" not in source):
            return source
        raise ValueError("A partial or conflicting XexRecomp.cmake static-link patch already exists")
    if source.count("function(add_xex_image target xex config partitions game_dir)") != 1:
        raise ValueError("Pinned XexRecomp.cmake add_xex_image anchor mismatch")
    source = _replace_once(source, CMAKE_COMPILER_ALL_OLD, CMAKE_COMPILER_ALL_NEW, "compiler_files target")
    source = _replace_once(source, CMAKE_BYPRODUCTS_OLD, CMAKE_BYPRODUCTS_NEW, "code.lib byproduct")
    source = _replace_once(source, CMAKE_CODELIB_COMMAND, "", "code.lib import-library command")
    source = _replace_once(source, CMAKE_GENERATED_OLD, CMAKE_GENERATED_NEW, "generated-source list")
    source = _replace_once(source, CMAKE_EXE_OLD, CMAKE_EXE_NEW, "single-executable sources")
    source = _replace_once(source, CMAKE_DEPENDENCY_OLD, CMAKE_DEPENDENCY_NEW, "host build dependencies")
    source = _replace_once(source, CMAKE_EXPORTS_OLD, "", "executable import-library setting")
    source = _replace_once(source, CMAKE_INCLUDE_OLD, CMAKE_INCLUDE_NEW, "freestanding include path")
    source = _replace_once(source, CMAKE_DEFINES_OLD, CMAKE_DEFINES_NEW, "static guest ABI define")
    source = _replace_once(source, CMAKE_CODELIB_LINK, "", "code.lib/delayimp link")
    source = _replace_once(source, CMAKE_LINK_OPTIONS_OLD, CMAKE_LINK_OPTIONS_NEW, "delay-load linker option")
    start = source.find(CMAKE_DLL_BLOCK_MARKER)
    end = source.find("\nendfunction()", start) if start >= 0 else -1
    if start < 0 or end < 0 or source.find(CMAKE_DLL_BLOCK_MARKER, start + 1) >= 0:
        raise ValueError("Pinned XexRecomp.cmake generated-DLL target block mismatch")
    source = source[:start] + source[end:]
    if "add_library(${target}_code SHARED" in source or "${GEN}/code.lib" in source:
        raise ValueError("XexRecomp.cmake still contains a generated game-code DLL target")
    return source

def patch_sdk(root: Path) -> None:
    paths = {
        "dispatch.cpp": root / "runtime" / "cpu" / "dispatch.cpp",
        "dispatch.h": root / "runtime" / "cpu" / "dispatch.h",
        "ppc_ops.h": root / "runtime" / "cpu" / "ppc_ops.h",
        "game_code.cpp": root / "runtime" / "app" / "game_code.cpp",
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
    print("XEXRecomp static single-executable guest binding verified")
    return 0

if __name__ == "__main__":
    raise SystemExit(main())
