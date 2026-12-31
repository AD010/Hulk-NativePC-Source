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

def patch_sdk(root: Path) -> None:
    path = root / SOURCE
    if not path.is_file():
        raise FileNotFoundError(f"Pinned XAM source file is missing: {path}")
    original = path.read_text(encoding="utf-8")
    updated = patch_source(original)
    if patch_source(updated) != updated:
        raise ValueError("XAM startup diagnostic patch is not idempotent")
    if updated != original:
        path.write_text(updated, encoding="utf-8", newline="\n")

def main() -> None:
    if len(sys.argv) != 2:
        raise SystemExit("Usage: patch_sdk_nativepc_avpack.py SDK_ROOT")
    patch_sdk(Path(sys.argv[1]))
    print("[HULK/NATIVEPC] XGetAVPack=8; XGetLanguage and title-termination diagnostics enabled")

if __name__ == "__main__":
    main()
