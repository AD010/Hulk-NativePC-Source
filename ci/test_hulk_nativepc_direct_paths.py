"""Regression guard for Windows Ninja MAX_PATH in the standalone Diligent build.

The previous workspace layout produced raw /showIncludes dependency paths longer
than the legacy Windows path limit. Ninja's MSVC dependency scanner then failed
with the literal error "path too long", although replaying clang-cl directly
succeeded. Keep the compiler input and build trees under RUNNER_TEMP.
"""
from __future__ import annotations

from pathlib import Path

RUNNER_TEMP = r"D:\a\_temp"
DILIGENT_ROOT = RUNNER_TEMP + r"\hulk-diligent-core"
BUILD_DIR = RUNNER_TEMP + r"\hulk-nativepc-build"

INCLUDE_WITNESS = (
    r"\Graphics\GraphicsAccessories\interface"
    r"\../../../Common/interface"
    r"\../../Graphics/GraphicsEngine/interface"
    r"\../../../Common/interface"
    r"\../../Primitives/interface/DefineInterfaceHelperMacros.h"
)
OBJECT_WITNESS = (
    r"\hulk_native_eor\hulk_native_eor_diligent"
    r"\Graphics\GraphicsAccessories\CMakeFiles"
    r"\Diligent-GraphicsAccessories.dir\src\ColorConversion.cpp.obj"
)
PDB_WITNESS = (
    r"\hulk_native_eor\hulk_native_eor_diligent"
    r"\Graphics\GraphicsAccessories\CMakeFiles"
    r"\Diligent-GraphicsAccessories.dir\Diligent-GraphicsAccessories.pdb"
)
PATH_BUDGET = 240


def main() -> int:
    builder = (Path(__file__).with_name("build_hulk_nativepc_direct.ps1")).read_text(
        encoding="utf-8"
    )
    required = (
        "$BuildDir = Join-Path $env:RUNNER_TEMP 'hulk-nativepc-build'",
        "$DiligentRoot = Join-Path $env:RUNNER_TEMP 'hulk-diligent-core'",
    )
    for line in required:
        if line not in builder:
            raise SystemExit(f"direct build path policy missing: {line}")

    stack_test_sources = (
        "ci/eor_native_havok_thread_memory_test.cpp",
        "eor_havok_native_thread_memory.cpp",
        "eor_havok_native_backend.cpp",
        "eor_havok_native_heap.cpp",
        "[HULK/NATIVE-HAVOK-STACK]",
    )
    stack_test_position = builder.find(stack_test_sources[0])
    xex_config_position = builder.find("Copy-Item -LiteralPath $GameXex")
    if stack_test_position < 0 or xex_config_position < 0 or stack_test_position >= xex_config_position:
        raise SystemExit("independent Havok stack regression must run before XEX guest staging")
    for token in stack_test_sources[1:]:
        if token not in builder:
            raise SystemExit(f"independent Havok stack regression source/marker missing: {token}")

    provider_test_sources = (
        "ci/eor_native_havok_fixed_provider_test.cpp",
        "eor_havok_native_memory_context.cpp",
        "eor_havok_native_packfile_image.cpp",
        "eor_havok_native_thread_memory.cpp",
        "[HULK/NATIVE-HAVOK-ROOT]",
    )
    provider_test_position = builder.find(provider_test_sources[0])
    if provider_test_position < stack_test_position or provider_test_position >= xex_config_position:
        raise SystemExit("root provider regression must run after stack tests and before XEX staging")
    for token in provider_test_sources[1:]:
        if token not in builder:
            raise SystemExit(f"independent root provider regression source/marker missing: {token}")

    for test_marker in (
        "Invoke-CheckedWithSafeDiagnostics 'clang++'",
        "-FailureLabel 'Native x64 Havok thread-memory regression compile'",
        "-FailureLabel 'Native x64 Havok thread-memory regression execution'",
        "-FailureLabel 'Native x64 Havok root-provider regression compile'",
        "-FailureLabel 'Native x64 Havok root-provider regression execution'",
        "[HULK/NATIVE-COMPILE]",
        "[HULK/NATIVE-COMPILE-CONTEXT]",
    ):
        if test_marker not in builder:
            raise SystemExit(f"safe native Havok diagnostic path missing: {test_marker}")

    cmake = (Path(__file__).resolve().parents[1] / "native_port/CMakeLists.txt").read_text(
        encoding="utf-8"
    )
    production_anchor = "function(hulk_add_eor_native_gpu_target)"
    if production_anchor not in cmake:
        raise SystemExit("production EoR CMake target missing")
    production = cmake.split(production_anchor, 1)[1].split("endfunction()", 1)[0]
    for token in (
        "hulk_add_eor_native_resources_target()",
        "hulk_add_original_archive_compat()",
        "src/eor_diligent_xenos_textures.cpp",
        "src/eor_diligent_original_texture_residency.cpp",
        "src/eor_native_archive_game_data.cpp",
        "hulk_original_archive_compat",
    ):
        if token not in production:
            raise SystemExit(f"native IND/ARC production provider missing: {token}")
    for forbidden in (
        "hulk_eor_native_pc_gpu",
        "hulk_add_eor_native_pc_gpu_target()",
        "eor_diligent_pc_eor_residency.cpp",
        "models.hpk",
        "textures.hpk",
    ):
        if forbidden in production:
            raise SystemExit(f"HPK cache leaked into standard renderer target: {forbidden}")
    if "target_link_libraries(incredible_hulk PRIVATE hulk_eor_native_pc_gpu)" in cmake:
        raise SystemExit("Shipping executable still links the HPK/DDS cache target")

    catalog = (Path(__file__).resolve().parents[1] /
               "native_port/src/eor_native_archive_game_data.cpp").read_text(encoding="utf-8")
    for token in (
        "source::FindGraphicsArchives(root_)",
        "Index::LoadPinnedUsaGraphicsArchive(found->index)",
        "models->second.size()!=4174u",
        "textures->second.size()!=6669u",
        "streams->second.size()!=5836u",
        "ArchiveCoversIndexedGroup(models->second,found->models)",
        "ArchiveCoversIndexedGroup(textures->second,found->textures)",
        "ArchiveCoversIndexedGroup(streams->second,found->streams)",
        "OriginalXboxTextureAssets::OpenPinnedUsa",
        "std::make_unique<ArchiveModelSource>",
        "std::make_unique<gpu::DiligentOriginalTextureResidency>",
    ):
        if token not in catalog:
            raise SystemExit(f"direct original IND/ARC provider contract missing: {token}")
    print("[HULK/NATIVE-PC-ASSETS] production renderer uses authenticated INDEX.IND + original ARC sources; HPK/DDS target is excluded")

    bridge = (Path(__file__).resolve().parents[1] /
              "native_port/src/eor_xdk_hook_bridge.cpp").read_text(encoding="utf-8")
    for token in (
        "source::GraphicsArchivePaths original_archives",
        "textures::OriginalXboxTextureAssets original_texture_assets",
        "gpu::DiligentOriginalTextureResidency textures",
        "OriginalXboxTextureAssets::OpenPinnedUsa",
        "candidates->LoadFromOriginalXboxArchive",
        "std::make_unique<world::ArchiveModelSource>",
    ):
        if token not in bridge:
            raise SystemExit(f"active renderer is not using original indexed ARC resources: {token}")
    for forbidden in (
        "NativePcPackageModelSource",
        "NativePcTexturePackage",
        "DiligentNativePcEorTextureResidency",
        "models.hpk",
        "textures.hpk",
        "InstallNativePcPackageRoot",
        "g_native_pc_package_root",
    ):
        if forbidden in bridge:
            raise SystemExit(f"active renderer retains a converted HPK runtime dependency: {forbidden}")

    startup = (Path(__file__).resolve().parents[1] /
               "native_port/recompiler/src/common/hulk_native_eor_host.cpp").read_text(encoding="utf-8")
    if "InstallNativePcPackageRoot" in startup or "models.hpk" in startup or "textures.hpk" in startup:
        raise SystemExit("launcher still requires converted HPK assets")
    if "FindGraphicsArchives" not in startup:
        raise SystemExit("launcher does not verify the original indexed USA ARC family")
    print("[HULK/NATIVE-PC-ASSETS] active worker and launcher load original IND/ARC directly; no HPK startup dependency")

    measured = {
        "Diligent include dependency": DILIGENT_ROOT + INCLUDE_WITNESS,
        "Diligent object output": BUILD_DIR + OBJECT_WITNESS,
        "Diligent PDB output": BUILD_DIR + PDB_WITNESS,
    }
    for label, value in measured.items():
        if len(value) >= PATH_BUDGET:
            raise SystemExit(
                f"{label} exceeds safe Windows path budget: {len(value)} >= {PATH_BUDGET}"
            )
        print(f"[HULK/DIRECT-PATHS] {label}: {len(value)}/{PATH_BUDGET}")

    old_diligent = (
        r"D:\a\Hulk-NativePC-Source\Hulk-NativePC-Source"
        r"\native_port\out\direct-nativepc-deps\diligent-core"
    )
    old_path = old_diligent + INCLUDE_WITNESS
    if len(old_path) <= 260:
        raise SystemExit(
            f"regression fixture no longer reproduces old overlong path: {len(old_path)}"
        )
    print(f"[HULK/DIRECT-PATHS] prior layout reproduced: {len(old_path)} characters")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
