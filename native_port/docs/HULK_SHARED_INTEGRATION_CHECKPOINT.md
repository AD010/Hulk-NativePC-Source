# Current verified continuation — 2026-12-11

**Current `main` HEAD before this checkpoint:** `521563af11ef55fe5c8598e3d9d166827da4f30e`.
Project is continuing in-place. Do not restart extraction, do not replace the best renderer with an unverified backend, and do not create another branch/workflow.

## User's current integration rule
- Hybrid transition: keep the existing NativeXRenderer/ReXGlue EoR/Vulkan path as the visual baseline until an independent XEXRecomp path produces equal-or-better pixels, menu/input behavior and gameplay.
- Accept only source changes that preserve or improve current output. Do not replace working color/depth/resolve/AA paths with guessed implementations or PM4/EDRAM paths that the host does not consume.
- One existing manual Windows workflow only. Default target is now `xbox_nativepc_legacy` (current best visual baseline); `xbox_xexrecomp_qa` is optional compile-QA, not a playable build.
- Do not add more branches, test-only scaffolding, duplicate workflows or repeated diagnostic builds. Keep only regression checks that protect actual behavior.

## Latest main changes made during the 2026-12-11 continuation
- `d0b2032ac1023db373cc3ea49a13d66794240f4a`: manual workflow default changed back to the existing NativePC visual baseline. This preserves the ability to compile the current best renderer while XEXRecomp is not visually equivalent.
- `a07a615f8bda061cd06492dc913f144e80ad3ee9`: XEXRecomp `PassFence` now queues a native backend completion wait before guest writeback; a private marker makes `ThreadedBackend::PassSignals()` join the wait job. `WaitForGpu` retains the original PPC ticket/timeout path when the USA CPU-fence flag is active or unreadable.
- `8e9afc9b5c2c5a9bd74de47fddf7310d6858f403`: root README updated to describe the hybrid baseline/migration policy.
- `521563af11ef55fe5c8598e3d9d166827da4f30e`: XEXRecomp README now marks it as a migration candidate, not a visual replacement.
- PR #9 (`Reconstruct USA XDK 6534 query, ring and tiling ABI`) was closed unmerged. Its proposed original `EndTiling`/`MakeSpace` PPC wrappers were not copied into `main`: the guest ring/PM4 execution path is not consumed by the native host renderer, so switching those calls without a complete host mapping risks regressing the current output. Type-9 CPU reduction alone does not provide the real GPU query-page producer/readback.

## Preserved renderer and visual-quality work on main
- `native_port/incredible_hulk.toml`: `hulk_world_anisotropy=16`, `hulk_world_full_mips=true`, `hulk_eor_spatial_aa=true`; city LOD/fog settings retained.
- Native EoR final-output spatial AA is source-wired through `EorWin32VulkanHost::SetSpatialAa` → `VulkanColorTransfer::Copy` → `DrawSpatialAa` using `BuildNativeSpatialAaSpirv`. It is restricted to supported linear RGBA8/BGRA8 non-backbuffer copies; if shader admission is unavailable, exact unfiltered presentation is retained and the live option is disabled rather than presenting a bad frame.
- The legacy NativeX path separately retains the strict pre-HUD 4x MSAA scene-resolve AA patch; it is not a fullscreen post-HUD filter.
- Xenos cube-gamma SPIR-V lowering and its ordered-greater-or-equal opcode correction are on main (`eeaf5b684d30`, `960bac74068e`).
- Detached depth-only shadow target/color-mask compatibility fixes are on main (`2a96fbb8257d`, `28d6cc3edf1f`, `0b40aa00b0e8`, `ca7b893add68`). Do not revert them.
- Existing AOT shader bank, PSO key/cache, resource residency, source mip, Resolve/depth, render-target alias and live Draw ownership work remain in main. The 5,194 original shader sources and four private HEOR metadata banks remain private in `hulk-cloud`; never republish them to public GitHub.

## Title-update, menu and platform status
- The four USA-safe TU1 corrections (water origin/trajectory/exit and ledge-region rejection) remain represented by the existing legacy patch chain and XEXRecomp instruction hooks. They are USA-specific equivalents, not a European XEXP applied to the USA XEX; gameplay validation is still required.
- PC settings/actions, original EoR pause-page/VM work, input bindings and exit path remain present. The legacy host `pc_menu.cpp` still uses ImGui for its PC overlay; do not describe the no-ImGui final UI requirement as complete.
- Native XAudio2, native save path and serializer infrastructure remain source work; end-to-end audio/save migration and playthrough are not certified.

## Build evidence and current release gate
- Latest successful manual Windows Release observed: run `48562308669`, source SHA `edd2616bf399140dab0199098393d2f1eafadada` (2026-12-10 13:58 UTC). Windows compile/package and private candidate assembly passed.
- In that run, the optional owner-only full-game cloud visual test was **skipped**. Therefore it does not prove a complete game scene, menu, HUD, first independent EoR Vulkan Present, or pixel parity.
- Current `main` is newer than that successful build. The detached-depth/shadow changes and the 2026-12-11 workflow/fence edits have not yet been verified by a Windows build. The GitHub connector available to this session has no workflow-dispatch action; do not claim a new build was triggered.
- The current default manual target is the existing NativePC baseline so the next user-triggered build compiles the renderer with the best preserved image path. XEXRecomp remains compile-QA until runtime and visual parity are demonstrated.

## Non-negotiable acceptance gates still open
- First complete, authentic in-game Draw → material/effect → original shader → resident texture → render target/depth/Resolve → one native Vulkan Present, with actual frame pixels captured and compared.
- Fix remaining pixel/alias/resolve issues only from concrete source/GPU evidence; no global scale hacks and no replacement of correct output by an unverified postprocess.
- Original menu/settings/Exit and keyboard/mouse in real game; remove ImGui only after an equivalent native frontend is actually integrated.
- USA TU1 gameplay behavior, XAudio2 events, Xbox-free PC saves, correct projection/resolution/DPI/Alt+Tab, Havok timing and stable performance.
- No 60+ FPS claim until physics/animation/door/collision behavior is validated.

---
# NativePC shared integration checkpoint — 2026-11-30
Scope: AD010/Hulk-NativePC-Source/main, USA Xbox 360 game to independent Windows x64.
This file records evidence and gates, not a claim of completion. All chat workstreams must
re-read actual HEAD and inspect current diffs before writing. Do not restart extraction.
Original PC2008 D3D9/Win32 ASI work in pc2008_mod/ is a separate workstream.
Private original assets and existing offline banks remain in AD010/hulk-cloud;
do not publish game binaries, archives, saves, generated proprietary data or credentials.

## Confirmed GitHub baseline before this commit
- main: af06728524805bfd60e7b856e447c97b08a122d6
- Last successful manual Windows Release #200: 955875b1b60ef7bb6b24833fcc780a4ba50f4291
  https://github.com/AD010/Hulk-NativePC-Source/actions/runs/46307978907
- Six commits after that successful build, not yet proven by a new Windows Release.
- integration/xex-native-ui-20261129: 0 ahead / 159 behind main; already contained.
- ci/native-x-d140-migration: 69 ahead / 2168 behind main; do not merge wholesale.
- Recent main changes: c10c6432c328 (opt-in observed EoR pass ledger),
  ea1cd514c9a6 (Havok typed graph), af0672852480 (replacement XAudio2 room state).
- Local isolated test executables for these three changes ran successfully;
  full Windows build and game acceptance are separate requirements.

## Acceptance matrix
| System | Existing evidence / source path | Remaining release gate |
|---|---|---|
| EoR Vulkan | eor_xdk_hook_bridge.cpp, eor_native_frame_executor.cpp, eor_diligent_aot_backend.cpp | First complete authentic scene Draw/Resolve/Present, not fallback or synthetic frame. Inspect first rejected source Draw; never relax admission to mask missing glyphs/materials. |
| Original UI | eor_original_frontend_exit.h, eor_original_pc_menu.h, eor_pc_prompt_bank.h | Actual original frontend/pause pages Graphics/Controls/Exit, PC glyphs from HEORPCU1, cursor and Esc, visual proof. No ImGui substitute. |
| Input | launcher/native_input_win.cpp, native_mouse_rearm.h | Keyboard and native mouse, 175% DPI, Alt+Tab and focus recovery, no controller required. |
| Havok | eor_original_havok_catchup.h, eor_havok_packfile.cpp | Original 60 Hz scheduler already source-pinned; native object instantiation, class layouts, MOPP and solver not yet proved. Preserve original Xbox collision content (2600 records vs 825 PC). |
| Audio | eor_native_audio_xaudio2.cpp | Native playback of real original FMOD events, sample selection, looping, child events, spatial/DSP; remove compatibility route only after audible verification. |
| Saves | native_pc_progress_store.h, native_pc_save_migration.h | Documents/SEGA/The Incredible Hulk, native read/write/reload with all fields retained; no XUID/XAM, no silent loss or retail PC overwrite. |
| Assets | eor_archive.cpp, eor_original_archive_layout.h | Native Data/Assets layout, authenticated Xbox resource family, no mandatory XENON tree or default.xex at launch. PC assets only as proven technical references. |
| Shaders | eor_spirv_bank.cpp, eor_diligent_spirv_shaders.cpp | Source-authenticated bindings, actual full-frame material and PSO coverage, no substitutions. |
| Runtime | BUILD_WINDOWS.ps1 and existing single manual workflow | Standalone Windows x64 without Xbox runtime/ReXGlue/NativeX/Xenos imports; verify actual packaged binaries, not just configuration flags. |
| Display / performance | eor_win32_vulkan_host.cpp | Physical 2560x1600 and other PC modes, no fixed 720p or forced upscaling, HDR, correct projection, stable 60+ FPS with original physics, destruction/HUD/LOD correctness. |

## Working rules
One existing manual Release workflow only. No force push, no whole-branch reset,
no blind upstream SDK replacement. Use current HEAD and compare-and-swap writes.
Do not report a passed test unless actually executed, or mark a system complete
on static code evidence alone. Do not call a synthetic Vulkan scene a full game frame.
No archive re-extraction from scratch. Keep private data separate from source.
Before claiming release, record exact SHA, Actions run, full game visual/functional
proof and measured FPS. This is the shared checkpoint to update as evidence changes.
