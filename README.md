# The Incredible Hulk — Windows NativePC and PC2008 projects

This repository contains two separate Windows game workstreams plus their reverse-engineering evidence and reproducible engineering tools. It is not a single small installer repository. The two game targets have different executable formats, ABIs, renderers, asset paths and physics/audio boundaries; keep them separate.

## Start here

**New contributors and coding agents must read [MASTER_HANDOFF.md](MASTER_HANDOFF.md) first.**

- [Master handoff](MASTER_HANDOFF.md)
- [Cross-session continuity index](HULK_CONTINUITY_INDEX.md)
- [Research/evidence index](RESEARCH_INDEX.md)
- [Build status](BUILD_STATUS.md)
- [Known blockers](KNOWN_BLOCKERS.md)
- [Decompilation status](DECOMPILATION_STATUS.md)
- [No-repeat protocol](NO_REPEAT.md)
- [Agent instructions](AGENTS.md) · [single-branch policy](BRANCH_POLICY.md)

## Product workstreams

- **NativePC — standalone Windows x64:** the final target is one native Windows game runtime using verified USA game logic, native Win32 services and the independent EoR/Vulkan renderer. XEX/PPC guest execution, XDK/XAM/XboxKrnl, Xenos PM4/EDRAM, ReXGlue and NativeX are not permitted in the final runtime. Historical guest/recompiler and compatibility sources remain research inputs, not alternate final builds.
- **Classic PC2008 Bridge — Windows x86, original D3D9 game:** `pc2008_mod/` contains the ASI/input-proxy and resource bridge. It is separate from the NativePC renderer and the nested historical PPC/XEX research; do not mix its guest layouts or raw Xenos shader paths into NativePC.
- **Reverse engineering and asset matching:** source evidence, callsite inventories, decompilation ledgers, binary/ABI reproducers and asset-cooking tools support the two products. They are evidence/tooling, not additional game executables.

## Repository layout

| Path | Purpose |
| --- | --- |
| `native_port/` | NativePC host/renderer, converted assets, native CPU/Havok work, resumes and technical evidence. The nested `recompiler/` directory is historical PPC/XEX research only, not the final product runtime. |
| `pc2008_mod/` | Separate original-PC x86/D3D9 bridge, its profiles, source, tests, tools and delivery docs. |
| `ci/` | Shared source gates, regression tests/fixtures, import/package audits, reverse-engineering utilities and private build orchestration. See [ci/README.md](ci/README.md). |
| `tools/` | Repository-level inspection and engineering utilities. |
| `.github/workflows/` | The existing single Windows workflow; do not add duplicate build workflows. |

The CI folder is intentionally kept at its existing paths for now: the workflow, CMake projects, build scripts and Python test imports reference these files directly. Its contents are now indexed in `ci/README.md`; a mass move without a complete path migration and source-preflight pass would break the build.

## Why this tree is larger than Project Gamma

[Project-Gamma](https://github.com/GenryTheFox0/Project-Gamma) has a much smaller, product-facing tree (101 tree entries at the reviewed main snapshot). Its own [BUILD.md](https://github.com/GenryTheFox0/Project-Gamma/blob/main/BUILD.md) states that it is a Windows frontend, offline importer/updater and renderer patch for an already existing recompilation; it does not include the game executable, original archives or generated PPC sources and builds against another repository's game base and ReXGlue SDK. It is therefore not a like-for-like replacement for this repository.

Those entry counts are a historical snapshot, not current tree counts. Much of `ci/` is small regression code and paired patch fixtures, not duplicate game implementations. Redundant files are removed only after a complete path/SHA comparison; unique source evidence, checkpoints and regression tests are retained.

## Latest NativePC evidence — 2026-12-28

- Public `main` source HEAD before the cleanup is `73e402e31b6c767d206f738d19baaa6eb9b07bfa`. The Windows workflow is manual-dispatch-only; do not re-enable push-triggered builds.
- The duplicate root-level `xexrecomp_port/` tree was removed after comparing all 70 blobs against the fuller `native_port/recompiler/` tree: 42 byte-identical, 16 divergent copies and 12 root-only files. The nested research tree is preserved unchanged and remains explicitly non-product PPC/XEX/XDK research.
- Offline asset export is recorded in [NATIVEPC_RESOURCE_EXPORT_2026-12-28.md](native_port/docs/NATIVEPC_RESOURCE_EXPORT_2026-12-28.md): 3,806 geometry-bearing models, 6,669 indexed textures and 5,194 valid AOT SPIR-V modules. Package verification found zero missing texture candidates; all 5,194 modules passed `spirv-val --target-env vulkan1.1`. The model, texture and shader payload hashes and install layout are in that checkpoint. Binary payloads are private; they are not committed to Git, and Library upload was rejected because its storage quota was full.
- The current `HULK_NATIVE_EOR_VULKAN_ONLY=ON` + `HULK_NATIVE_EOR_PC_GPU_ONLY=ON` path builds Win32/Vulkan host libraries, normalized HPK/AOT resource code and CPU regressions. It still has no standalone game application target and does not produce a playable `incredible_hulk.exe` or game ZIP.
- `NativePcGameRuntime` currently owns the package catalog, Vulkan residency and asynchronous model stream; the native WinMain/game lifecycle, recovered gameplay simulation, independent scene/material Draw producer and authentic game Vulkan Present remain unimplemented.
- Havok CP360/CP367 and CP372–CP377 add bounded CPU-task, JobPop and queue translations/tests. They do not complete the worker task graph, hkpWorld/solver, collision/destruction or gameplay acceptance.
- Windows Actions run [#1376](https://github.com/AD010/Hulk-NativePC-Source/actions/runs/52345593106) failed overall in the experimental XEXRecomp QA job on an earlier revision. The NativePC resource/host job passed on its preceding source snapshot. The later workflow edit restored manual-only triggering; no fresh build or gameplay launch is claimed for `73e402e31b6c767d206f738d19baaa6eb9b07bfa`.
- `pc2008_mod/` and the private PC2008 bridge were not modified.


### Earlier direct-runtime evidence — 2026-12-21

- Windows Build #970, [Actions run 50777161373](https://github.com/AD010/Hulk-NativePC-Source/actions/runs/50777161373), completed the configured compile/package job. That workflow did not launch the packaged EXE.
- The subsequently supplied startup log shows the manual executable initializing the EoR Vulkan host, booting the embedded USA guest, opening USA game archives and starting guest threads. It also reports 38 unresolved XAM/Xbox kernel function imports. The log stops before a first original EoR frame and contains no process exit/exception code.
- The 38 imports are not a proven cause of the next failure. Private CP271/CP272 caller inventories show that eight of the missing XAM imports have direct PPC `BL` callsites (11 callsites total); indirect call paths for the remaining imports still need review. The direct CMake import audit currently reports but does not fail on missing exports, and the pinned guest resolver binds a trap stub for each unresolved ordinal. Do not add guessed no-op stubs.
- Read [startup log analysis](native_port/analysis/BUILD_LOG_2026-12-21.md), [direct runtime audit](native_port/analysis/DIRECT_RUNTIME_AUDIT_2026-12-21.md), and [BUILD_STATUS.md](BUILD_STATUS.md) for the evidence boundary.

## Engineering and data policy

- `main` is the only writable branch. Follow [BRANCH_POLICY.md](BRANCH_POLICY.md); do not create task branches, worktrees, duplicate repositories or parallel workflows.
- Keep proprietary game bytes, XEX/XEXP, ARC/IND files, mapped images, private shader banks, game-bearing captures and credentials in owner-controlled private storage.
- Do not repeat extraction or matching already recorded in the continuity/research indexes. Restore authenticated outputs from their exact private locator and verify hashes.
- Do not add fake-success HLEs, placeholder resources, guessed ABIs or weakened tests.
- A static scan, unit test, compile/ZIP or process start is not gameplay acceptance. Label each evidence level precisely.
- Do not dispatch a manual Release or publish an unvalidated ZIP to investigate a startup gap.
