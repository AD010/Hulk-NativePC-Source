#!/usr/bin/env python3
"""Install the USA XGetAVPack import/handler preflight after native-save SDK patching."""
from pathlib import Path
import sys

SOURCE = Path("runtime/kernel/boot.cpp")
OLD = """    BindImportVariables(img);
    MountDefaults(game_dir, data_dir);"""
MARKER = "[HULK/NATIVEPC-BOOT] XGetAVPack registration preflight"
NEW = """    BindImportVariables(img);
    {
        bool imported = false;
        for (const xex::ImportLibrary& library : img.import_libraries) {
            if (LibraryFromName(library.name.c_str()) != Library::Xam) continue;
            for (const xex::Import& import : library.imports)
                imported = imported || (import.function && import.ordinal == 0x03CB);
        }
        const ExportFn xget_avpack = FindExport(Library::Xam, 0x03CB);
        if (!imported || !xget_avpack) {
            LOGE("[HULK/NATIVEPC-BOOT] XGetAVPack import/export missing (imported=%u export=%u)",
                 uint32_t(imported), uint32_t(xget_avpack != nullptr));
            return false;
        }
        PPCContext probe{};
        xget_avpack(probe, g_base);
        const uint32_t avpack = uint32_t(probe.r[3]);
        LOGR("[HULK/NATIVEPC-BOOT] XGetAVPack registration preflight=%u", avpack);
        if (avpack != 8u) {
            LOGE("[HULK/NATIVEPC-BOOT] expected NativePC HDMI AV-pack 8, got %u", avpack);
            return false;
        }
    }
    MountDefaults(game_dir, data_dir);"""


def patch_source(source: str) -> str:
    source = source.replace(chr(13) + chr(10), chr(10)).replace(chr(13), chr(10))
    if MARKER in source:
        required = (
            "FindExport(Library::Xam, 0x03CB)",
            "import.function && import.ordinal == 0x03CB",
            "PPCContext probe{};",
            "xget_avpack(probe, g_base);",
            "if (avpack != 8u)",
            "return false;",
        )
        if (source.count(MARKER) == 1 and source.count(NEW) == 1 and
                source.count(OLD) == 0 and all(token in source for token in required)):
            return source
        raise ValueError("partial or conflicting USA XGetAVPack boot preflight patch")
    count = source.count(OLD)
    if count != 1:
        raise ValueError(f"USA XGetAVPack boot preflight anchor mismatch (found {count}, expected 1)")
    return source.replace(OLD, NEW, 1)


def patch_sdk(root: Path) -> None:
    path = root / SOURCE
    if not path.is_file():
        raise FileNotFoundError(f"Pinned kernel boot source file is missing: {path}")
    original = path.read_text(encoding="utf-8")
    updated = patch_source(original)
    if patch_source(updated) != updated:
        raise ValueError("USA XGetAVPack boot preflight patch is not idempotent")
    if updated != original:
        path.write_text(updated, encoding="utf-8", newline=chr(10))


def main() -> None:
    if len(sys.argv) != 2:
        raise SystemExit("Usage: patch_sdk_nativepc_boot_preflight.py SDK_ROOT")
    patch_sdk(Path(sys.argv[1]))
    print("[HULK/NATIVEPC] USA XGetAVPack import/handler boot preflight installed")


if __name__ == "__main__":
    main()
