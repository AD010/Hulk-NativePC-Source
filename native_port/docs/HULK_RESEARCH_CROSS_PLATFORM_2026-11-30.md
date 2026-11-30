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
