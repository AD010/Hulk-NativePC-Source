# The Incredible Hulk — Windows dual-runtime project

This repository contains source code, reverse-engineering tools and build scripts for two separate Windows entrypoints. Original game executables, PC/Xbox archives, mapped images, private shader banks and other copyrighted game-derived bytes remain in owner-controlled private storage.

## Start here

**New contributors and agents must read [MASTER_HANDOFF.md](MASTER_HANDOFF.md) first.** It links the durable cross-chat record, latest build evidence, decompilation and PC2008 resumes, research locations, known blockers and no-repeat rules.

- [Master handoff](MASTER_HANDOFF.md)
- [Cross-session continuity index](HULK_CONTINUITY_INDEX.md)
- [Research/evidence index](RESEARCH_INDEX.md)
- [Decompilation status](DECOMPILATION_STATUS.md)
- [Build status](BUILD_STATUS.md)
- [Known blockers](KNOWN_BLOCKERS.md)
- [No-repeat protocol](NO_REPEAT.md)
- [Agent instructions](AGENTS.md) · [branch policy](BRANCH_POLICY.md)

## Product architecture

- **Classic PC — Win32/x86, Direct3D 9:** original HULK.EXE and the `pc2008_mod/` ASI/input-proxy route. It retains the original PC resource format and x86 calling conventions.
- **NativePC — Win64/x64, Edge of Reality Vulkan:** `native_port/` owns the Windows host and EoR Vulkan renderer, separate from the x86 ASI process.

The code paths remain separate at executable, runtime, ABI, shader and physics boundaries. Shared work is limited to metadata/evidence and separately validated target-specific cooked outputs. See [dual-runtime delivery contract](pc2008_mod/docs/DUAL_RUNTIME_DELIVERY_CONTRACT.md).

## Matching, decompilation and asset cooking

Continue from saved extraction inventories, mapped-image checkpoints, archive manifests and matching ledgers. Do not repeat completed extraction or regenerate existing banks because another target needs them. A PC D3D9 shader candidate is not a Vulkan shader; a PPC/XDK object layout is not an x86 PC layout.

## Current verified build snapshot — 2026-12-21

- Windows Build #970, [Actions run 50777161373](https://github.com/AD010/Hulk-NativePC-Source/actions/runs/50777161373), completed successfully for the configured NativePC compile/package job.
- The job authenticated private USA inputs, built the direct XEXRecomp guest with the existing EoR Vulkan host, and verified the source-free runtime ZIP and provenance before private delivery.
- This is build/package evidence for that run's exact source revision. It is **not** proof of a complete authentic EoR in-game frame, correct rendering, playable game, fully independent runtime, physics/audio/save integration or final release acceptance.
- No public Actions artifact URL is claimed. See [BUILD_STATUS.md](BUILD_STATUS.md) for the evidence boundary.

## Source layout

| Path | Purpose |
| --- | --- |
| `native_port/` | x64 NativePC application, EoR Vulkan renderer, Windows host and guest/runtime migration |
| `pc2008_mod/` | x86 original-PC D3D9 ASI bridge, matching and target-specific resource conversion |
| `ci/` | source gates, conversion tests, package/import audits and private-input staging |
| `tools/` | reverse-engineering and inspection utilities |

## Engineering and data policy

- `main` is the only writable branch. Follow [BRANCH_POLICY.md](BRANCH_POLICY.md); do not create branches, worktrees, duplicate repositories or parallel workflows.
- No placeholder/no-op behavior, fake-success returns, guessed layouts, fake resources, hidden hooks or weakened tests.
- Keep proprietary game bytes, credentials and game-bearing captures private.
- A test, successful compile or ZIP is not gameplay proof. Keep static evidence, test evidence, Windows build, GPU validation and gameplay acceptance separate.
- Do not apply an incompatible European Title Update blindly to the pinned USA executable.
- Do not dispatch expensive/manual Release jobs without owner approval.
