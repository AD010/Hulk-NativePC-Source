#!/usr/bin/env python3
"""Guard single ownership of EoR bridge translation units in the direct XEX build."""
from pathlib import Path
import re

ROOT = Path(__file__).resolve().parents[1]
RECOMP = (ROOT / "native_port/recompiler/CMakeLists.txt").read_text(encoding="utf-8")
NATIVE = (ROOT / "native_port/CMakeLists.txt").read_text(encoding="utf-8")

marker = "set(HULK_XEX_DIRECT_BRIDGE_OWNS_EOR_SOURCES ON)"
subdir = 'add_subdirectory("${CMAKE_CURRENT_SOURCE_DIR}/.."'
assert marker in RECOMP, "direct XEX build must declare bridge source ownership"
assert RECOMP.index(marker) < RECOMP.index(subdir), (
    "bridge ownership must be set before native_port is configured"
)

bridge_start = RECOMP.index("add_library(hulk_xex_eor_bridge STATIC")
bridge_end = RECOMP.index("target_link_libraries(hulk_xex_eor_bridge", bridge_start)
bridge_block = RECOMP[bridge_start:bridge_end]
owned_sources = (
    "../src/eor_xdk_hook_bridge.cpp",
    "../src/eor_xex_host_bridge.cpp",
    "../src/eor_xdk_fmod_bridge.cpp",
    "../src/eor_win32_startup.cpp",
    "../src/eor_xdk_guest_memory.cpp",
)
for source in owned_sources:
    assert source in bridge_block, f"bridge library lost expected source: {source}"

startup_guard = re.search(
    r"if\(NOT HULK_XEX_DIRECT_BRIDGE_OWNS_EOR_SOURCES\)\s*"
    r"target_sources\(incredible_hulk PRIVATE src/eor_win32_startup\.cpp\)\s*endif\(\)",
    NATIVE,
)
assert startup_guard, "startup source must not be compiled twice in direct XEX mode"

bridge_guard = re.search(
    r"if\(HULK_XEX_DIRECT_BRIDGE_OWNS_EOR_SOURCES\)(.*?)else\(\)(.*?)endif\(\)",
    NATIVE,
    re.S,
)
assert bridge_guard, "native_port must distinguish direct XEX bridge ownership"
owned_branch, legacy_branch = bridge_guard.groups()
for source in (
    "src/eor_xdk_hook_bridge.cpp",
    "src/eor_xdk_guest_memory.cpp",
    "src/eor_xdk_fmod_bridge.cpp",
    "src/eor_xex_host_bridge.cpp",
):
    assert source not in owned_branch, f"duplicate source remains in direct branch: {source}"
    assert source in legacy_branch, f"legacy NativeX source path lost: {source}"
assert '"${_hulk_hooks}"' in owned_branch, "generated USA hook table must remain executable-owned"
print("[HULK/XEX-EOR-SOURCE-OWNERSHIP] bridge sources have one owner; generated hooks remain linked.")
