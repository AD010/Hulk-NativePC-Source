# Current authoritative continuation — 2026-12-26

This update supersedes the older “NativePC XEX recomp” build description and immediate priorities below wherever they conflict. Historical startup logs, PPC traces, migration code and CP reports remain research evidence; they are not instructions to restore the old guest-backed product path.

## Active repository state

- Public cutover merge: `a11b43457a9a3ba344ff64192d33e6cdaad71eeb` (PR #11). Re-fetch `main` before each subsequent source edit; this handoff itself is updated by follow-up documentation commits.
- Private `AD010/hulk-cloud/main`: `2d11b8eeac884569d56a4cb99973e9a5f373621a`; current private Havok research includes CP348–CP355.
- PR #11 was merged as `a11b43457a9a3ba344ff64192d33e6cdaad71eeb`. It removes the default.xex/XEXRecomp staging/build route from the active NativePC workflow and introduces an isolated PC-GPU-only CMake graph. Follow-up documentation commits record this state.
- The active NativePC workflow no longer downloads, stages, hashes, embeds, recompiles or executes `default.xex`. It does not create a game EXE, game ZIP or NativePC release. Original PC2008 ASI remains a separate manual-dispatch job.

## Proven Windows validation

PR Actions run [#1227](https://github.com/AD010/Hulk-NativePC-Source/actions/runs/51935642613) passed all steps on Windows 2022:
- zero-Xbox workflow/CMake policy test;
- offline model/texture exporter configure, compile and HPK/DDS package regression tests;
- isolated Win32/Vulkan host and PC package GPU graph configure;
- build of `hulk_eor_win32_vulkan_host`, `hulk_eor_native_pc_gpu`, and eight native Havok CPU regression executables;
- the native Havok CTest suite.

The post-merge main workflow run [#1228](https://github.com/AD010/Hulk-NativePC-Source/actions/runs/51936100329) was queued after merge. Check its result before attributing the same green status to that exact main SHA.

**Important:** #1227 did not build a game executable, convert actual retail assets, launch the title, render an authentic game scene, or run gameplay. It validates host libraries, offline exporter/test targets and bounded native CPU services only.

## Correct workstream separation

1. **NativePC product:** pure Win64 application/runtime, native CPU game logic, Win32/Vulkan scene/render pipeline, normalized HPK runtime assets, native Havok, PC input/menu/audio/save. No PPC guest, XEX runtime, Xbox kernel/XAM, XDK Draw capture or Xenos command processor in the final product.
2. **USA PPC/XEX reverse-engineering:** source-of-truth machine code, Ghidra analyses, exact address/hash ledgers and replay harnesses. Retained as an independent research workstream; never embed or execute it in the product.
3. **Original PC2008 bridge:** separate x86/D3D9 ASI/proxy project under `pc2008_mod/`. Do not mix its ABI or outputs into NativePC.
4. **Retail Bridge Advance research:** separate experiment; not an installable PC2008 or NativePC release.

The historical `native_port/recompiler/` files remain for research/migration evidence only. The active NativePC workflow excludes them. Do not delete evidence or move it into the runtime graph merely to hide it; product acceptance is the absence of guest execution in the actual shipped PE and loaded modules.

## Latest USA Havok source evidence — CP354/CP355

- CP354 verified six direct callers of the shared accumulator helper. Four provide the unadjusted array and pass motion offset `0xD0`; two provide a pointer already advanced by `0xD0` and pass offset zero. The existing selector-1 `ExecuteBuildAccumulatorJob` path is not the adapter for all six. Implement independent wrappers only after the associated native owner/array lifetimes are recovered.
- CP355 validates the exact VMX instruction words and register dataflow for swept-center interpolation and angular-velocity transform. The native translation uses explicit `std::fma` only at the fused `vmaddfp` boundaries, preserving the separately rounded preceding product. Exact cancellation tests were added. Current Windows validation run #1236 is still the acceptance gate for the latest implementation/fixture revision.
- The full native hkpWorld, six owner call paths, all 14 task bodies, collision/solver, worker lifecycle and game integration remain incomplete.

## Next technical priorities — not yet complete

- Implement the standalone Win64 application entry point, game lifecycle, event loop, native service ownership and shutdown. The current Win32/Vulkan host is a library, not a game.
- Recover and implement real gameplay/engine CPU logic natively. Map each USA function's image identity, ABI, control/data flow and side effects; do not insert no-op stubs or PPC function-pointer callbacks.
- Replace guest-driven XDK Draw/Present capture with a PC-native scene/frame producer, material/texture/geometry binding, render-target/depth/blend/resolve and Present path. The PC-GPU-only graph intentionally excludes the existing guest/XDK source-capture renderer.
- Authenticate and run the offline converters on the full source asset set, produce the normalized model/texture packages, and connect the package loader/residency to the live native world renderer.
- Continue Havok from CP348–CP353: implement the task producer/consumer ABI and complete the 14 worker bodies and helper call graph; finish tag-11 +0x28 provenance; differentially verify VMX math; integrate world/island/entity/motion/constraint/collision/solver, actual worker TLS/job scheduling and destruction.
- Integrate animations, game state, PC keyboard/mouse prompts and camera, menu/settings, audio, native save/load and display/focus behavior.
- Build and audit the real x64 game PE and package. Prove absence of embedded PPC/XEX/ReX/XDK/XAM/XboxKrnl/Xenos/PM4/EDRAM and Xbox archive/runtime dependencies.
- Launch that exact binary with authentic converted assets and test first real scene frame, gameplay, physics, audio, save/reload, alt-tab/display handling and sustained stability.

Do not call the project complete until all of these product and gameplay gates pass. A green host-library CI run is not a release.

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
