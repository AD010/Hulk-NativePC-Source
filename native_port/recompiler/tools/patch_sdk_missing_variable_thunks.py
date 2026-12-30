#!/usr/bin/env python3
"""Route unresolved imported-function variable slots through their existing fail-fast PPC import stubs."""
from pathlib import Path
import sys

SOURCE = Path("runtime/cpu/dispatch.cpp")

BIND_END = """    LOGR("imports: %zu bound, %zu missing", g_imports.size() - missing, missing);
}
"""

MISSING_HELPER = BIND_END + """
// XEX import-variable records can also hold function addresses. When the same
// library/ordinal is present in PPCImports but has no HLE export, reuse that
// slot's named fail-fast stub instead of writing a null function pointer.
// BindImports runs in dispatch::Init before kernel::BindImportVariables.
PPCFunc* MissingFunctionThunk(kernel::Library lib, uint32_t ordinal) {
    if (!g_import_list) return nullptr;
    for (uint32_t i = 0; g_import_list[i].library; ++i) {
        const PPCImport& im = g_import_list[i];
        if (im.ordinal != ordinal || kernel::LibraryFromName(im.library) != lib) continue;
        if (i < g_imports.size() && !kernel::FindExport(lib, ordinal)) return g_imports[i];
    }
    return nullptr;
}
"""

EXPORT_ADDRESS_OLD = """uint32_t ExportAddress(Library lib, uint32_t ordinal) {
    const Export* e = FindEntry(lib, ordinal);
    if (!e) return 0;
    if (e->data) return e->data;
    return e->fn ? dispatch::HostThunk(e->fn) : 0;
}
"""

EXPORT_ADDRESS_NEW = """uint32_t ExportAddress(Library lib, uint32_t ordinal) {
    const Export* e = FindEntry(lib, ordinal);
    if (e) {
        if (e->data) return e->data;
        if (e->fn) return dispatch::HostThunk(e->fn);
    }
    if (PPCFunc* missing = MissingFunctionThunk(lib, ordinal)) {
        LOGR("imports: variable ordinal 0x%X uses its fail-fast indirect-call thunk", ordinal);
        return dispatch::HostThunk(missing);
    }
    return 0;
}
"""

MARKER = "PPCFunc* MissingFunctionThunk(kernel::Library lib, uint32_t ordinal)"


def replace_once(source: str, old: str, new: str, label: str) -> str:
    count = source.count(old)
    if count != 1:
        raise ValueError(f"pinned XEXRecomp {label} anchor mismatch (found {count}, expected 1)")
    return source.replace(old, new, 1)


def patch_source(source: str) -> str:
    source = source.replace("\r\n", "\n").replace("\r", "\n")
    if MARKER in source:
        if source.count(MARKER) == 1 and source.count("uses its fail-fast indirect-call thunk") == 1:
            return source
        raise ValueError("partial or conflicting fail-fast variable-import thunk patch")
    source = replace_once(source, BIND_END, MISSING_HELPER, "BindImports end")
    source = replace_once(source, EXPORT_ADDRESS_OLD, EXPORT_ADDRESS_NEW, "ExportAddress")
    if source.count(MARKER) != 1:
        raise ValueError("fail-fast variable-import thunk patch did not install exactly one helper")
    return source


def patch_sdk(root: Path) -> None:
    path = root / SOURCE
    original = path.read_text(encoding="utf-8")
    updated = patch_source(original)
    if patch_source(updated) != updated:
        raise ValueError("fail-fast variable-import thunk patch is not idempotent")
    path.write_text(updated, encoding="utf-8", newline="\n")


def main() -> None:
    if len(sys.argv) != 2:
        raise SystemExit("Usage: patch_sdk_missing_variable_thunks.py SDK_ROOT")
    patch_sdk(Path(sys.argv[1]))
    print("[HULK/USA-XAM] unresolved function-address imports now use named fail-fast host thunks")


if __name__ == "__main__":
    main()
