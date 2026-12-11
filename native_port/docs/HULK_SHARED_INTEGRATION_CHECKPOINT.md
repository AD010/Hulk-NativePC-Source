# Current follow-up checkpoint — 2026-12-11

**Last code/CI revision inspected for this record:** `c3d39b5633364f5de797a82fa7547d7420da9e5e`.

## Direct XEX build follow-up

- The previous two direct-runtime runs (#417 and #418) failed at USA XEX hash authentication before CMake or compilation. The diagnostic printed an actual digest identical to the pinned value, so the prior PowerShell expression was defective.
- `xexrecomp_port/tools/verify_xex_sha256.py` now validates a 64-character hexadecimal digest and compares it with the file's streamed SHA-256. `test_verify_xex_sha256.py` has seven local Python tests covering valid case/whitespace, mismatch, malformed value, missing file, directory input, and successful/failed CLI calls. These seven tests passed locally in this session.
- The manual Windows workflow now invokes that verifier and runs its regression tests before fetching private build inputs. A stale reference to the removed PowerShell `$actual` variable was removed.
- Five existing direct USA ABI regression programs (`event_test`, `indexed_up_test`, `fence_delivery_test`, `query_samples_test`, `test_tu1_semantics`) are now registered in `xexrecomp_port/CMakeLists.txt` behind the runtime/testing options. The manual Windows workflow builds and executes them in a distinct `abi-tests` phase before XDK scan/PPC codegen.
- The five C++ ABI source programs were not compiled or executed in this environment because GitHub source downloads were unavailable to the local container. A separate local CMake harness with mock sources verified the new CMake target/CTest wiring (5/5 mock executables); it does not validate the real ABI programs. No Windows Actions run exists for the latest commits, and no new runtime package has been produced or tested. The workflow is still manual (`workflow_dispatch`).

## Visual integration status — unchanged and not certified

- `xexrecomp_port/src/common/` currently contains only `game_info.cpp`; `xexrecomp_port/src/game/` contains the USA TU1 hooks and TU1 semantics header. There is no EoR AOT/Diligent renderer implementation in the direct XEX target.
- `xexrecomp_port/CMakeLists.txt` imports selected shared helpers (GPU watchdog, engine index allocation, alpha blend semantics, save helpers) into the pinned XEX SDK. This is not equivalent to integrating the original EoR shader/material/texture/scene/render-target pipeline.
- The full NativeX/Diligent EoR implementation remains under `native_port/` as reference/source work and is not selected or linked by the primary Direct XEXRecomp build. Do not claim that its shader bank, live FIFO, MRT/depth/resolve path, native menu, or captured game-frame work is present in the direct executable.
- The direct SDK still includes its upstream ImGui implementation. The requested no-ImGui PC frontend, original EoR visual parity, captured authentic gameplay frame, native input/menu, audio, Havok, saves and stable performance have not passed acceptance.
- Do not call the port complete, publish a playable release, or claim visible in-game improvement until the latest manual Windows workflow succeeds, first-launch recompilation reaches a real scene, and the real game frame is captured and checked against the original EoR assets/shaders.

---
# Current verified continuation — 2026-12-11

**Source baseline inspected for this record:** `63cf9261b0e404ae83ed7938d4002b783c866f25`. This checkpoint was committed as `9d2376d1095536580084470776ec6e23dc2290da`.
Project continues in-place. Do not restart extraction, replace verified source evidence with guesses, or create another repository/workflow.

## Current integration rule

- There is one NativePC game build: **direct XEXRecomp**, selected as `xbox_nativepc` in the existing manual Windows workflow. The ReXGlue/NativeXRenderer game build is no longer a workflow option.
- `pc2008_asi` remains a separate original-PC 2008 project target; it is not an alternative Hulk Xbox 360 port.
- Keep private original USA game data and generated PPC code in `hulk-cloud`. Public `main` remains source-only.
- Do not call the runtime fully migrated or release-certified until first-launch code generation, the full game, EoR rendering, original menu/input, saves/audio and gameplay have been verified.

## Direct XEXRecomp build path on main

- `.github/workflows/hulk-free-windows.yml`: one game target, `xbox_nativepc`. The former `xbox_nativepc_legacy` and `xbox_xexrecomp_qa` choices/jobs have been removed. The separate PC2008 ASI job is unchanged.
- `xexrecomp_port/CMakeLists.txt`: `HULK_XEX_BUILD_RUNTIME=ON` configures the first-launch NativePC runtime. `HULK_XEX_BUILD_CERTIFIED` is deliberately separate and remains blocked by the runtime profile gate; do not bypass it by renaming flags.
- The Windows build now separates symbol scanner, PPC recompiler, game code generation, Windows host and generated game DLL into distinct build phases. This replaces the former combined host/DLL build command that failed without identifying the failing target.
- The private runtime ZIP contains `HulkXexNative.exe`, runtime dependencies, the pinned first-launch compiler, XDK 6534 layout/configuration and `NATIVEPC-RUNTIME-README.txt`. It intentionally excludes the user's original `default.xex`, ARC/IND data, generated PPC source and the generated game DLL. The user's matching USA XEX and original game data must be placed under `assets/`; first launch generates the game code locally.
- The package is a native Windows runtime candidate, not a claim of gameplay or graphics certification. A first-launch compile or successful Windows link alone is not a completed game.

## Source/branch audit — 2026-12-11

- `migration/xexrecomp-primary-qa` is eight commits ahead of its merge base, but its changes are limited to the existing workflow and documentation. The XEXRecomp CMake and source/HLE files checked against `main` are identical; there are no additional C++ fixes to merge from that branch.
- The `qa/eor-*` branches are hundreds of commits behind `main` and their changes are in the old `native_port/` NativeX/Diligent path. Do not merge them wholesale into the direct XEXRecomp runtime.
- `fix/eor-*`, `integration/eor-swapchain-headroom` and `hotfix/build-363-window-responsive` also modify the old NativeX UI/render path, not the direct XEXRecomp HLE.
- `fix/xenos-cube-gamma-transfer-20261210` is not safe to merge: it changes the SPIR-V comparison instruction from opcode 190 to 194. In the Khronos SPIR-V grammar, 190 is `OpFOrdGreaterThanEqual`; 194 is `OpShiftRightLogical`. Main's opcode 190 is correct for the threshold comparisons. The branch change would introduce invalid shader semantics.
- `integration/xex-native-ui-20261129` is already behind main; it has no additional direct XEXRecomp implementation to bring forward.

## Renderer and shared-source boundary

- The accumulated NativeXRenderer/EoR renderer source remains in `native_port/` as reverse-engineering/reference source. It is **not** selected or linked by the single direct XEXRecomp game target.
- The direct build currently imports specific shared helpers: `eor_native_gpu_watchdog.h`, `eor_engine_index_allocation.h`, `eor_original_blend.h`, and the native save-root/commit/metadata helpers. This does not mean the full legacy AOT shader bank, Diligent material/PSO pipeline, NativeX depth/resolve or spatial-AA implementation has been ported to the direct runtime.
- Preserve the historical NativeX gamma, shadow, MSAA/resolve, mip/residency and render-target work as source evidence; port each piece only where the direct XEXRecomp backend has a matching execution point and an authenticated ABI. Do not copy shader code into an unrelated path just to claim feature parity.
- The 5,194 original shader sources and four private HEOR metadata banks remain private in `hulk-cloud`; never republish them to public GitHub.

## XDK 6534 runtime gates still open

- `profile_check.py --require-runtime` intentionally refuses certification with `6534 HLE ABI and game regressions not yet certified`. Do not remove this fail-closed guard without implementing and verifying the missing semantics.
- Confirmed documented differences include USA `D3DDevice_EndTiling` returning `E_OUTOFMEMORY` where generic HLE returns zero; `D3DQuery_GetData` writing an extended 16-byte type-9 result when requested; and original `D3D_MakeSpace`/`D3D_WaitForGpu` segmented ring and recovery behavior.
- The query/event, D3D12 segment-carry and Vulkan sample-lifetime paths have source implementations, but their full Windows/GPU/game behavior is not certified. Do not infer the real GPU query-page producer/readback from CPU ticket state alone.
- USA Title Update water origin/trajectory/exit and ledge-region corrections have XEXRecomp instruction hooks in `config/game.toml` and `src/game/tu1_hooks.cpp`; in-game behavior still requires verification.
- Original EoR graphics/material output, PC-style UI and mouse/keyboard, native saves/audio end-to-end, DPI/resolution/HDR/Alt+Tab, Havok/collision timing and stable performance remain acceptance gates. The no-ImGui final UI is not complete merely because the XEXRecomp host runs.

## Build evidence and latest failure diagnosis

- Run `48766313843` (job `149918825732`, source `66b575a232299677b570899df004db4cc4650b23`) failed in the old preflight test because it expected the obsolete target list. It stopped before private downloads or any C++/Vulkan compilation; it did not reveal a renderer/compiler failure. The stale test invocation has been removed from the current workflow.
- Historical direct XEXRecomp run `48045092267` (source `3385a19be582...`) passed the portable helper checks, USA input verification and official scanner, then failed in the former combined command `cmake --build --preset release --target HulkXexNative HulkXexNative_code`. The public log only contains the generic private-diagnostic failure; the exact compiler/linker diagnostic was not exposed in the public log.
- The current workflow splits that combined step into scanner, recompiler, codegen, host and DLL phases so the next Windows run identifies the failing stage. This is an improved build path, not proof it now compiles.
- There is no Windows Actions run after the current direct-runtime workflow/CMake/package commits. The latest successful build in the older history was the NativeX/legacy release and does not validate the direct XEXRecomp target.

## Acceptance gates before calling this a complete port

- One Windows runtime package successfully builds and is delivered to the owner-private release from the current `main` SHA.
- The package starts with the user's pinned USA XEX and data, compiles game code on first launch and reaches an actual gameplay scene.
- Authentic XEXRecomp Draw → material/effect → original shader/texture → render-target/depth/Resolve → native Present is verified with captured game pixels, not a synthetic scene.
- Original frontend/menu/settings/Exit and native keyboard/mouse work without ImGui or an emulated Xbox controller.
- USA TU1 behavior, original save migration, XAudio2 events, Havok/physics/collision, correct physical resolution/DPI/Alt+Tab and stable performance are validated in-game.
- Do not claim 60+ FPS until animation, doors, destruction and collision remain correct under the measured frame rate.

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
