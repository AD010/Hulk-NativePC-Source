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

# The direct XEX executable must not compile host TUs already owned by
# hulk_native_core. The SDK's add_xex_image() compiles XEX_HOST_SOURCES
# directly into incredible_hulk; hulk_native_core is linked transitively via
# hulk_eor_native_resources -> hulk_eor_native_gpu -> hulk_xex_eor_bridge.
core_start = NATIVE.index("add_library(hulk_native_core STATIC")
core_end = NATIVE.index("\\n)", core_start)
core_block = NATIVE[core_start:core_end]
for source in ("src/launcher/native_input_map.cpp", "src/eor_guest_memory.cpp"):
    assert source in core_block, f"hulk_native_core must own shared host source: {source}"

assert not re.search(
    r"list\\(APPEND XEX_HOST_SOURCES[\\s\\S]*?native_input_map\\.cpp",
    RECOMP,
), "native_input_map.cpp must not be compiled again by add_xex_image()"
assert not re.search(
    r"target_sources\\(incredible_hulk PRIVATE\\s+\\.\\./src/eor_guest_memory\\.cpp",
    RECOMP,
), "eor_guest_memory.cpp must not be compiled again directly into incredible_hulk"

for required_link in (
    "target_link_libraries(hulk_eor_native_resources PUBLIC hulk_native_core)",
    "target_link_libraries(hulk_eor_native_gpu PUBLIC",
    "target_link_libraries(hulk_xex_eor_bridge PUBLIC hulk_eor_native_gpu)",
    "target_link_libraries(incredible_hulk PRIVATE hulk_xex_eor_bridge)",
):
    assert required_link in NATIVE or required_link in RECOMP, (
        f"shared host source owner is not linked transitively: {required_link}"
    )

print("[HULK/XEX-EOR-SOURCE-OWNERSHIP] bridge sources have one owner; generated hooks remain linked.")
