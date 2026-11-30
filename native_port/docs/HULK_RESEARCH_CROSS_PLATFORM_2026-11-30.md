# Research ledger — 2026-11-30

Scope: current USA Xbox 360 NativePC, not the separate PC 2008 ASI modification. Research only; no code, SDK, build trigger or acceptance gate changed. Build 208 is in progress. Baseline main 724524b6601fdcd1d4e10fb8c6a5f762a453ba72.

Evidence labels: LOCAL-STATIC = checked against current source, UPSTREAM-REPORTED = author's tests, SPEC = documented contract, CANDIDATE = not yet proven on Hulk. Measurements below are not Hulk performance estimates.

## RE-01: Same-title function coverage (LOCAL-STATIC)
- Donor AD010/incredible-hulk-recompiled tree c0082d6ff9c22358293abc9e5ee30a7b9f521b8d; upstream tree 8caa5cb9978f7109eaff9fc763e401444868bdb6.
- https://github.com/TekRantGaming/incredible-hulk-recompiled
- Exact comparison of unique 8-digit hexadecimal tokens in native_port/indirect_funcs.toml vs donor indirect_funcs.toml: 18,248 each, zero donor-only addresses. missing_funcs.toml: 495 each, zero donor-only addresses. This is a lexical address-set comparison, NOT proof of function boundary correctness or completeness.
- Upstream reports intro, menu, first mission and HUD on Windows/D3D12/RTX 4070 Ti, not full playthrough or Vulkan. Register save/restore fall-through helpers must not be split incorrectly. Do not reimport identical lists or replace the main SDK wholesale.
- Next: verify generated prologue/epilogue semantics, actual indirect targets and crash PC/guest function on build 208. Check code/data boundaries from .pdata, XEX function metadata and live hooks.

## RE-02: Function and structure identification (CANDIDATE)
- https://github.com/zerokilo/xexloaderwv
- https://ghidra.re/ghidra_docs/languages/html/pcoderef.html
- https://github.com/sp00nznet/360tools
- https://github.com/encounter/decomp-toolkit
- https://github.com/N64Recomp/N64Recomp
- https://github.com/sp00nznet/ps3recomp
- https://github.com/RetroReversing/decompdecomp/blob/main/docs/GUIDE.md
- Use compiler helper recognition, CFG/data-flow, indirect target tracing, named symbols and version-pinned structure offsets. PC Win32 vs USA PPC cross-match should use strings, RTTI, semantic call graphs and field accesses, not raw cross-ISA bytes. A matched name is a candidate until call/field semantics agree. No guessed native object offsets.
- Forza reverse engineering experience: https://neri.deimos.studio/recomp/reverse-engineering/ (updated 2026-11-19). Author reports ~18,000 truncated function bodies due to helper analysis; fix function graph before trusting xrefs. A sibling address is only a candidate until verified.

## GPU-01: Avoid duplicate complete rendering (UPSTREAM-REPORTED)
- https://neri.deimos.studio/recomp/renderers/
- https://github.com/arcanite24/pinyon-shift
- Author reports an early hybrid race frame 91–95 ms vs 23.5 ms when the emulated renderer ran alone on RTX 4080/D3D12. Not a Hulk benchmark.
- Hulk: maintain single EoR presenter and capture exact original XDK draw/display-list ownership. Keep synchronization semantics while eliminating redundant host rendering. Do not drop memory writes, queries, resolves or interrupts merely to achieve frame output.
- Acceptance: complete source frame including original UI, not merely clear/present; no redundant renderer submission. Record first unresolved call with function, frame ordinal and data provenance.

## GPU-02: Shader and PSO contracts (SPEC / UPSTREAM-REPORTED)
- https://github.com/hedge-dev/XenosRecomp
- https://github.com/microsoft/DirectXShaderCompiler/blob/main/docs/SPIR-V.rst
- https://github.com/KhronosGroup/SPIRV-Reflect
- https://docs.vulkan.org/samples/latest/samples/performance/pipeline_cache/README.html
- https://neri.deimos.studio/recomp/renderers/shaders-and-pipelines/
- https://github.com/freefrank/LostOdysseyRecomp/blob/main/docs/PORTABLE_SHADER_PACK.md
- Separate portable shader bank from device-specific pipeline cache. Validate SPIR-V, stage interfaces, bindings, constant layout, vertex input, attachment formats, sample count and blend/depth/stencil. Full shader-bank count alone cannot prove a working frame. Reuse PSOs only under full state identity. Batch known PSO preparation before critical draw sequence; measure cold and warm separately. Never omit a draw because the pipeline is not ready.
- Forza example: sequential waits for 20 new pipelines, each reported as 3–4 ms, caused stalls despite fast individual compilation. Validate on Hulk before assigning a gain.
- Existing hot PSO reuse in main is not a substitute for complete draw coverage.

## GPU-03: Resolve, synchronization and resource lifetime (SPEC / CANDIDATE)
- https://docs.vulkan.org/guide/latest/development_tools.html
- https://docs.vulkan.org/guide/latest/swapchain_semaphore_reuse.html
- https://docs.vulkan.org/samples/latest/samples/performance/pipeline_barriers/README.html
- https://neri.deimos.studio/recomp/renderers/edram/
- https://neri.deimos.studio/recomp/what-didnt-pay-off/
- Trace original color/depth, resolves and texture consumers; compare by identity/content rather than unstable guest addresses. Use exact resource barriers and fence-governed lifetimes. A graphics-submit fence alone does not establish presentation completion. Diligent owns actual swapchain internals; inspect pinned implementation before changing semaphore management.
- GPU-assisted and synchronization validation in dedicated diagnostic runs; profiling runs without validation overhead. No blanket removal of copies/barriers. Forza's results include small or statistically inconclusive resolve optimizations; do not repeat them without Hulk evidence.

## GAME-01: Native settings, timing, audio, saves (CANDIDATE)
- https://neri.deimos.studio/recomp/player-systems/
- https://www.gafferongames.com/post/fix_your_timestep/
- https://docs.godotengine.org/en/stable/tutorials/physics/interpolation/physics_interpolation_introduction.html
- https://github.com/AD010/superman_returns_recomp (tree e0994a349ac33a8f18511a24ee8f9e3dd87d7870, previously inspected native graphics synchronization and frame loop)
- https://github.com/AD010/Spider-Man-3-Recomp (tree f7e4bd95c0e88c8c6bb228a8d6d4aff3d7322721, README claims; public source tree did not expose renderer code during prior inspection)
- Prove each settings field has a live reader and measurable effect; recover existing original widget structure, preserve input ownership, verify actual keyboard glyph geometry. Use original PC build for semantics, not copying guest addresses. Check fixed physics step and bounded catch-up against the original game; compare 30/60/120 FPS for collisions, jumping, vehicles, script triggers and destruction. Avoid changing Havok's original time step by guessing. For audio preserve decoding, stream completion, FMOD event routing and mixer deadline; Superman's game-specific addresses cannot be transplanted. Validate save round-trip and original PC format independently.
- No claim that these are completed in Hulk.

## Execution order
1. Build 208 startup crash/stack and original-frame gate. If it fails, identify exact first failing operation before another full release.
2. Capture exact draw/resolve/shader sequence of a deterministic title/menu/gameplay route. Compare against original reference; first bad draw and all missing dependencies are the target.
3. Verify visible original menu, Graphics/Controls/Exit, actual glyphs, mouse/ESC, native 16:10 and window transitions. Test menu action actually changes the renderer.
4. Then measure CPU/GPU bottlenecks, cold/warm frame times and video memory; use compatible donor algorithms only when a live test proves improvement.
5. Audio, physics, save/load, later mission coverage and independent runtime acceptance; track each as incomplete until verified.

No private game assets, disassembly dumps, save contents or credentials included. License and source provenance review required before importing donor code. Cross-language searching included English, Russian, Spanish, Portuguese, Japanese and Chinese terms; strongest directly verified technical documents were mostly English with Portuguese Superman documentation previously inspected. This is a targeted research pass, not a claim to have exhaustively read every platform or language.

## GPU-04 / GAME-02: FH1 ReImagined (2026-11-30, distinct from Pinyon Shift)
- Donor https://github.com/AD010/ForzaHorizon1-ReImagined tree 2fd584478c86a2cda6569c22d53df9bd38dbed63. README identifies GPL-3.0-or-later and ReIGlue SDK fork. Reference only pending license compatibility; do not transplant GPL source indiscriminately.
- https://github.com/AD010/ForzaHorizon1-ReImagined/blob/main/docs/shader_prebuild.md : upstream reports 99.5% of 1715 observed shaders reconstructed, 1568/1612 (97.3%) stored pipelines reconstructible. Runtime vertex binding changes fetch layouts, export destination/clamp and unused exports (ALU NOP); exact XXH3 match required. Shader pack coverage is not pipeline coverage. Check Hulk's existing alias/binding machinery against these categories rather than duplicating it; Forza offsets/masks are not verified for Hulk.
- https://github.com/AD010/ForzaHorizon1-ReImagined/blob/main/docs/native-renderer.md : upstream reports 64% of race draws from foreign command lists, including offline model lists. Native architecture is a staged TU4 plan, not evidence that full native mode is complete. Capture list ownership/flush points as well as XDK Draw wrappers; preserve render order, dependencies and guest sync. GTX 1650 Ti laptop reported 7.9–8.1 ms draws of 15.5–15.7 ms GPU frame; transfers 3.2 ms, loads 1.9 ms, resolves 1.7 ms. Do not project onto Hulk. Shadow-mask prototype no measurable speed gain.
- https://github.com/AD010/ForzaHorizon1-ReImagined/blob/main/docs/graphics-menu.md : original difficulty widget layout reused for Graphics, staged choices, atomic persistence, renderer apply between frames and rollback on failure. Reported RTX 5060 Ti TU4 test at 2560x1440 and 120 FPS cap. Native 16:10 Hulk not established by this. Verify actual EoR widgets and settings readers; use independent transaction design, not foreign offsets.
- https://github.com/AD010/ForzaHorizon1-ReImagined/blob/main/docs/resource_cache_lifetime.md : upstream controlled replay demonstrates a compatible pointer retain/eviction race, narrow pin gate and release outside gate. Candidate for Hulk resource lifetimes; not established cause of 0xC0000005.
- https://github.com/AD010/ForzaHorizon1-ReImagined/blob/main/docs/framerate.md : upstream reports motion-displacement variation at 144 FPS dropping from 16.5% to 2.6–2.8% with corrected frame time. Forza uses variable physics substeps; do not copy into Havok without validating original step semantics.

## Linear completion gate — owner direction 2026-11-30

Resume from current main, never restart extraction or replace the existing implementation wholesale. The only active critical path is the first unverified acceptance gate. A source commit, synthetic test, or compiled ZIP alone is not a completed game feature. Research donor ideas only as needed for the active blocker; defer speculative tuning and unrelated changes. Record the failing revision, exact first failure, minimal fix, focused test, and observed acceptance evidence. Preserve verified behavior; if a regression occurs, isolate it and correct the regression before continuing. Do not disable gates or repeatedly run a known-failing revision. Keep one manual Release workflow and avoid competing builds. Coordinate with concurrent main changes using fresh HEAD and non-force updates.

Checkpoint: Release 208 (9f47f82479b5b13e2a22d5d7c1feed6ad07b3f97) is compiling, preflight passed. Last observed launch failure is Release 206 (0xC0000005, zero native source frames); its exact fault site is not yet confirmed. Current source baseline fb662e4b2d078e8098acb68a513396059184a67a includes a shader normalization cache not in 208, not yet compiled or benchmarked. Active gate: launch without exception, then complete actual EoR Vulkan frame. Use 208 outcome to decide the next fix; do not treat isolated shader optimizations as progress toward frame acceptance without evidence.

Sequential gates: launch; complete original frame; visual parity; original menu (Graphics/Controls/Exit); PC input/glyphs/ESC; Windows display/HDR/Alt+Tab; sustained 60+ FPS with correct original time semantics; Havok behavior; audio; PC save round-trip; removal of residual console dependencies; final archive and playthrough. Where an earlier gate requires a later subsystem, fix that dependency within the active gate; do not pretend gates are independent. Recheck previously passed criteria after changes. Do not label any unverified feature complete or publish invented readiness percentages.
