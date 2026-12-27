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
- **Classic PC2008 Bridge — Windows x86, original D3D9 game:** `pc2008_mod/` contains the ASI/input-proxy and resource bridge. This is not the XEX recomp and must not share guest layouts or raw Xenos shader paths.
- **Reverse engineering and asset matching:** source evidence, callsite inventories, decompilation ledgers, binary/ABI reproducers and asset-cooking tools support the two products. They are evidence/tooling, not additional game executables.

## Repository layout

| Path | Purpose |
| --- | --- |
| `native_port/` | NativePC host/renderer, direct XEXRecomp guest project, older NativePort/NativeX engineering path, resumes and technical evidence. |
| `pc2008_mod/` | Separate original-PC x86/D3D9 bridge, its profiles, source, tests, tools and delivery docs. |
| `ci/` | Shared source gates, regression tests/fixtures, import/package audits, reverse-engineering utilities and private build orchestration. See [ci/README.md](ci/README.md). |
| `tools/` | Repository-level inspection and engineering utilities. |
| `.github/workflows/` | The existing single Windows workflow; do not add duplicate build workflows. |

The CI folder is intentionally kept at its existing paths for now: the workflow, CMake projects, build scripts and Python test imports reference these files directly. Its contents are now indexed in `ci/README.md`; a mass move without a complete path migration and source-preflight pass would break the build.

## Why this tree is larger than Project Gamma

[Project-Gamma](https://github.com/GenryTheFox0/Project-Gamma) has a much smaller, product-facing tree (101 tree entries at the reviewed main snapshot). Its own [BUILD.md](https://github.com/GenryTheFox0/Project-Gamma/blob/main/BUILD.md) states that it is a Windows frontend, offline importer/updater and renderer patch for an already existing recompilation; it does not include the game executable, original archives or generated PPC sources and builds against another repository's game base and ReXGlue SDK. It is therefore not a like-for-like replacement for this repository.

At the reviewed Hulk main snapshot, the tree had about 2,449 entries, including roughly 941 under `native_port/`, 708 under `ci/` and 716 under `pc2008_mod/`. Much of `ci/` is small regression code and paired patch fixtures, not duplicate game implementations. The immediate cleanup is to make the active/legacy paths and test ownership explicit; physical moves/deletions require a full reference migration and passing source preflight. No research or test files are deleted merely to imitate a smaller frontend repository.

## Latest NativePC evidence — 2026-12-27

- Public `main` was verified at `93d2b9cbc04a7b80ba11fa3611c44983947170ea` after integrating the XMA2 packet-reader and GAMMA shader-identity research branches.
- Windows Actions [#1338](https://github.com/AD010/Hulk-NativePC-Source/actions/runs/52177002411) passed on that exact revision. The result covers the configured Vulkan host, normalized HPK/DDS PC GPU/resource path and native CPU tests. It creates no game executable, ZIP or release candidate and does not demonstrate a real game frame or gameplay.
- The research merge adds 11 source-only files. The XMA2 reader and GAMMA tools are not production runtime integrations.
- The native PC-GPU asset path is still HPK-based; the original IND/ARC catalog from the historical preservation branch is not safely integrated. See [current branch disposition and blockers](BUILD_STATUS.md#branch-disposition).
- Branch refs remain on GitHub, including three refs used by open PRs #4, #5 and #6. No refs were deleted because the available GitHub connection has no branch-delete operation.
- `pc2008_mod/` was not changed. The local source preflight was not run in this session.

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
