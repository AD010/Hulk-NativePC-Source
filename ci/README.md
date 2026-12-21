# CI, tests and engineering utilities

This directory is the repository's shared engineering/test area. It contains the active NativePC build entrypoint, regression executables and fixtures, source-policy checks, import/package audits, reverse-engineering utilities and a number of historical patchers. It is **not** a second game source tree and its file count is not a measure of unfinished code.

## Active NativePC build path

- `.github/workflows/hulk-free-windows.yml` is the single Windows workflow.
- `build_hulk_nativepc_direct.ps1` is the build orchestrator used for the current direct XEXRecomp NativePC candidate.
- Its CMake source is `native_port/recompiler/CMakeLists.txt`. That target builds the USA guest image and links the existing EoR Vulkan host from `native_port/`.
- The parent `native_port/CMakeLists.txt` remains part of this composition: the direct configuration uses its Vulkan-only/host-library path. Its separate legacy ReXGlue/NativeX sections must not be confused with the direct target.
- `run_hulk_source_preflight.py` extracts the existing source-validation workflow step; it is not a source-only Release or game launch.

The direct target currently has a report-only USA import audit: CMake invokes `audit_usa_import_surface.py --json` without `--require-zero`, so the build can complete while missing imports remain bound to runtime trap stubs. The pinned XEXRecomp `dispatch.cpp` assigns `MissingStub` for unresolved imports; a guest call logs its LR caller and traps/aborts. This gate must become fail-closed after the required native HLEs are implemented, not by adding empty stubs. The direct target is currently a runtime candidate, not a fully certified native rewrite. Read `native_port/recompiler/NATIVEPC-RUNTIME-README.txt` and `native_port/analysis/BUILD_LOG_2026-12-21.md` for its actual boundaries and latest user-supplied startup evidence.

## Main groups

| Group | Typical names | Purpose |
| --- | --- | --- |
| Regression tests and fixtures | `test_*.py`, `*_test.cpp`, `*_test.h` | Source/ABI/parser/runtime regression cases. Many C++ headers are included into one or more focused test executables. |
| Audits and verification | `audit_*.py`, `verify_*.py`, `validate_*.py`, `check_*.py` | Compare source, generated imports, package dependencies, ABI evidence and pinned assets. |
| Reverse-engineering tools | `hulk_*.py`, `ghidra_*.py`, `diff_*.py`, `map_*.py`, `match_*.py` | Reproducible inspections, static matching, callgraph extraction and differential probes. They are not necessarily part of every Release build. |
| SDK/source patchers | `patch_*.py` | Apply narrowly anchored transformations to a pinned SDK/source tree. Their paired test fixtures validate anchors, idempotence and expected output. Some are active in the direct CMake path; others are historical or belong to NativeX/ReXGlue QA. Check their actual call sites before changing or removing them. |
| Build and private staging | `build_hulk_nativepc_direct.ps1`, `prepare_*.ps1`, `stage_*.py`, `private_*.py` | Orchestrate Windows build phases and access owner-controlled inputs without committing proprietary game bytes. |

## Why the directory is not being mass-moved

The current workflow, PowerShell builder, CMake files and Python tests reference paths under `ci/` directly. Some test files are included by other tests; patchers are referenced by pinned SDK setup steps; private staging scripts are called by workflow steps. Moving hundreds of files into new folders without a complete path/import migration would break the source gate and build.

For that reason this cleanup adds a map and labels the active path; it does not delete or relocate source/test files based on filename or age. A later physical reorganization must update every reference, preserve test module imports, run the required source preflight on the exact resulting HEAD, and prove the existing workflow still resolves the same scripts. The required runner includes Python 3.12, Git, PowerShell 7 and clang++.

## Cleanup rules

1. Before deleting a file, search the complete repository for its path, module imports, CMake/PowerShell invocations and workflow references.
2. Keep a patcher with its regression fixture until the transformation is proven retired and no build/configuration path invokes it.
3. Keep reverse-engineering scripts and evidence locators even when they are not Release inputs; they make the source work reproducible.
4. Keep original game data, XEX/XEXP, ARC/IND payloads, generated PPC source, private mapped images and game-bearing captures in private storage.
5. Do not create duplicate CI workflows or another build entrypoint to make the directory look smaller.

The `pc2008_mod/` tree is a separate original Win32/x86/D3D9 bridge. Its tests/build tools live in that project's own directories and must not be folded into NativePC.
