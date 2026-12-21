# Master handoff — The Incredible Hulk Windows projects

**Snapshot date:** 2026-12-21  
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
