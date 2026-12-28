# Historical handoff snapshot — 2026-12-26 (CP356 tag13, verified source inputs)

This is a historical source/Havok checkpoint, superseded for current workflow and product status by `KNOWN_BLOCKERS.md` and `BUILD_STATUS.md` (2026-12-28). It preserves the source findings below; do not use its 2026-12-26 HEAD or build-target descriptions as current. Public `AD010/Hulk-NativePC-Source/main` at update: `f789a60da4da81c99ae1d17d4853fe755c6f3445`. Private `AD010/hulk-cloud/main` latest observed CP356 head: `226e61e3d6f520c7c6230fc942bf46b6c3dd4e46`.

## Latest tested state

- Windows run #1288 / [51958131670](https://github.com/AD010/Hulk-NativePC-Source/actions/runs/51958131670), exact public HEAD `f789a60da4da81c99ae1d17d4853fe755c6f3445`, passed.
- Builds the existing Win32/Vulkan host library, NativePC converted-package GPU library, offline exporters/package test targets, AOT/game-data tests and eight Havok CPU regression tests.
- CTest 10/10 passed. CP356 tag13 pointer-counter → tag14 continuation is exercised both directly and through NativeHavokJobQueue.
- Active NativePC job still creates no game EXE, no runtime ZIP and no release artifact.

## Havok continuation state

Native FinishJob dispatcher handles tags 1, 2, 3, 5, 7, 12, 13 through an explicit 32-bit-USA-address to host-owned-span map. It does not cast guest pointer values to host pointers. Tags 4, 6, 8, 9, 10, 11 remain unsupported and fail closed. CP356 tag11 +0x28 producer remains unresolved; do not synthesize it. Tag4's r6-dependent primary continuation and inline tag5 queue operation also remain unimplemented.

## Verified original USA asset input set

The local verification bundle `Hulk-NativePC-Verification-2026-12-26.zip` contains source-verifier code and reports only; no proprietary game data. The exact USA source identities are:
- `indexXBOX360.ind`, SHA-256 `46e6c6ec9f7428ba3a1737ab7ebad564c1b027b006c3e35156d2e036ab8b2820`, 534,176 bytes, BE, 26 groups;
- `MODELS.ARC`, SHA-256 `dca8e25e645da7d855642c6d04aa88db37a0bc051d29478d8b5db621c198188c`, 157,919,776 bytes; 4,174 indexed models, all ranges valid;
- `TEXTURES.ARC`, SHA-256 `fa6506b73759d2b359db70a11d25ebce7da3ee530c59aff43d4b260b2c040b8e`, 351,883,360 bytes; 6,669 indexed textures, all ranges valid;
- `TEXSTREA.ARC`, SHA-256 `4e49b38f7357f37b8563653e928a034ec3bdb3f77bf533ec0acad5e5a4c76229`, 1,330,443,104 bytes; 5,836 indexed streams, all ranges valid.
All 16,679 indexed resource ranges pass bounds validation. This is source authentication, not an asset conversion run.

The separate AOT validator confirms 5,194 SPIR-V modules pass Vulkan 1.1 validation and the four metadata sidecars have consistent stage/digest/pair/sampler closures. No live material draw/PSO coverage is proven.

## Product still unfinished

The actual standalone application, game CPU runtime, PC-native frame producer and full renderer integration, complete resource export and runtime package loading, full Havok worker/world/solver, UI/input/audio/save, zero-Xbox PE/dependency audit, and first-scene/gameplay acceptance remain open. Do not call any library/test checkpoint a playable remaster.

---

# Current authoritative continuation — 2026-12-26, CP356 merged

This section supersedes older “NativePC XEX recomp” descriptions and immediate priorities below wherever they conflict. PPC/XEX research remains valuable evidence, but the final product path must not execute a guest.

## Active repository state

- Public AD010/Hulk-NativePC-Source/main: e3cbab12d6e452564332d7dc8f8bdd99edcdc226 (PR #12 squash merge).
- Private AD010/hulk-cloud/main: latest observed 226e61e3d6f520c7c6230fc942bf46b6c3dd4e46; CP356 FinishJobFunc audit.
- PR #11 removed XEX staging/build/guest execution from the active NativePC workflow. The legacy XEX builder is permanently fail-closed; no bypass switch.
- PR #12 adds a bounded CP356 FinishJobFunc host translation. It does not complete the Havok runtime.

## Proven Windows validation

- Run #1228 / https://github.com/AD010/Hulk-NativePC-Source/actions/runs/51936100329 passed the post-PR #11 zero-XEX host validation.
- Run #1236 / https://github.com/AD010/Hulk-NativePC-Source/actions/runs/51937083867 passed Win64/Vulkan host and eight Havok tests, including the CP355 fused VMX rounding regressions.
- Run #1256 / https://github.com/AD010/Hulk-NativePC-Source/actions/runs/51939375919 passed Win64/Vulkan host, NativePC PC-GPU library, HPK/DDS exporter/package tests, the model-to-texture package catalog regression and eight Havok tests.
- PR #12 Windows run #1261 / https://github.com/AD010/Hulk-NativePC-Source/actions/runs/51939869443 passed on head 8bbb05e82dda2213f8ef9db1b26be77e2b88b5d2: zero-XEX policy, offline exporter and host CMake configure, build of Vulkan host/PC GPU/package and Havok targets, and all CTest. The tested squash merge is e3cbab12d6e452564332d7dc8f8bdd99edcdc226.
- Post-merge run #1262 / https://github.com/AD010/Hulk-NativePC-Source/actions/runs/51940408627 was queued when this handoff was updated. Check its conclusion before attributing a green run to that exact post-merge SHA.

**Validation boundary:** these are host libraries, package regressions and bounded CPU tests. No game executable was produced, no full source archive set converted in CI, no authentic game scene rendered, and no gameplay acceptance performed.

## Havok current source evidence — CP348–CP356

- CP348: tag5 decrements the work counter once; it does not consume record offsets +0x24/+0x28.
- CP349: tag11 +0x28 producer remains unresolved. Do not guess.
- CP350: JobPop mutable input/remainder is PPC r5; executable output chunk is r6; return1 requeues mutated input.
- CP352: 14 direct task-body targets plus shared fallback are mapped, not fully implemented.
- CP353: shared motion/accumulator helper and ten-way USA MotionType dispatch are mapped.
- CP354: six direct callers; four pass r6=0xD0, two pre-adjust pointer and pass r6=0. Do not use a universal +0xD0 adapter.
- CP355: VMX vmulfp128/vmaddfp dataflow for swept center and angular basis is byte-verified. Native std::fma preserves those fused boundaries; exact-bit tests pass on Windows CI. MSVC/clang-cl now use /fp:strict; GNU/regular Clang use -ffp-contract=off.
- CP356: FinishJobFunc 0x8253DF88..0x8253E6B0, 13-entry table, plus tag3 shared tag4 helper are mapped. Public Win64 translation now handles only:
  - tag3 → tag4 continuation (copies state+0x68, +0x4C, byte +0x58; transfers counter +0x6C to +0x00);
  - tag5 → decrement BE32 state+0x04 by one, modulo 2^32;
  - tag7 → decrement BE32 state+0x00; on zero emit tag8 with state+0x78 and restore state+0x00 from BE16 +0x7C;
  - tag12 → no-output common return.
  The adapter translates 32-bit USA addresses only through an explicit, range-checked host-owned region map; no guest pointer is cast to a native pointer. Unsupported tags reject without decrementing the active-job count or enqueueing partial output.

Still unsupported in FinishJobFunc: tags1/2 in-place rewrite; tag4 inline tag5 publication plus tag6/tag7 selection; tag6 callback byte/state update; tags8/9; tag10 cleanup; tag11 chunk counter; tag13 pointer/counter. The current FinishJob callback is not a complete 13-tag state machine.

## Workstream separation

1. **NativePC product:** independent Win64 application/runtime, native game CPU logic, Win32/Vulkan scene/render path, normalized PC runtime packages, full native Havok, original game UI, keyboard/mouse, audio and save/load. No PPC guest, XEX runtime, Xbox kernel/XAM, XDK Draw capture, Xenos command processor or console archive runtime in the shipped product.
2. **USA PPC/XEX reverse engineering:** authenticated machine code, Ghidra analysis, ABI, address/hash ledgers and static/differential harnesses. Evidence only; never embed/execute PPC in product.
3. **Original PC2008 bridge:** original x86/D3D9 ASI/proxy path, separate ABI and deliverable.
4. **Retail Bridge Advance research:** separate experimental workstream, not NativePC or installable PC2008.

## Remaining product gates — not complete

- Build the real x64 application entry point, event loop, game lifecycle, service ownership and shutdown. Current Win32/Vulkan host is a library, not a game.
- Recover and implement the actual gameplay/engine CPU runtime, all required task bodies and transitive helpers. No no-op stubs or PPC callbacks.
- Replace XDK Draw/Present capture with a PC-native scene/frame producer. Bind verified model geometry, materials, shaders, textures, render state, depth/resolve and Present to a real game-world update.
- Authenticate and convert the full retail model/texture/animation/world/UI resource set using existing saved source inputs; connect package loading/residency to the live world. Exporter compilation and synthetic package tests are not full conversion.
- Complete Havok owner/state lifetime, remaining FinishJob/JobPop paths, all 14 task bodies, worker TLS/scheduler, hkpWorld/islands/entities/motion, collision/broadphase/constraints/solver/destruction and a verified completion barrier.
- Integrate keyboard/mouse, camera, game menu/HUD, settings, animations, audio, native save/load and DPI/display/focus behavior.
- Build and audit the real x64 PE/module closure. Verify no embedded PPC/XEX/ReX/XDK/XAM/XboxKrnl/Xenos/PM4/EDRAM/Xbox archive/runtime dependencies.
- Launch the exact executable with authentic converted assets and verify first real scene frame, gameplay, physics, audio, save/reload, Alt+Tab and sustained stability.

Do not call the project complete until those product/gameplay gates pass. Green host-library CI is not a release, and no official-remaster-level build exists yet.

---

# Master handoff — The Incredible Hulk Windows projects

**Snapshot date:** 2026-12-26  
**Public source:** [AD010/Hulk-NativePC-Source](https://github.com/AD010/Hulk-NativePC-Source), `main`  
**Private evidence:** [AD010/hulk-cloud](https://github.com/AD010/hulk-cloud), `main` (access-controlled)

This document is the first file a new engineer or agent must read. It is a navigation and state document, not a claim that every historical chat message has been archived. The durable record consists of this handoff, the public continuity index and workstream documents, private research checkpoints, source history, tests, and CI evidence.

## Current repository identities

- Public `main` is authoritative; re-fetch it before each session or write. The previous source baseline `098dafe46c13d02601ebd3e2de6ff0bfa0b050e5` is the parent of the December 21 documentation audit. Build #970 used `1113e2a49c8df9c94c24f71e43f4721c836601b6`; subsequent commits to the previous baseline were documentation-only.
- Private `main` latest observed HEAD: `be93df685af717edc0dab01f682dfdfc64610436` (2026-12-21 11:08:10 UTC).
- Public root continuity index: [HULK_CONTINUITY_INDEX.md](HULK_CONTINUITY_INDEX.md).
- Public project rules: [AGENTS.md](AGENTS.md), [CLAUDE.md](CLAUDE.md), [BRANCH_POLICY.md](BRANCH_POLICY.md).
- Workstream resumes: [NativePC/decompilation](native_port/analysis/DECOMP_RESUME.md), [PC2008](pc2008_mod/docs/PC2008_RESUME.md).
- Research pointers and evidence classification: [RESEARCH_INDEX.md](RESEARCH_INDEX.md).

Always re-fetch both default-branch HEADs before doing work. These SHAs are a dated snapshot, not permanent branch identities.

## Separate workstreams — never collapse their ABIs

1. **NativePC XEX recomp:** Xbox 360 USA game logic toward Windows x64, using the existing EoR Vulkan host/renderer. Source is `native_port/`. Private USA executable, banks and game-derived build inputs remain in `hulk-cloud`.
2. **Original PC2008 bridge:** original Windows x86 executable, D3D9 and ASI/proxy path under `pc2008_mod/`. It is not the XEX recomp.
3. **Reverse engineering/decompilation/matching:** authenticated USA PPC/XEX evidence, static analysis, reproducer harnesses and ledgers. This supports both targets but is not itself a playable build.
4. **Retail Bridge Advance-series research:** separate experimental research checkpoint. Do not treat it as the installable PC2008 ASI or NativePC.

## Latest verified Windows NativePC build snapshot

- Public Windows Build #970, Actions run [50777161373](https://github.com/AD010/Hulk-NativePC-Source/actions/runs/50777161373), completed successfully.
- The job validated the source/entrypoint, authenticated private USA EoR and PC UI banks and the USA XEX, restored private incremental caches, built the direct XEXRecomp guest plus existing EoR Vulkan host as one NativePC executable, and verified a source-free runtime ZIP and its provenance before delivery to a private release.
- No downloadable Actions artifact was returned by the artifact endpoint. Do not invent or publish a ZIP URL.
- This is compile/package evidence for that workflow revision only. It does **not** certify first complete in-game EoR frame, graphical correctness, gameplay, complete native independence, physics, audio, saves or final release acceptance.
- Build run and current source HEAD are separate identities; verify the run's exact head SHA before attributing it to current code.


## Direct NativePC runtime audit — 2026-12-21

The current direct-path source review is recorded in [DIRECT_RUNTIME_AUDIT_2026-12-21.md](native_port/analysis/DIRECT_RUNTIME_AUDIT_2026-12-21.md). Important points for the next session:

- Build #970 compiled/packaged but did not spawn the final EXE. Current C++ and build sources remain the same as #970; only later documentation commits changed main.
- The EoR owner contains a physical Vulkan Present route, but no current-revision game Present is proven.
- The target-history planner has a synthetic regression but its capture/reuse state is not wired into live owner/Drain paths.
- The Direct XEXRecomp path links native FMOD/XMA compatibility code but has no verified FMOD-service activation/update hook; legacy NativeX hook generation is not active in the Vulkan-only direct configuration.
- Havok root allocator work is complete as a bounded subtask; native world/solver/TLS are still not gameplay physics.
- Keyboard/Raw Input and PC prompts are connected; mouse camera is right-stick emulation; the PC Settings tick helper has no live direct call site.
- The USA SDK save patch is present but no real save/reload run has been observed.

Do not start a Release build or publish another ZIP to test these gaps. The exact source preflight still needs its required local runner (Python 3.12, Git, PowerShell 7 and clang++). Distinguish source tests, compile/package, EXE process launch, Vulkan frame acceptance and real gameplay.


## Latest supplied startup log — 2026-12-21

The owner supplied `hulk.log` from a manual launch. It confirms the app initialized SDL, native input and the standalone EoR Vulkan window, loaded the embedded USA guest, resolved the USA data root, opened the primary ARC banks and started the title plus two guest threads. It also reports 38 missing XAM/Xbox kernel function imports. The log stops before the first EoR Draw/Present and contains no process exit or exception code, so it does not identify a fatal import or prove a crash cause.

Use [native_port/analysis/BUILD_LOG_2026-12-21.md](native_port/analysis/BUILD_LOG_2026-12-21.md) as the exact log interpretation. Reuse private import/callsite evidence CP271/CP272/CP273/CP282 in `AD010/hulk-cloud`; do not re-extract the USA XEX. The log has no EXE SHA-256, so do not claim a cryptographic match to Build #970.

## Immediate engineering priority

Do not restart extraction or create another renderer. Read the current source and private checkpoint, identify the earliest unpassed acceptance gate, then implement and verify that gate. The critical NativePC sequence remains: real guest/runtime execution → complete authentic EoR draw/material/shader/texture/depth/resolve/present frame → visual correctness → menu/input/display integration → physics/Havok → audio/saves → dependency/runtime independence → final package audit and gameplay validation.

The PC2008 bridge has its own x86/D3D9 integration gates and must be continued from its own resume document.

## Mandatory rules

- Continue from latest `main`; one writable branch only. No feature branches, worktrees, duplicate repos, routine PRs, force pushes or resets. Follow [BRANCH_POLICY.md](BRANCH_POLICY.md).
- Do not repeat completed extraction, mapping, shader conversion, archive cataloging, matching or decompilation. Restore authenticated existing outputs by exact locator and SHA-256.
- No placeholder/no-op behavior, fake-success returns, guessed layouts, fake shaders/resources, hidden hooks or test weakening. See the owner contract recorded in [HULK_CONTINUITY_INDEX.md](HULK_CONTINUITY_INDEX.md).
- Keep proprietary game bytes, XEX/XEXP, archives, private shader banks, mapped images, game-bearing captures and secrets out of this public repository.
- A passing unit test, source gate, Windows build or ZIP is not gameplay proof. State the evidence level precisely.
- Do not launch expensive/manual Release jobs without owner approval.

## First-session procedure

1. Read this file, then [HULK_CONTINUITY_INDEX.md](HULK_CONTINUITY_INDEX.md), [NO_REPEAT.md](NO_REPEAT.md), and the relevant workstream resume.
2. Fetch current public and private `main` HEADs and recent commits. Verify access to `AD010/hulk-cloud`; a Pro subscription does not grant repository permissions.
3. Read the latest private checkpoint for the active subsystem, not merely the older public dated resume.
4. Inspect source, tests and exact commit diffs before changing anything.
5. Record the source SHA, evidence SHA/locator, test command, actual result and remaining uncertainty with every material change.
6. Re-fetch `main` before writing and preserve concurrent commits.
