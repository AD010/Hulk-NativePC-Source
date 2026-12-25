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
core_end = NATIVE.index("\n)", core_start)
core_block = NATIVE[core_start:core_end]
assert "src/launcher/native_input_map.cpp" in core_block, (
    "hulk_native_core must own native input mapping"
)
adapter_start = NATIVE.index("add_library(hulk_xex_compat_core STATIC")
adapter_end = NATIVE.index("\n    )", adapter_start)
adapter_block = NATIVE[adapter_start:adapter_end]
for source in ("src/eor_guest_memory.cpp", "src/eor_xex_runtime_mode.cpp"):
    assert source in adapter_block, f"XEX adapter must own guest-only source: {source}"
    assert source not in core_block, f"native core must not own guest-only source: {source}"

assert not re.search(
    r"(?m)^\s*list\(APPEND XEX_HOST_SOURCES\b",
    RECOMP,
), "shared native_input_map.cpp must not be appended to XEX_HOST_SOURCES"
assert not re.search(
    r"(?m)^\s*target_sources\(incredible_hulk PRIVATE \.\./src/eor_guest_memory\.cpp\)\s*$",
    RECOMP,
), "eor_guest_memory.cpp must not be compiled again directly into incredible_hulk"

legacy_resource_link = NATIVE.split(
    "target_link_libraries(hulk_eor_native_resources PUBLIC", 1
)[1].split(")", 1)[0]
assert "hulk_native_core hulk_eor_native_pc_resources Threads::Threads" in legacy_resource_link, (
    "legacy EoR resource target must reuse the isolated NativePC package layer"
)
pc_start = NATIVE.index("function(hulk_add_eor_native_pc_resources_target)")
pc_end = NATIVE.index("endfunction()", pc_start)
assert "target_link_libraries(hulk_eor_native_pc_resources PUBLIC hulk_native_core)" in NATIVE[pc_start:pc_end]
resources_start = NATIVE.index("function(hulk_add_eor_native_resources_target)")
resources_end = NATIVE.index("endfunction()", resources_start)
gpu_start = NATIVE.index("function(hulk_add_eor_native_gpu_target)")
gpu_end = NATIVE.index("endfunction()", gpu_start)
assert "hulk_xex_compat_core" not in NATIVE[resources_start:resources_end]
assert "hulk_xex_compat_core" not in NATIVE[gpu_start:gpu_end]
assert re.search(
    r"target_link_libraries\(hulk_eor_native_gpu PUBLIC\s+"
    r"hulk_eor_native_resources hulk_native_core",
    NATIVE,
), "EoR GPU library must propagate the shared native-core owner"
assert "target_link_libraries(hulk_xex_eor_bridge PUBLIC" in RECOMP
assert "hulk_eor_native_gpu hulk_xex_compat_core" in RECOMP
assert "hulk_original_archive_compat" in RECOMP
archive_start = NATIVE.index("function(hulk_add_original_archive_compat)")
archive_end = NATIVE.index("endfunction()", archive_start)
archive_block = NATIVE[archive_start:archive_end]
for source in ("src/eor_archive.cpp", "src/eor_usa_index.cpp",
               "src/eor_original_model_assets.cpp", "src/eor_original_texture_assets.cpp",
               "src/eor_original_texture_archive_streams.cpp",
               "src/eor_ui_original_archive_loader.cpp"):
    assert source in archive_block, f"archive adapter lost source: {source}"
    assert source not in NATIVE[resources_start:resources_end], (
        f"original archive source leaked into native resources: {source}"
    )
assert "target_link_libraries(incredible_hulk PRIVATE hulk_xex_eor_bridge)" in RECOMP

print("[HULK/XEX-EOR-SOURCE-OWNERSHIP] bridge sources have one owner; generated hooks remain linked.")


# The direct XEX executable must start/stop the already implemented native
# FMOD/XAudio2 observation service and update it only after the authenticated
# original EventSystem body has run exactly once.
FMOD_HEADER = ROOT / "native_port/src/eor_xdk_fmod_bridge.h"
FMOD_BRIDGE = ROOT / "native_port/src/eor_xdk_fmod_bridge.cpp"
DIRECT_FMOD_HOOKS = ROOT / "native_port/recompiler/src/game/fmod_hooks.cpp"
DIRECT_HOST = ROOT / "native_port/recompiler/src/common/hulk_native_eor_host.cpp"
assert FMOD_HEADER.is_file(), "direct FMOD bridge API header is missing"
header_text = FMOD_HEADER.read_text(encoding="utf-8")
for api in (
    "StartNativeFmodUpdateService",
    "ConfigureNativeFmodSource",
    "StopNativeFmodUpdateService",
    "CaptureOriginalFmodUpdate",
    "FinishOriginalFmodUpdate",
):
    assert api in header_text, f"direct FMOD bridge API is incomplete: {api}"
fmod_text = FMOD_BRIDGE.read_text(encoding="utf-8")
assert "VerifyFmodUpdateBody(read)" in fmod_text
assert "g_native_fmod_enabled.store(true" in fmod_text
hook_text = DIRECT_FMOD_HOOKS.read_text(encoding="utf-8")
hook_match = re.search(
    r"PPC_FUNC\(sub_82841DB0\)\s*\{(.*?)\n\}",
    hook_text,
    re.S,
)
assert hook_match, "direct XEX must wrap the authenticated EventSystem update"
body = hook_match.group(1)
sequence = (
    "CaptureOriginalFmodUpdate(",
    "__imp__sub_82841DB0(ctx, base)",
    "FinishOriginalFmodUpdate(",
)
positions = [body.find(token) for token in sequence]
assert all(p >= 0 for p in positions) and positions == sorted(positions), (
    "FMOD observation must capture before and finish after exactly one original call"
)
host_text = DIRECT_HOST.read_text(encoding="utf-8")
assert "StartNativeFmodUpdateService()" in host_text
assert "ConfigureNativeFmodSource(*assets)" in host_text
assert "StopNativeFmodUpdateService()" in host_text
assert host_text.index("InstallOriginalEorGameAssetRoot(*assets)") < host_text.index(
    "ConfigureNativeFmodSource(*assets)"
), "FMOD catalog must use the authenticated USA game-data root"

assert "static_cast<uint32_t>(ctx.r[3])" in body, (
    "direct XEX hook must pass the guest ABI owner/result words, not a foreign PPCContext layout"
)

direct_cmake_text = (ROOT / "native_port/recompiler/CMakeLists.txt").read_text(encoding="utf-8")
assert "add_xex_image(incredible_hulk default.xex game.toml ${GAME_PARTITIONS} game)" in direct_cmake_text
assert "set(HULK_XEX_SDK_REV f1893f38e089cff4c3e60e44d6e0c8a8f0a0066e)" in direct_cmake_text
assert DIRECT_FMOD_HOOKS.parent.name == "game" and DIRECT_FMOD_HOOKS.is_file(), (
    "FMOD function override must remain in the direct target's game source directory"
)
