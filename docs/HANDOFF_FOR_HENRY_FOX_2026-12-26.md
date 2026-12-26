# Engineering handoff — The Incredible Hulk (2008)
**Prepared: 2026-12-26.** Intended recipient: Henry Fox. This is a continuation handoff, not a claim that either port is finished.

## Start here: three independent workstreams

Do not combine these into one build tree or one release claim:

1. **NativePC Xbox 360 USA → independent Windows x64 / Vulkan port**  
   Public source: https://github.com/AD010/Hulk-NativePC-Source  
   Continue from main. At verification time the latest observed commit was 7a41b31d583a37b4eb6082673e651682ca378045 (source verifier now accepts repeated authored technique names when VS/PS pairs remain ordinally unique). The latest push workflow was run 51967290024.

2. **PC2008 Retail Bridge — original Windows game + Win32/D3D9 ASI**  
   Private research repository/branch: AD010/hulk-cloud, retail-bridge-452; shared engineering checkpoint chain is Advance486, Advance495–499. This modifies the original PC game; it is not the NativePC executable and must not be called a full native Xbox port.

3. **USA XEX matching/decompilation and Havok research**  
   Private repository: AD010/hulk-cloud, current main research includes CP356. This is evidence and source reconstruction for the Xbox image. It is not automatically integrated into either runtime. Preserve it as a separate research track.

## Current verified state — NativePC

### What the newest CI actually proves

Workflow run: https://github.com/AD010/Hulk-NativePC-Source/actions/runs/51967290024

- **Linux offline USA asset exporters — success.** Exporter binaries and package regressions were built/tested. The job explicitly says no game executable is produced.
- **Win64 Vulkan host and native CPU validation — success.** The native Vulkan host, converted-package GPU path and native Havok CPU regression suite compiled and passed. This job explicitly says no game executable is produced.
- **Original PC 2008 Win32 ASI release candidate — skipped.**

This is a useful source/host validation milestone. It is **not** a successful boot of the original Xbox game, a gameplay test, a playable release, or proof that all original assets render correctly.

Latest source commit: https://github.com/AD010/Hulk-NativePC-Source/commit/7a41b31d583a37b4eb6082673e651682ca378045  
Other useful commits:
- HPK/DDS full package verifier: https://github.com/AD010/Hulk-NativePC-Source/commit/7f17f638359f8deb76ba43f8f482122a466933d4
- Portable offline model/texture exporters: https://github.com/AD010/Hulk-NativePC-Source/commit/f3e7ae1fa80c362427461bb689b96db3fa93ab54

### NativePC architectural requirement

The final product target is a real Windows x64 process and native host renderer, not persistent PPC/XEX execution. Do not ship XEXRecomp/Xenia runtime, Xbox kernel/XAM, Xenos PM4/EDRAM/IRQ or Xbox runtime DLLs as dependencies. Vulkan is the native render target. Keep the original user-owned assets private; the public repository should remain source/tools/tests only.

### Critical remaining runtime gap

The XDK hook bridge captures real USA PPC callsite/register evidence, but the per-frame ownership chain is not yet proven end-to-end:
- engine Draw → model/surface identity;
- material/effect/technique/pass selection;
- VS/PS pair and constants;
- texture/sampler/SRV/mip identity;
- render-target/depth/resolve state;
- verified native Vulkan draw at a real game frame boundary.

Do not flip readiness flags, fabricate draw submissions, or infer resource handles from a register value. Connect only evidence-backed VerifiedDrawSource, original model/texture uploads, the shader/effect/reflection banks and per-draw constants to the existing Diligent/Vulkan backend. Fail closed when ownership is unknown.

### Ordered NativePC work

1. Checkout the exact current main; record HEAD and workflow results before changing it.
2. Re-run the USA source verifier and package tests using the new offline exporters. Keep source and exported packages hash-pinned.
3. Complete the USA XDK callsite crosswalk into an exact per-Draw ABI. The hook boundary is not itself proof of the game Draw ABI.
4. Resolve model/surface/material/effect/pass ownership and original VS/PS pair ownership for real frames.
5. Prove original texture storage offsets, format, tiling/swizzle, mip chain, sampler mapping and SRV types before binding them to Vulkan.
6. Prove RT/depth/resolve/Present ordering and native resource lifetimes.
7. Only then run real in-game image validation: geometry, material correctness, textures, lighting, UI/HUD, flicker, frame pacing.
8. Separately finish native window/input, 16:10 camera projection, high-DPI scaling, Alt+Tab, saves, and fixed-step physics. A 2560×1440 scene letterboxed in 2560×1600 is not genuine 16:10 camera support.

## Current verified state — PC2008 Retail Bridge

Latest Library checkpoint in this handoff: **Advance499**, SHA-256  
07603c3051e7f30d270aafbb7e43602b85e20844ce642449bb056c5eaa86774b.  
Parent Advance498 SHA-256: ac982b45d6dbb416aa1be29cde1f88b0594a6fe125a00256975cfc9a1b639fbc.

Advance499 is an additive research checkpoint, **not installable**. The active retail ARC/ASI package remains pinned to Advance485. There is no complete Windows gameplay/GPU test for Advance499.

Key measured work in Advance499:
- Vertex shader bank: 2,574 / 2,597 original VS candidates accepted; 23 remain.
- Pixel shader bank: 1,800 / 2,597 PS candidates accepted.
- 1,788 / 2,597 VS/PS interface pairs screened.
- Sampler address helper: 512 bounded synthetic cases matched an independent bitfield expression. The filter helper was statically disassembled, not executed end-to-end.
- Four original effects were appended to an experimental SHADEREF.ARC/IND generation; 60/60 effects passed original x86 loader readback and codec roundtrip. Several render-state calls remain hypotheses; group2 remains unresolved.
- Destruction graph closure: 458 / 818; 360 graphs remain blocked by material/model dependencies. 577 HD model IDs remain unresolved.
- No new ASI package, no complete model/material merge, no native Havok runtime, no full game test.

### PC bridge priorities

1. Recover a reproducible workspace from Advance486 and Advance495–499. Follow the commands in RetailBridge499.md; do not assume Advance499 is standalone.
2. Restore original PC EXE, the matching PC IND/ARC set and Xbox-derived inputs privately; verify hashes before parsing.
3. Preserve ARC/IND semantics and original resource IDs. Do not wholesale swap Xbox ARC files under the PC index.
4. Convert model headers/vertex declarations/indices/UVs/skin data explicitly; validate decoded geometry against independent fixtures.
5. Resolve TXFL/LFXT identifier translation, texture formats, mip data and TexStreams; validate each texture and material in a rendered scene.
6. Finish the original PC shader/effect/pass/constant/sampler bridge. Treat all unverified render-state mappings as candidates, never as proven.
7. Resolve all 818 destruction graphs, all model/material/Havok dependencies and placements; ensure intact and destroyed state transitions, collision, audio and animation match.
8. Generate one coherent multi-ARC + IND set, then update the ASI against the pinned PC EXE. Validate a clean install and actual in-game scenes before calling it a release candidate.

## Asset-format findings that must govern the implementation

See the separate compatibility report: ASSET_PORTING_COMPATIBILITY_MATRIX_2026-12-26.md.

The short version:
- PC and Xbox indexes/archives are not interchangeable.
- PC records are little-endian; Xbox 360 records use big-endian fields in the examined formats.
- Among 1,197 shared model IDs, names match but 0/1,197 binaries are byte-identical; the first 16-bit header word differs in every tested shared model.
- The two builds use different texture identifier prefixes (TXFL vs LFXT) and different shader-model/effect inventories.
- Xbox has 5,836 TexStreams absent from the PC index and 5,940 Xbox-only texture IDs in the compared index set.
- "Larger archive means Xbox" is false: the PC WaveBanks archive is larger than the Xbox counterpart in the measured pair.
- Therefore: preserve the original ARC/IND container approach but implement platform-aware conversion/adaptation. Do not rename/copy entire Xbox archives and expect the PC executable to consume them.

## USA XEX / Havok research — CP356

Private current research is in AD010/hulk-cloud, under:
research/2026-12-26/usa_havok_finish_job_dispatch_356/

The CP356 audit pins:
- mapped USA image SHA-256: aeb9ff9e6a16f5867b69c0cb626aa8e56d9bd96f820ddd34ab5b25f6faadde29;
- FinishJobFunc: 0x8253DF88..0x8253E6B0, 1,832 bytes;
- a 13-entry completion-tag dispatch table, including tag 13 → tag 14 continuation;
- shared tag-4 helper range 0x8253DB88..0x8253DBE4.

A reproducible Python audit checks pinned instruction words, function/table hashes and PData boundaries. This establishes **static dispatch/field-flow evidence only**. Native state-object mapping, queue callback implementation, full solver effects, and in-game physics equivalence remain unresolved. Do not count the CP356 dispatch map as a finished Havok port.

The Library also contains Decomp checkpoint 241 (older baseline, 942 files) and its reproduction handoff. The current private repo has advanced research after that checkpoint; use the repo’s current main as authority.

## Inputs/access needed from the project owner

The handoff ZIP deliberately excludes original copyrighted game inputs and extracted raw game assets. Henry needs the owner's own legally obtained inputs in a private workspace:
- matching USA Xbox 360 image/XEX and PData/mapped image required by private CP356 audits;
- original PC executable and its matching PC resource index/archives for the Retail Bridge;
- corresponding Xbox resource archives/indexes for conversion;
- the original shader/effect, texture and model datasets required by the repro instructions.

Do not commit XEX/XEXP, original ARC/IND, TU files, full shader payloads, raw extracted models/textures or private user GPU traces to the public source repository. Keep them in private storage and verify every SHA before running a parser.

## Definition of done

A source build or CI pass is not enough. Each track is complete only after:
- clean reproducible build on Windows x64;
- correct real game boot with no emulator/Xbox runtime dependency for NativePC;
- complete real-scene rendering with correct models/materials/textures/effects/UI;
- validated physics/destruction/audio/animation and save/input/window paths;
- no missing resource references or fabricated fallback assets;
- reproducible clean install/package, hashes, logs and representative screenshots/video;
- all remaining blockers explicitly closed, not re-labeled as done.

## First actions for Henry

1. Read this document and the asset compatibility matrix.
2. Clone public NativePC main, then ask the owner for access to private AD010/hulk-cloud.
3. Unpack the supplied handoff ZIP and inspect all checkpoints, PC_Resume scripts/audits and SHA manifests.
4. Reproduce the latest checkpoints from pinned inputs before modifying anything.
5. Produce a short gap report with exact source files/functions, evidence, required inputs and test command for each blocker. Then implement in small verifiable commits.
