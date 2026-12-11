#!/usr/bin/env python3
"""Patch the pinned XEXRecomp dispatcher to bind statically linked guest code on Windows."""
from pathlib import Path
import sys

DISPATCH_DECL_OLD = """#ifdef _WIN32
bool Load(const std::filesystem::path& dll);  // the game code DLL
#endif"""
DISPATCH_DECL_NEW = """#ifdef _WIN32
bool Load(const std::filesystem::path& dll);  // optional development DLL loader
bool LoadBuiltin();                          // generated PPC code linked into this runtime module
#endif"""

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

// The production Hulk guest runtime links its generated PPC translation
// units into this module. Keep the upstream DLL loader for isolated tools,
// but do not require a second game-code DLL at retail runtime.
bool LoadBuiltin() {
    g_mappings = PPCFuncMappings;
    g_import_list = PPCImports;
    g_bodies = PPCBodies;
    g_exact = PPCExactCallees;
    g_symbols = PPCSymbols;
    const uint32_t* lo = &PPCCodeBase;
    const uint32_t* hi = &PPCCodeEnd;
    const uint32_t* entry = &PPCEntryPoint;
    // These are required link-time symbols, not optional DLL exports.
    // Validate the guest image bounds and entry point instead of testing
    // addresses of extern arrays for null (which is tautologically false).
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

def patch_header(source: str) -> str:
    if "bool LoadBuiltin();" in source:
        if "generated PPC code linked into this runtime module" in source:
            return source
        raise ValueError("A partial or conflicting dispatch.h patch already exists")
    if source.count(DISPATCH_DECL_OLD) != 1:
        raise ValueError("Pinned dispatch.h declaration anchor mismatch")
    return source.replace(DISPATCH_DECL_OLD, DISPATCH_DECL_NEW, 1)

def patch_dispatch(source: str) -> str:
    if "bool LoadBuiltin()" in source:
        if "g_mappings = PPCFuncMappings;" in source and "if (!TakeLayout(PPCLayout))" in source:
            return source
        raise ValueError("A partial or conflicting dispatch.cpp patch already exists")
    if source.count(LOAD_FUNCTION_OLD) != 1:
        raise ValueError("Pinned dispatch.cpp loader anchor mismatch")
    return source.replace(LOAD_FUNCTION_OLD, LOAD_FUNCTION_NEW, 1)

def patch_sdk(root: Path) -> None:
    cpp = root / "runtime" / "cpu" / "dispatch.cpp"
    header = root / "runtime" / "cpu" / "dispatch.h"
    if not cpp.is_file() or not header.is_file():
        raise ValueError("Pinned XEXRecomp runtime/cpu dispatcher files are missing")
    old_cpp = cpp.read_text(encoding="utf-8")
    old_header = header.read_text(encoding="utf-8")
    new_cpp = patch_dispatch(old_cpp)
    new_header = patch_header(old_header)
    if new_cpp != old_cpp:
        cpp.write_text(new_cpp, encoding="utf-8", newline="\n")
    if new_header != old_header:
        header.write_text(new_header, encoding="utf-8", newline="\n")

def main() -> int:
    if len(sys.argv) != 2:
        print("usage: patch_sdk_static_dispatch.py SDK_ROOT", file=sys.stderr)
        return 2
    try:
        patch_sdk(Path(sys.argv[1]))
    except (OSError, ValueError) as error:
        print(f"XEXRecomp static dispatch patch rejected: {error}", file=sys.stderr)
        return 1
    print("XEXRecomp static builtin dispatcher patch verified")
    return 0

if __name__ == "__main__":
    raise SystemExit(main())
