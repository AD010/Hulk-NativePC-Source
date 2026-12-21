# NativePC — Windows x64 direct XEXRecomp + EoR Vulkan

This directory contains the Windows x64 NativePC host, guest/runtime integration, EoR Vulkan renderer, shader/material/asset readers and technical evidence. Original game data, the USA XEX, decoded PPC images and owner-only shader banks remain in private storage.

## Active build entrypoint

The current direct NativePC runtime candidate is built through:

- Workflow: `.github/workflows/hulk-free-windows.yml` (single project workflow).
- Orchestrator: `ci/build_hulk_nativepc_direct.ps1`.
- Direct guest CMake project: `native_port/recompiler/CMakeLists.txt`.
- Guest configuration/profile: `native_port/recompiler/config/game.toml` and `profile/6534/`.
- EoR/Vulkan host and renderer: `native_port/src/`, composed through the parent `native_port/CMakeLists.txt` in `HULK_NATIVE_EOR_VULKAN_ONLY` mode.
- Runtime/package contract: `native_port/recompiler/NATIVEPC-RUNTIME-README.txt`.

The direct CMake target is `incredible_hulk.exe`. It embeds a normalized USA guest image into the PE at build time; the installed game does not require a loose `default.xex` loader file. The player still supplies the matching USA game-data root (INDEX.IND/ARC assets); the current runtime candidate is not yet a self-contained retail-data installation.

## Important status boundary

The current build is a **runtime candidate**, not a certified pure-native rewrite. It runs translated USA PPC guest code and uses host implementations for guest kernel/XAM/XDK contracts. Transitional compatibility components remain in the direct CMake composition (guest ABI, XMA/audio and original archive providers). Do not describe it as ReX-free, Xbox-service-free or fully native until those boundaries are replaced and verified.

Build #970 (Actions run 50777161373) completed the configured Windows compile/package job. The workflow did not launch the packaged EXE. The user-supplied log dated 2026-12-21 shows a manual run that initialized the standalone Vulkan host, booted the embedded USA guest, opened game archives and started guest threads; it stops before the first recorded original frame. See [startup log analysis](analysis/BUILD_LOG_2026-12-21.md), [direct runtime audit](analysis/DIRECT_RUNTIME_AUDIT_2026-12-21.md), and [BUILD_STATUS.md](../BUILD_STATUS.md).

## Source tree map

| Path | Responsibility |
| --- | --- |
| `recompiler/` | Active XEXRecomp direct guest project: pinned SDK setup, USA 6534 profile, source overrides, code generation, host bridge and runtime package contract. |
| `src/` | Windows host, EoR Vulkan renderer, guest bridge, resource providers, XDK capture and native subsystems. |
| `shaders/` | Source-side shader resources and renderer support; private original shader banks are not stored here. |
| `analysis/` | Decompilation resumes, startup/build evidence and subsystem-specific static/reproducer findings. |
| `docs/` | Architecture decisions, historical evidence, subsystem references and archived documentation. |
| `tests/` | NativePort-specific focused tests. Most shared cross-component regression executables live in the repository-level `ci/` directory; see [ci/README.md](../ci/README.md). |
| `thirdparty/` | Pinned/licensed source dependencies or patch metadata; generated build trees are ignored. |
| `dev/` | Opt-in diagnostics and the legacy NativeX profile area. Not a release payload. |

## Legacy build material — retained, not the active direct Release path

`BUILD_WINDOWS.cmd`, `BUILD_WINDOWS.ps1`, the legacy ReXGlue/NativeX CMake branches, `generated/rexglue.cmake`, `indirect_funcs.toml`, `missing_funcs.toml`, `incredible_hulk_manifest.toml` and `native_hook_addresses.txt` belong to the historical/developer NativePort pipeline and its NativeX/PM4 investigations. Some of these files are consumed by the legacy builder and its code generator; they are not disposable merely because the current direct guest target uses a different CMake entrypoint.

The prior `native_port/README.md` describing that pipeline has been preserved at [docs/archive/LEGACY_NATIVEPORT_README_2026-12-21.md](docs/archive/LEGACY_NATIVEPORT_README_2026-12-21.md). Do not use its build command as the current direct NativePC build instruction.

## Engineering acceptance

A successful compile/ZIP is not gameplay acceptance. The release candidate still needs a complete authentic EoR Draw/material/shader/texture/depth/resolve/Present frame, correct pixels, native menu/input/camera, display/focus/Alt+Tab, Havok world/solver/TLS, audio routing, save/reload, runtime dependency audit and sustained gameplay validation. Never add empty HLE stubs to reduce the missing-import count; recover each USA ABI and caller behavior first.

Read [MASTER_HANDOFF.md](../MASTER_HANDOFF.md), [HULK_CONTINUITY_INDEX.md](../HULK_CONTINUITY_INDEX.md), [KNOWN_BLOCKERS.md](../KNOWN_BLOCKERS.md), and [RESEARCH_INDEX.md](../RESEARCH_INDEX.md) before changing the architecture.
