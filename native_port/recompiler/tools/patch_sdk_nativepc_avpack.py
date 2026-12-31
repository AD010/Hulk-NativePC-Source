#!/usr/bin/env python3
"""Apply source-backed Windows desktop XAM values and boot diagnostics."""
from __future__ import annotations

from pathlib import Path
import sys

SOURCE = Path("runtime/xam/xam.cpp")
AVPACK_VALUES_ACCEPTED_BY_USA_STARTUP = (3, 6, 8, 4)
HDMI_AVPACK = 8

OLD_LANGUAGE = "XAM_EXPORT(0x3CD, XGetLanguage) { return app::BootLanguage(); }"
NEW_LANGUAGE = """XAM_EXPORT(0x3CD, XGetLanguage) {
    const auto language = app::BootLanguage();
    LOGR("XGetLanguage -> %u", uint32_t(language));
    return language;
}"""

OLD_AVPACK = "XAM_EXPORT(0x3CB, XGetAVPack) { return 1; }  // component, high definition"
LEGACY_NEW_AVPACK = "XAM_EXPORT(0x3CB, XGetAVPack) { return 8; }  // NativePC digital desktop output: HDMI"
NEW_AVPACK = """XAM_EXPORT(0x3CB, XGetAVPack) {
    constexpr uint32_t kNativePcHdmiAvPack = 8;
    LOGR("XGetAVPack -> %u (NativePC digital desktop HDMI)", kNativePcHdmiAvPack);
    return kNativePcHdmiAvPack;
}  // NativePC digital desktop output: HDMI"""

OLD_TERMINATE = "XAM_EXPORT(0x1A9, XamLoaderTerminateTitle) { Shutdown(0); }"
NEW_TERMINATE = """XAM_EXPORT(0x1A9, XamLoaderTerminateTitle) {
    LOGR("XamLoaderTerminateTitle invoked; clean title shutdown follows");
    Shutdown(0);
}"""


BOOT_SOURCE = Path("runtime/kernel/boot.cpp")
BOOT_OLD = """    BindImportVariables(img);
    MountDefaults(game_dir, data_dir);"""
BOOT_MARKER = "[HULK/NATIVEPC-BOOT] XGetAVPack registration preflight"
BOOT_NEW = """    BindImportVariables(img);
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

def _replace_exact(source: str, old: str, new: str, label: str) -> str:
    count = source.count(old)
    if count != 1:
        raise ValueError(f"Pinned XAM {label} anchor mismatch (found {count}, expected 1)")
    return source.replace(old, new, 1)

def patch_source(source: str) -> str:
    source = source.replace("\r\n", "\n").replace("\r", "\n")

    # The SDK source edit is written atomically only after all three anchors
    # validate. Accept the pristine source, the complete new patch, or the
    # single documented legacy AVPack migration state. Any other mixture is
    # evidence of source drift/partial editing and must fail closed.
    language_state = (
        "new" if source.count(NEW_LANGUAGE) == 1 and source.count(OLD_LANGUAGE) == 0
        else "old" if source.count(OLD_LANGUAGE) == 1 and source.count(NEW_LANGUAGE) == 0
        else "invalid"
    )
    avpack_state = (
        "new" if source.count(NEW_AVPACK) == 1 and source.count(OLD_AVPACK) == 0 and source.count(LEGACY_NEW_AVPACK) == 0
        else "legacy" if source.count(LEGACY_NEW_AVPACK) == 1 and source.count(OLD_AVPACK) == 0 and source.count(NEW_AVPACK) == 0
        else "old" if source.count(OLD_AVPACK) == 1 and source.count(NEW_AVPACK) == 0 and source.count(LEGACY_NEW_AVPACK) == 0
        else "invalid"
    )
    terminate_state = (
        "new" if source.count(NEW_TERMINATE) == 1 and source.count(OLD_TERMINATE) == 0
        else "old" if source.count(OLD_TERMINATE) == 1 and source.count(NEW_TERMINATE) == 0
        else "invalid"
    )
    if (language_state, avpack_state, terminate_state) not in (
        ("old", "old", "old"),
        ("new", "new", "new"),
        ("old", "legacy", "old"),
    ):
        raise ValueError("Pinned XAM source anchors are partially patched, duplicated, or drifted")

    if source.count(NEW_LANGUAGE) == 1 and source.count(OLD_LANGUAGE) == 0:
        pass
    elif source.count(OLD_LANGUAGE) == 1 and source.count(NEW_LANGUAGE) == 0:
        source = _replace_exact(source, OLD_LANGUAGE, NEW_LANGUAGE, "XGetLanguage")
    else:
        raise ValueError("Pinned XGetLanguage source anchor mismatch or partial patch")

    if source.count(NEW_AVPACK) == 1 and source.count(OLD_AVPACK) == 0 and source.count(LEGACY_NEW_AVPACK) == 0:
        pass
    elif source.count(LEGACY_NEW_AVPACK) == 1 and source.count(NEW_AVPACK) == 0 and source.count(OLD_AVPACK) == 0:
        source = _replace_exact(source, LEGACY_NEW_AVPACK, NEW_AVPACK, "XGetAVPack legacy NativePC mapping")
    elif source.count(OLD_AVPACK) == 1 and source.count(NEW_AVPACK) == 0 and source.count(LEGACY_NEW_AVPACK) == 0:
        source = _replace_exact(source, OLD_AVPACK, NEW_AVPACK, "XGetAVPack")
    else:
        raise ValueError("Pinned XGetAVPack source anchor mismatch or partial patch")

    if source.count(NEW_TERMINATE) == 1 and source.count(OLD_TERMINATE) == 0:
        pass
    elif source.count(OLD_TERMINATE) == 1 and source.count(NEW_TERMINATE) == 0:
        source = _replace_exact(source, OLD_TERMINATE, NEW_TERMINATE, "XamLoaderTerminateTitle")
    else:
        raise ValueError("Pinned XamLoaderTerminateTitle source anchor mismatch or partial patch")

    if source.count(NEW_LANGUAGE) != 1 or source.count(NEW_AVPACK) != 1 or source.count(NEW_TERMINATE) != 1:
        raise ValueError("XAM diagnostic patch did not install exactly one of each handler")
    return source


def patch_boot_source(source: str) -> str:
    source = source.replace(chr(13) + chr(10), chr(10)).replace(chr(13), chr(10))
    if BOOT_MARKER in source:
        required = (
            "FindExport(Library::Xam, 0x03CB)",
            "import.function && import.ordinal == 0x03CB",
            "PPCContext probe{};",
            "xget_avpack(probe, g_base);",
            "if (avpack != 8u)",
            "return false;",
        )
        if (source.count(BOOT_MARKER) == 1 and source.count(BOOT_NEW) == 1 and
                source.count(BOOT_OLD) == 0 and all(token in source for token in required)):
            return source
        raise ValueError("partial or conflicting USA XGetAVPack boot preflight patch")
    return _replace_exact(source, BOOT_OLD, BOOT_NEW, "USA XGetAVPack boot preflight")


def patch_sdk(root: Path) -> None:
    xam_path = root / SOURCE
    boot_path = root / BOOT_SOURCE
    if not xam_path.is_file():
        raise FileNotFoundError(f"Pinned XAM source file is missing: {xam_path}")
    if not boot_path.is_file():
        raise FileNotFoundError(f"Pinned kernel boot source file is missing: {boot_path}")

    # Validate both source edits before writing either file. This avoids
    # leaving a half-patched private SDK checkout if one anchor has drifted.
    xam_original = xam_path.read_text(encoding="utf-8")
    boot_original = boot_path.read_text(encoding="utf-8")
    xam_updated = patch_source(xam_original)
    boot_updated = patch_boot_source(boot_original)
    if patch_source(xam_updated) != xam_updated or patch_boot_source(boot_updated) != boot_updated:
        raise ValueError("USA XGetAVPack startup patches are not idempotent")

    if xam_updated != xam_original:
        xam_path.write_text(xam_updated, encoding="utf-8", newline=chr(10))
    if boot_updated != boot_original:
        boot_path.write_text(boot_updated, encoding="utf-8", newline=chr(10))

def main() -> None:
    if len(sys.argv) != 2:
        raise SystemExit("Usage: patch_sdk_nativepc_avpack.py SDK_ROOT")
    patch_sdk(Path(sys.argv[1]))
    print("[HULK/NATIVEPC] XGetAVPack=8; XAM diagnostics and guest-import boot preflight installed")

if __name__ == "__main__":
    main()
