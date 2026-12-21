# Research and evidence index

**Snapshot:** 2026-12-21. This is a locator index; it does not copy proprietary game data into the public repository.

## Canonical continuity sources

- [HULK_CONTINUITY_INDEX.md](HULK_CONTINUITY_INDEX.md) — cross-chat and cross-agent continuation, project boundaries, historical checkpoints, build failures, mandatory engineering rules and private pointers.
- [native_port/analysis/DECOMP_RESUME.md](native_port/analysis/DECOMP_RESUME.md) — large public decompilation resume (351 KB at this snapshot); use its newest private pointer before any further analysis.
- [pc2008_mod/docs/PC2008_RESUME.md](pc2008_mod/docs/PC2008_RESUME.md) — original PC bridge resume and private archive/research pointer.
- [native_port/docs/NATIVE_PORT_REFERENCE_2026-11-25.md](native_port/docs/NATIVE_PORT_REFERENCE_2026-11-25.md) — dated NativePC architecture reference; historical decisions, not current status proof.
- [pc2008_mod/bridge/IMPLEMENTATION.md](pc2008_mod/bridge/IMPLEMENTATION.md) — original PC ASI bridge implementation boundary.
- [pc2008_mod/docs/DUAL_RUNTIME_DELIVERY_CONTRACT.md](pc2008_mod/docs/DUAL_RUNTIME_DELIVERY_CONTRACT.md) — separation and packaging contract.

## Private evidence repository

Canonical private repository: [AD010/hulk-cloud](https://github.com/AD010/hulk-cloud). It contains owner-controlled research, game-derived inputs, binary evidence and private generated outputs. The latest observed `main` HEAD is `be93df685af717edc0dab01f682dfdfc64610436`.

Research is organized by dated folders under `research/2026-12-04` through `research/2026-12-21`, plus `research/ci_diagnostics`. Inspect the exact tree and manifests before selecting a checkpoint; folder date alone does not prove it is the newest checkpoint for every subsystem.

Important known private continuation locations already referenced by the public index:
- NativePC/decompilation: `research/2026-12-04/pc_usa_vm/DECOMP_RESUME.md` (verify whether a newer per-subsystem resume supersedes it).
- Original PC2008 bridge: `research/2026-12-05/pc2008/PC2008_RESUME.md`.
- Retail Bridge Advance-series: ChatGPT Library handoff `Hulk_Retail_Bridge_SHARED_HANDOFF_499.md`; search Library for a newer numbered handoff before relying on it.
- December 17–21 research: inspect the corresponding dated folders and their manifests/README files. Do not assume one resume covers every newer subsystem.

## Confirmed research examples (not completion claims)

- USA XEX SHA-256 recorded in project evidence: `346a73690303f6633bfdaf9850e78793fe07cdbfb8f849b89fbee320630b11f0`. Verify the current private manifest and source identity before using any derived output.
- The public continuity record describes a prior scoped exact-body matching ledger of 2015/2399. This is a historical, scoped count, **not** total decompilation coverage or a current percentage.
- The December 17 checkpoint recorded static PPC data-flow closure of 37 direct `EACollisionInfo` constructor callsites. This is static analysis evidence, not proof of runtime integration.
- December 21 private commits added a bounded PPC segment allocator harness and stored scenario results. Commits include `9270e5d6d3c68fd43e121c5d110d654a10620be1` (harness) and `be93df685af717edc0dab01f682dfdfc64610436` (scenario evidence). The recorded scenarios include basic allocation, auxiliary path, retry, reserve exhaustion, commit failure, decommit success and decommit failure. Re-open the actual scripts/results and verify hashes before relying on them.
- The same December 21 research line corrected provider whole-region acquisition and cursor semantics, including root-thread entry. This does not prove the native world, solver or root-thread TLS is integrated into the game runtime.
- Earlier Havok MemoryReader / heap / fixed-region work and tests are recorded in dated private checkpoints. Unit/probe success is not a live Havok integration claim.
- EoR shader/material/model/texture matching, Xenos render-target semantics, gamma format work and archive inventories have many dedicated public notes under `native_port/analysis/` and private research. Use their manifests and exact source commits; do not infer current coverage from aggregate counts.


## USA XEX import/caller research — immediate reuse for startup diagnostics

The private repository already contains the exact import inventory needed to continue the 2026-12-21 startup investigation. Do not re-extract or remap the USA XEX.

- **CP271 (2026-12-18):** `research/2026-12-18/usa_xex_import_inventory_271/` — original USA module/ordinal/thunk inventory, direct relative PPC `BL` crosswalk CSV/JSON and verifier. Uses the pinned USA XEX identity and prior authenticated mapped image. Scope excludes indirect `bctrl`, function pointers, tail branches and data-driven dispatch.
- **CP272 (2026-12-18):** `research/2026-12-18/host_import_coverage_gaps_272/STATIC_REVIEW.md` — missing HLE export-registration inventory and MissingStub trap semantics.
- **CP273 (2026-12-18):** `research/2026-12-18/missing_import_caller_abi_273/STATIC_REVIEW.md` — caller/register/stack ABI witnesses for memory, object, events, XMA and XAudio render-driver operations.
- **CP282 (2026-12-19):** `research/2026-12-19/usa_kernel_missing_imports_282/STATIC_REVIEW.md` — USA caller witnesses for four additional kernel imports and matching semantic tests.

The public interpretation of the owner's startup log, including its 38 unresolved import ordinals and the eight direct-BL XAM imports, is in [native_port/analysis/BUILD_LOG_2026-12-21.md](native_port/analysis/BUILD_LOG_2026-12-21.md). Xenia labels are secondary ordinal names; the authenticated module/ordinal and PPC caller bytes remain authoritative.

## Evidence hierarchy

For every claim, label it as one of:
1. Static source/disassembly inspection.
2. Reproducer or unit/regression test.
3. Host/compiler build.
4. Windows executable launch.
5. GPU capture/readback and authentic scene rendering.
6. Gameplay/system acceptance.

Never promote evidence from a lower level into a higher-level claim.
