#!/usr/bin/env python3
"""Recover and dispatch XEX function-import thunks stored outside the .pdata code interval."""
from pathlib import Path
import sys

ANALYSIS_OLD = """void Analysis::AddImports() {
    for (auto& lib : img.import_libraries)
        for (auto& im : lib.imports) {
            if (!im.function || im.record < lo_ || im.record >= hi_) continue;
            Function& f = functions[im.record];
            f.kind = Kind::Import;
            f.ordinal = im.ordinal;
            f.library = lib.name;
            for (uint32_t a = im.record; a < im.record + kThunkSize && a < hi_; a += 4) CoverAt(a) = kData;
        }
}"""

ANALYSIS_NEW = """void Analysis::AddImports() {
    for (auto& lib : img.import_libraries)
        for (auto& im : lib.imports) {
            // Import thunks are 16-byte records in the loaded image. XDKs commonly
            // place them in non-.pdata sections, outside Analysis' normal code range.
            // Their wrappers are still generated and dispatched by exact guest VA.
            if (!im.function || !img.Contains(im.record, kThunkSize)) continue;
            Function& f = functions[im.record];
            f.kind = Kind::Import;
            f.ordinal = im.ordinal;
            f.library = lib.name;
            const uint64_t thunk_end = uint64_t(im.record) + kThunkSize;
            for (uint64_t a = im.record; a < thunk_end; a += 4)
                if (a >= lo_ && a < hi_) CoverAt(uint32_t(a)) = kData;
        }
}"""

DISPATCH_GLOBAL_OLD = """uint32_t g_image_hi = 0;
// the recompiled code's tables, exported by the game code DLL"""
DISPATCH_GLOBAL_NEW = """uint32_t g_image_hi = 0;
std::unordered_map<uint32_t, PPCFunc*> g_external_import_thunks;
// the recompiled code's tables, exported by the game code DLL"""

# The pinned USA SDK has the older InCode() dispatcher with one title table.
# After the NativePC static-image patch, image bounds precede the _WIN32 DLL
# declarations rather than the newer upstream export comment.
DISPATCH_STATIC_GLOBAL_OLD = """uint32_t g_image_hi = 0;
#ifdef _WIN32"""
DISPATCH_STATIC_GLOBAL_NEW = """uint32_t g_image_hi = 0;
std::unordered_map<uint32_t, PPCFunc*> g_external_import_thunks;
#ifdef _WIN32"""

DISPATCH_TABLE_INIT_OLD = "    g_table.assign((g_hi - g_lo) / 4, nullptr);"
DISPATCH_TABLE_INIT_NEW = """    g_table.assign((g_hi - g_lo) / 4, nullptr);
    g_external_import_thunks.clear();"""

DISPATCH_MAPPING_OLD = "        if (InTitle(m->guest)) g_table[(m->guest - g_lo) / 4] = m->host;"
DISPATCH_MAPPING_NEW = """        if (InTitle(m->guest)) {
            g_table[(m->guest - g_lo) / 4] = m->host;
        } else if (m->guest >= g_image_lo && m->guest < g_image_hi && !(m->guest & 3u)) {
            // XEX function-import thunks are 16-byte records in the loaded image,
            // commonly outside the .pdata-backed executable interval.
            if (!m->host || !g_external_import_thunks.emplace(m->guest, m->host).second) {
                LOGE("dispatch: invalid or duplicate external import thunk %08X", m->guest);
                std::abort();
            }
        } else {
            LOGE("dispatch: generated function %08X is outside both code and image", m->guest);
            std::abort();
        }"""

DISPATCH_MAPPING_CODE_OLD = "        if (InCode(m->guest)) g_table[(m->guest - g_lo) / 4] = m->host;"
DISPATCH_MAPPING_CODE_NEW = """        if (InCode(m->guest)) {
            g_table[(m->guest - g_lo) / 4] = m->host;
        } else if (m->guest >= g_image_lo && m->guest < g_image_hi && !(m->guest & 3u)) {
            // The pinned USA SDK stores import records in .xidata, outside
            // the .pdata-backed code interval. Retain exact guest addresses.
            if (!m->host || !g_external_import_thunks.emplace(m->guest, m->host).second) {
                LOGE("dispatch: invalid or duplicate external import thunk %08X", m->guest);
                std::abort();
            }
        } else {
            LOGE("dispatch: generated function %08X is outside both code and image", m->guest);
            std::abort();
        }"""

DISPATCH_FIND_OLD = """PPCFunc* Find(uint32_t guest) {
    if (guest & 3) return nullptr;
    if (InTitle(guest)) return g_table[(guest - g_lo) / 4];
    const Module* m = ModuleAt(guest);
    return m ? m->table[(guest - m->lo) / 4] : nullptr;
}"""

DISPATCH_FIND_NEW = """PPCFunc* Find(uint32_t guest) {
    if (guest & 3u) return nullptr;
    const auto external = g_external_import_thunks.find(guest);
    if (external != g_external_import_thunks.end()) return external->second;
    if (InTitle(guest)) return g_table[(guest - g_lo) / 4];
    const Module* m = ModuleAt(guest);
    return m ? m->table[(guest - m->lo) / 4] : nullptr;
}"""

DISPATCH_FIND_CODE_OLD = """PPCFunc* Find(uint32_t guest) {
    if (!InCode(guest) || (guest & 3)) return nullptr;
    return g_table[(guest - g_lo) / 4];
}"""
DISPATCH_FIND_CODE_NEW = """PPCFunc* Find(uint32_t guest) {
    if (guest & 3u) return nullptr;
    const auto external = g_external_import_thunks.find(guest);
    if (external != g_external_import_thunks.end()) return external->second;
    if (InCode(guest)) return g_table[(guest - g_lo) / 4];
    return nullptr;
}"""


def replace_once(source: str, old: str, new: str, label: str) -> str:
    count = source.count(old)
    if count != 1:
        raise ValueError(f"{label}: pinned source anchor count {count}, expected 1")
    return source.replace(old, new, 1)


def patch_analysis(source: str) -> str:
    if "img.Contains(im.record, kThunkSize)" in source:
        required = (
            "Their wrappers are still generated and dispatched by exact guest VA.",
            "const uint64_t thunk_end = uint64_t(im.record) + kThunkSize;",
            "if (a >= lo_ && a < hi_) CoverAt(uint32_t(a)) = kData;",
        )
        if all(token in source for token in required):
            return source
        raise ValueError("A partial or conflicting analysis.cpp import-thunk patch exists")
    return replace_once(source, ANALYSIS_OLD, ANALYSIS_NEW, "analysis.cpp import-thunk discovery")


def patch_dispatch(source: str) -> str:
    if "g_external_import_thunks" in source:
        required = (
            "std::unordered_map<uint32_t, PPCFunc*> g_external_import_thunks;",
            "g_external_import_thunks.clear();",
            "g_external_import_thunks.emplace(m->guest, m->host)",
            "const auto external = g_external_import_thunks.find(guest);",
            "if (external != g_external_import_thunks.end()) return external->second;",
        )
        if all(token in source for token in required):
            return source
        raise ValueError("A partial or conflicting dispatch.cpp import-thunk patch exists")
    if "#include <unordered_map>" not in source:
        raise ValueError("Current dispatch.cpp must include unordered_map for external thunk indexing")

    # Select the real dispatcher ABI: pinned USA uses InCode() and one table;
    # newer upstream uses InTitle() and module lookup.
    if source.count(DISPATCH_GLOBAL_OLD) == 1:
        source = replace_once(source, DISPATCH_GLOBAL_OLD, DISPATCH_GLOBAL_NEW,
                              "dispatch.cpp modern external import map")
    elif source.count(DISPATCH_STATIC_GLOBAL_OLD) == 1:
        source = replace_once(source, DISPATCH_STATIC_GLOBAL_OLD, DISPATCH_STATIC_GLOBAL_NEW,
                              "dispatch.cpp pinned static external import map")
    else:
        raise ValueError(
            "dispatch.cpp external import map: no supported global anchor "
            f"(modern={source.count(DISPATCH_GLOBAL_OLD)}, pinned={source.count(DISPATCH_STATIC_GLOBAL_OLD)})"
        )

    source = replace_once(source, DISPATCH_TABLE_INIT_OLD, DISPATCH_TABLE_INIT_NEW,
                          "dispatch.cpp external import map initialization")
    if source.count(DISPATCH_MAPPING_OLD) == 1:
        source = replace_once(source, DISPATCH_MAPPING_OLD, DISPATCH_MAPPING_NEW,
                              "dispatch.cpp modern external import registration")
    else:
        source = replace_once(source, DISPATCH_MAPPING_CODE_OLD, DISPATCH_MAPPING_CODE_NEW,
                              "dispatch.cpp pinned InCode external import registration")
    if source.count(DISPATCH_FIND_OLD) == 1:
        return replace_once(source, DISPATCH_FIND_OLD, DISPATCH_FIND_NEW,
                            "dispatch.cpp modern external import lookup")
    return replace_once(source, DISPATCH_FIND_CODE_OLD, DISPATCH_FIND_CODE_NEW,
                        "dispatch.cpp pinned InCode external import lookup")

def self_test() -> None:
    analysis = patch_analysis(ANALYSIS_OLD)
    assert "img.Contains(im.record, kThunkSize)" in analysis
    assert "im.record < lo_ || im.record >= hi_" not in analysis
    assert patch_analysis(analysis) == analysis

    # Exercise the pinned USA ABI after static-image normalization:
    # external .xidata thunks are dispatched by exact guest VA outside InCode().
    pinned_base = "#include <unordered_map>\n" + "\n".join((
        DISPATCH_STATIC_GLOBAL_OLD,
        DISPATCH_TABLE_INIT_OLD,
        "    size_t n = 0;\n    for (const PPCFuncMapping* m = g_mappings; m->host; m++, n++) {\n" + DISPATCH_MAPPING_CODE_OLD,
        DISPATCH_FIND_CODE_OLD,
    ))
    pinned = patch_dispatch(pinned_base)
    assert "g_external_import_thunks.emplace(m->guest, m->host)" in pinned
    assert pinned.index("g_external_import_thunks;") < pinned.index("#ifdef _WIN32")
    assert pinned.index("g_external_import_thunks.find(guest)") < pinned.index("if (InCode(guest))")
    assert patch_dispatch(pinned) == pinned

    # Keep support for the newer module-aware upstream source shape too.
    modern_base = "#include <unordered_map>\n" + "\n".join((
        DISPATCH_GLOBAL_OLD,
        DISPATCH_TABLE_INIT_OLD,
        "    size_t n = 0;\n    for (const PPCFuncMapping* m = g_mappings; m->host; m++, n++) {\n" + DISPATCH_MAPPING_OLD,
        DISPATCH_FIND_OLD,
    ))
    modern = patch_dispatch(modern_base)
    assert "g_external_import_thunks.emplace(m->guest, m->host)" in modern
    assert modern.index("g_external_import_thunks.find(guest)") < modern.index("if (InTitle(guest))")
    assert patch_dispatch(modern) == modern

def patch_sdk(root: Path) -> None:
    analysis_path = root / "tools" / "recomp" / "analysis.cpp"
    dispatch_path = root / "runtime" / "cpu" / "dispatch.cpp"
    if not analysis_path.is_file() or not dispatch_path.is_file():
        raise ValueError("Pinned XEXRecomp analysis.cpp or dispatch.cpp is missing")
    analysis_old = analysis_path.read_text(encoding="utf-8")
    dispatch_old = dispatch_path.read_text(encoding="utf-8")
    # This patch composes with the existing NativePC static image-bound checks.
    if "uint32_t g_image_lo = 0;" not in dispatch_old or "uint32_t g_image_hi = 0;" not in dispatch_old:
        raise ValueError("dispatch.cpp must first pass the existing NativePC static-image patch")
    analysis_new = patch_analysis(analysis_old)
    dispatch_new = patch_dispatch(dispatch_old)
    if patch_analysis(analysis_new) != analysis_new or patch_dispatch(dispatch_new) != dispatch_new:
        raise ValueError("External import-thunk patch is not idempotent")
    if analysis_new != analysis_old:
        analysis_path.write_text(analysis_new, encoding="utf-8", newline="\n")
    if dispatch_new != dispatch_old:
        dispatch_path.write_text(dispatch_new, encoding="utf-8", newline="\n")
    if analysis_path.read_text(encoding="utf-8") != analysis_new or dispatch_path.read_text(encoding="utf-8") != dispatch_new:
        raise ValueError("External import-thunk patch did not persist byte-exactly")
    print("[HULK/XEX-IMPORTS] external function thunks are generated and dispatched by exact guest VA")


def main() -> int:
    if len(sys.argv) != 2:
        print("usage: patch_sdk_import_thunks.py SDK_ROOT", file=sys.stderr)
        return 2
    try:
        self_test()
        patch_sdk(Path(sys.argv[1]))
    except (OSError, ValueError, AssertionError) as error:
        print(f"XEX external import-thunk patch rejected: {error}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
