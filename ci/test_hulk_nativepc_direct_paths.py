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
    production_anchor = "    hulk_add_eor_native_gpu_target()\n    if(WIN32 AND HULK_EOR_ONLY)"
    if production_anchor not in cmake:
        raise SystemExit("production EoR CMake path anchor missing")
    production = cmake.split(production_anchor, 1)[1].split("    if(NOT WIN32)", 1)[0]
    for line in (
        "hulk_add_eor_native_pc_gpu_target()",
        "target_link_libraries(incredible_hulk PRIVATE hulk_eor_native_pc_gpu)",
    ):
        if line not in production:
            raise SystemExit(f"NativePC package GPU target is not linked by production: {line}")
    print("[HULK/NATIVE-PC-ASSETS] package GPU library is part of the production Windows game target")

    dds_upload = (Path(__file__).resolve().parents[1] /
                  "native_port/src/eor_diligent_pc_dds_upload.cpp").read_text(encoding="utf-8")
    dds_type = (Path(__file__).resolve().parents[1] /
                "native_port/src/eor_diligent_pc_texture.h").read_text(encoding="utf-8")
    if "RefCntAutoPtr<Diligent::ITexture> texture;" not in dds_type:
        raise SystemExit("NativePC DDS texture owner type changed")
    if "host_device->CreateTexture(desc,&data,&out.texture);" not in dds_upload:
        raise SystemExit("NativePC DDS upload no longer writes the declared texture owner")
    if "if(!out.texture || !out.SRV()" not in dds_upload or "out.host_texture" in dds_upload:
        raise SystemExit("NativePC DDS upload result validation references the wrong owner")
    print("[HULK/NATIVE-PC-ASSETS] DDS uploader validates the declared texture owner and mip count")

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
