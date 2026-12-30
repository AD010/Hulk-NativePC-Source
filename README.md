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
| `.github/workflows/` | The NativePC Windows validation workflow and the separate original PC2008 bridge workflow. |

The CI folder is intentionally kept at its existing paths for now: the workflow, CMake projects, build scripts and Python test imports reference these files directly. Its contents are now indexed in `ci/README.md`; a mass move without a complete path migration and source-preflight pass would break the build.

## Why this tree is larger than Project Gamma

[Project-Gamma](https://github.com/GenryTheFox0/Project-Gamma) has a much smaller, product-facing tree (101 tree entries at the reviewed main snapshot). Its own [BUILD.md](https://github.com/GenryTheFox0/Project-Gamma/blob/main/BUILD.md) states that it is a Windows frontend, offline importer/updater and renderer patch for an already existing recompilation; it does not include the game executable, original archives or generated PPC sources and builds against another repository's game base and ReXGlue SDK. It is therefore not a like-for-like replacement for this repository.

Those entry counts are a historical snapshot, not current tree counts. Much of `ci/` is small regression code and paired patch fixtures, not duplicate game implementations. Redundant files are removed only after a complete path/SHA comparison; unique source evidence, checkpoints and regression tests are retained.

## Latest NativePC evidence — 2026-12-28

- Public `main` source integration snapshot: `4569cf80038a709a27babd440ef9e9626e95e09c` (the following commits update status documentation only). The history consolidation commit `023e409f4279628404cb3445826dcab9141718ed` makes all 33 existing non-main branch heads reachable from `main`; their commits are preserved, not discarded.
- The original IND/ARC migration is now integrated into the production EoR/Vulkan source path: startup authenticates the USA archive family; the live resource bridge reads the original indexed model and texture archives; CMake builds the direct archive/texture-residency provider.
- HPK/DDS packages remain optional offline caches. The active archive-backed renderer and runtime ZIP verifier no longer require `models.hpk` or `textures.hpk`. The proprietary original archives remain user-supplied and are not committed or embedded in the public repository.
- The current source still does not provide a complete standalone native game: the active EoR bridge retains XDK-captured Draw provenance; native WinMain/game lifecycle, full gameplay simulation, independent scene/Draw production and authentic gameplay Present remain open. This source integration is not a playable build.
- No new Windows build, local preflight, EXE/ZIP creation or game launch was run on this revision. Earlier Actions results apply only to their own older source SHAs.
- GitHub currently lists 34 refs total (main plus 33 historical refs) and no open PRs. Every historical tip is already in main's ancestry. The available GitHub connection cannot issue ref deletions; physical removal remains outstanding through the repository Branches page. No local Git installation is required.
- The NativePC Windows workflow runs only the zero-Xbox `native_host` job on source pushes to `main` when CI or `native_port/` sources change. Manual dispatch also exposes `native_recomp_candidate`, a separate transitional XEXRecomp/PPC/XDK QA job; it is not the final native runtime.
- The original PC2008 x86/D3D9 bridge remains in `.github/workflows/hulk-pc2008-bridge.yml` and is not part of the NativePC workflow.
- `pc2008_mod/` and the private PC2008 bridge were not changed.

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
