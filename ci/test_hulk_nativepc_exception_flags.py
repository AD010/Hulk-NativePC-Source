#!/usr/bin/env python3
"""Guard the exception model of every target compiling the EoR Vulkan test TU."""
from __future__ import annotations

from pathlib import Path
import re

ROOT = Path(__file__).resolve().parents[1]
MAIN_CMAKE = (ROOT / "native_port/CMakeLists.txt").read_text(encoding="utf-8")
TEST_CMAKE = (ROOT / "native_port/tests/CMakeLists.txt").read_text(encoding="utf-8")
TEST_SOURCE = (ROOT / "native_port/tests/eor_vulkan_original_ui_test.cpp").read_text(
    encoding="utf-8"
)


def main() -> int:
    if not re.search(r"\b(?:throw|try|catch)\b", TEST_SOURCE):
        raise SystemExit("EoR Vulkan validation source no longer exercises C++ exceptions")

    helper = re.search(
        r"function\(hulk_enable_native_host_exceptions target\)(.*?)endfunction\(\)",
        MAIN_CMAKE,
        re.DOTALL,
    )
    if not helper or "/EHsc" not in helper.group(1) or "-fexceptions" not in helper.group(1):
        raise SystemExit("native host exception helper must enable /EHsc and -fexceptions")

    cloud_targets = MAIN_CMAKE.count("add_executable(hulk_cloud_vulkan_pixel_test")
    cloud_flags = MAIN_CMAKE.count("hulk_enable_native_host_exceptions(hulk_cloud_vulkan_pixel_test)")
    if cloud_targets != 2 or cloud_flags != cloud_targets:
        raise SystemExit(
            "both standalone and full EoR Vulkan pixel-test targets must enable native C++ exceptions "
            f"(targets={cloud_targets}, exception policies={cloud_flags})"
        )

    ui_target = re.search(
        r"add_executable\(hulk_original_ui_vulkan_test\b(.*?)\n\s*add_executable\(",
        TEST_CMAKE,
        re.DOTALL,
    )
    if not ui_target or "hulk_enable_native_host_exceptions(hulk_original_ui_vulkan_test)" not in ui_target.group(1):
        raise SystemExit("native_port/tests hulk_original_ui_vulkan_test is missing native C++ exception flags")

    print("[HULK/DIRECT-EXCEPTIONS] EoR Vulkan validation targets all use /EHsc or -fexceptions")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
