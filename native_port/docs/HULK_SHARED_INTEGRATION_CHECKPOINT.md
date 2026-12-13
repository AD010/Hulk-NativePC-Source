## EoR Windows compile and Vulkan pixel failure audit — 2026-12-11

- Private diagnostics for EoR Windows run **#334** (`47423705350`, source revision `073d1b7b5c461c580bcaf7f87ff7e5f869237195`) were recovered from `AD010/hulk-cloud/private_qa/build-47423705350-attempt-1.json`. This is the actual failure record, not the abbreviated public Actions log.
- The EoR Release preflight compiled **68 selected native integration objects**, including the game entry, native input/window, native core/resource code, Diligent AOT/original pipeline/shader modules, EoR frame executor, EoR XDK hook bridge, Win32 Vulkan host and startup. The log states `All selected real Release integration objects compiled`; the cloud Vulkan probe and `hulk_cloud_vulkan_pixel_test.exe` also linked. This is evidence of successful compilation/linking for those selected objects and QA executables, **not** a full game executable build or GPU acceptance.
- The private RECTLIST log showed that the scene, sample-relayout, implicit-MSAA and quantization phases printed their required successful pixel-readback witness lines. They were falsely marked FAIL by the old marker matcher because Diligent prefixed those exact lines with ANSI SGR color sequences. Current `ci/run_hulk_rectlist_gpu_preflight.py` strips SGR codes before exact-line matching; current `ci/test_hulk_rectlist_gpu_preflight.py` explicitly tests all witnesses with ANSI color prefixes and rejects near-matches. The old four marker failures are therefore a test-harness false negative, not four demonstrated GPU failures.
- The same run exposed a separate, genuine failure in the RECTLIST phase: after a color-only FillRect draw, reattaching the DSV and issuing a depth-only Clear changed color pixels (`Detaching or restoring the DSV changed color pixels`). The required readback test was right to block the release.
- Commit `4769cf816934c7ae5c949f224aa047f2e8e8b6b9` changes `DiligentSceneTargets::ClearVerifiedOriginalXdk`: when a depth/stencil clear occurs with a color image selected, it ends the current attachment scope, executes the requested color/depth/stencil clears, then restores the exact logical EoR attachments. It does not skip the clear or weaken pixel equality. This is a source-level fix candidate only until the same Windows Lavapipe pixel test passes.
- The current public workflow `.github/workflows/hulk-free-windows.yml` runs the separate direct XEXRecomp candidate and does **not** run `native_port/BUILD_WINDOWS.ps1` or the EoR Lavapipe test. Its current run #436 (`48796778749`) therefore cannot validate this EoR patch. A new EoR Windows/Lavapipe run with the authenticated private shader pack is still required.
- Do not mark the DSV issue, EoR GPU QA, full EoR game link, or final unified XEXRecomp+EoR executable as complete until that EoR-specific run passes and the actual game reaches an authentic frame.

---
# Current follow-up checkpoint — 2026-12-11

**Direct XEX code/CI revision inspected for this record:** `c3d39b5633364f5de797a82fa7547d7420da9e5e`. Renderer ownership was re-audited against the current `native_port/CMakeLists.txt`, `main.cpp`, `incredible_hulk_app.h` and EoR startup implementation on 2026-12-11.

## Direct XEX build follow-up

- The previous two direct-runtime runs (#417 and #418) failed at USA XEX hash authentication before CMake or compilation. The diagnostic printed an actual digest identical to the pinned value, so the prior PowerShell expression was defective.
- `xexrecomp_port/tools/verify_xex_sha256.py` now validates a 64-character hexadecimal digest and compares it with the file's streamed SHA-256. `test_verify_xex_sha256.py` has seven local Python tests covering valid case/whitespace, mismatch, malformed value, missing file, directory input, and successful/failed CLI calls. These seven tests passed locally in this session.
- The manual Windows workflow now invokes that verifier and runs its regression tests before fetching private build inputs. A stale reference to the removed PowerShell `$actual` variable was removed.
- Five existing direct USA ABI regression programs (`event_test`, `indexed_up_test`, `fence_delivery_test`, `query_samples_test`, `test_tu1_semantics`) are now registered in `xexrecomp_port/CMakeLists.txt` behind the runtime/testing options. The manual Windows workflow builds and executes them in a distinct `abi-tests` phase before XDK scan/PPC codegen.
- The five C++ ABI source programs were not compiled or executed in this environment because GitHub source downloads were unavailable to the local container. A separate local CMake harness with mock sources verified the new CMake target/CTest wiring (5/5 mock executables); it does not validate the real ABI programs. No Windows Actions run exists for the latest commits, and no new runtime package has been produced or tested. The workflow is still manual (`workflow_dispatch`).

## Renderer ownership correction — 2026-12-11

The previous note incorrectly described the EoR renderer as reference-only. That statement is superseded by this correction.

- The production Windows game target in `native_port/CMakeLists.txt` compiles and links `hulk_eor_native_resources`, `hulk_eor_native_gpu` and `hulk_eor_win32_vulkan_host`. The resource target includes original EoR model, material, texture, shader-bank, font and frame sources. The GPU target includes the Diligent original pipeline, AOT backend, scene targets, textures, materials and the Windows frame executor.
- `HULK_EOR_ONLY` defaults to `${WIN32}`. The Windows app forces `hulk_eor_vulkan_replay=true` and `hulk_eor_exclusive_vulkan=true` before presentation setup. `IncredibleHulkApp` routes initialization through `EorInitialize`; `native_port/src/eor_win32_startup.cpp` creates `EorWin32VulkanHost` and calls `StartExclusiveEorFrames`. `native_port/src/eor_native_frame_executor.cpp` owns actual verified EoR frame submission. In this mode the independent EoR Vulkan presenter is the primary/sole rendering path; NativeX's renderer is not the selected rasterizer.
- This production renderer is not yet a fully independent XEXRecomp runtime: the current `native_port` game still uses the transitional ReXGlue guest/runtime and XDK wrapper integration to obtain original PPC execution/call evidence. That dependency is the migration work to remove, not a reason to demote or discard EoR.
- The current `hulk-free-windows.yml` workflow selects the separate `xbox_nativepc` XEXRecomp candidate. `xexrecomp_port/CMakeLists.txt` does not link `hulk_eor_native_resources`, `hulk_eor_native_gpu`, `eor_xdk_hook_bridge` or the EoR Win32 host. The direct candidate therefore does not currently carry the primary EoR renderer into its executable. It must not be presented as a replacement or visual release until the two are integrated.
- The integration goal remains one game executable using direct XEXRecomp for guest/runtime execution and the existing EoR Vulkan renderer as the primary presenter, with authenticated Draw/material/texture/depth/MRT/Resolve ownership. Do not replace EoR with the upstream XEX SDK renderer or upstream ImGui.

### Direct XEX migration candidate — remaining gates

- `xexrecomp_port/src/common/` contains `game_info.cpp`; `xexrecomp_port/src/game/` contains the USA TU1 hooks and semantics. Selected shared helpers are copied into the SDK, but the complete EoR capture/renderer path is not part of this target.
- The XEX candidate still needs a verified bridge from its native guest/HLE Draw, state, resource and Present paths into the existing EoR source-frame capture and `EorNativeFrameExecutor`. The adapter must preserve original source ownership and actual Vulkan completion semantics; linking libraries without connecting this call path would not be integration.
- The upstream XEX runtime includes ImGui and its own renderer. Neither is accepted as the finished PC frontend or renderer.
- The original EoR renderer's complete authentic gameplay-frame acceptance, original menu/input, audio, Havok, saves and stable performance still require proof. The source implementation being primary does not itself prove every game frame is already accepted or visually complete.
- Do not call the overall port complete or publish the direct candidate as the EoR-rendered game until the integrated Windows workflow succeeds and a real original gameplay frame is captured through the EoR Vulkan presenter.

---
# Current verified continuation — 2026-12-11

**Source baseline inspected for this record:** `63cf9261b0e404ae83ed7938d4002b783c866f25`. This checkpoint was committed as `9d2376d1095536580084470776ec6e23dc2290da`.
Project continues in-place. Do not restart extraction, replace verified source evidence with guesses, or create another repository/workflow.

## Current integration rule

- The manual Windows workflow currently selects one `xbox_nativepc` direct XEXRecomp candidate. Separately, the production EoR Vulkan game target remains in `native_port/CMakeLists.txt` and still uses the transitional ReXGlue guest/runtime integration. The candidate workflow is not yet the unified EoR-rendered XEXRecomp executable.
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
- The `qa/eor-*` branches are hundreds of commits behind `main` and their changes are in the `native_port/` EoR/Diligent renderer path. Do not merge them wholesale into the direct XEXRecomp candidate; inspect each renderer change against the current EoR source/ABI before selective integration.
- `fix/eor-*`, `integration/eor-swapchain-headroom` and `hotfix/build-363-window-responsive` modify the production EoR UI/presenter path in `native_port/`; they are not direct XEXRecomp HLE changes.
- `fix/xenos-cube-gamma-transfer-20261210` is not safe to merge: it changes the SPIR-V comparison instruction from opcode 190 to 194. In the Khronos SPIR-V grammar, 190 is `OpFOrdGreaterThanEqual`; 194 is `OpShiftRightLogical`. Main's opcode 190 is correct for the threshold comparisons. The branch change would introduce invalid shader semantics.
- `integration/xex-native-ui-20261129` is already behind main; it has no additional direct XEXRecomp implementation to bring forward.

## Renderer and shared-source boundary

- The native EoR Vulkan renderer is the primary rendering implementation in the `native_port` production game target, linked through `hulk_eor_native_resources`, `hulk_eor_native_gpu` and `hulk_eor_win32_vulkan_host`. It is not reference-only. It is not yet linked into the separate `xexrecomp_port` candidate.
- The direct build currently imports specific shared helpers: `eor_native_gpu_watchdog.h`, `eor_engine_index_allocation.h`, `eor_original_blend.h`, and the native save-root/commit/metadata helpers. This does not mean the full legacy AOT shader bank, Diligent material/PSO pipeline, NativeX depth/resolve or spatial-AA implementation has been ported to the direct runtime.
- Preserve and continue the EoR Vulkan gamma, shadow, MSAA/resolve, mip/residency, material and render-target implementation as the primary renderer. Port the direct XEXRecomp guest/HLE calls into this renderer only through verified ABI adapters; do not substitute the upstream renderer or claim integration from merely copying shared helper headers.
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


## 2026-12-11 — standalone EoR Vulkan gate added to the single Windows workflow

- `main` renderer candidate: `4769cf816934c7ae5c949f224aa047f2e8e8b6b9` suspends the original color/depth attachment scope before a depth/stencil image clear and restores the exact original attachments. This specifically targets the previously observed FillRect DSV detach/reattach pixel mismatch. It is not yet certified until the Lavapipe pixel readback passes.
- `native_port/CMakeLists.txt` commit `f6ce1f525bedb11c319f0752001dc596b9244d00` exposes `hulk_cloud_vulkan_pixel_test` inside `HULK_NATIVE_EOR_VULKAN_ONLY`. This links the existing production `hulk_eor_native_gpu` target, not a substitute renderer, and returns before ReXGlue/NativeX/XEX game targets.
- Existing single workflow commit `6a497fb43e7e88ed33f0db2d2733e2816e48e644` adds a mandatory independent EoR build/readback stage after direct XEXRecomp compilation. It fetches the pinned DiligentCore revision `074060cfd1db73064d7a18cf40df86af6531520c`, authenticates the existing private `Hulk-EoR-Offline-USA.zip`, builds the EoR GPU pixel test, and requires the five Lavapipe readback phases to pass before delivering the XEXRecomp candidate package. Private logs remain in `AD010/hulk-cloud`.
- Action run `48799465572` (commit `6a497fb43e7e88ed33f0db2d2733e2816e48e644`) completed successfully. Windows host and generated game DLL compiled; all five isolated, authenticated Lavapipe readback phases passed. This proves the specified GPU fixtures and libraries, not a complete game frame.
- This gate proves only that the same EoR GPU libraries compile without ReXGlue/NativeX and that their isolated pixel fixtures preserve the specified pixels. It does not yet connect the direct XEXRecomp guest/HLE Draw calls to EoR material/Draw/Resolve/Present and is not a full-game runtime or gameplay/FPS acceptance test. Keep the final integration gate closed.


## 2026-12-11 — corrected NativePC/XEXRecomp migration direction

### Product architecture (authoritative)

- The product remains the established `native_port/incredible_hulk` Windows NativePC application and its existing `hulk_native_core`, asset locator, native save root, original PC input/menu, XAudio2/FMOD work, Havok scheduler, EoR archives/materials/shaders, Diligent EoR GPU backend and exclusive Win32 Vulkan host.
- `xexrecomp_port/` remains an isolated research/integration workspace for the pinned XEXRecomp generator, USA XDK 6534 semantics, PPC ABI tests and source patches. It is not a second product, a release executable, a replacement assets root, or the destination for the retail package.
- Integrate the XEXRecomp CPU recompiler, CPU dispatcher, XEX loader, kernel/XAM services and only the required XDK HLE surface into the existing NativePC host. Do not compile upstream `runtime/app`, its ImGui UI, generic GPU backends, SDL game UI, or the upstream game-data launcher as the Hulk application.
- Preserve the existing native game-data picker/root and authenticated USA data audit in `native_port/src/assets_locator.cpp`. Preserve the existing Windows Documents save service and save transaction/migration code. Do not make `assets/default.xex`, upstream `settings.toml`, upstream XUID/profile folders or upstream application UI the new product contract.
- Preserve original EoR rendering code: `hulk_eor_native_resources`, `hulk_eor_native_gpu`, `hulk_eor_win32_vulkan_host`, EoR shader/material/texture banks, scene target graph, native resolve and sole presenter. Guest Draw/SetRenderTarget/SetDepthStencil/Clear/Resolve/Present must feed this path directly after source validation.
- Replace the current ReXGlue/NativeX/Xenos observation/execution hooks with direct XEXRecomp guest-context hooks and a CPU-side USA 6534 D3D state/HLE model. That model must own guest-facing resource handles, render-target/depth state, viewport, sampler/shader identity, query/fence state and source frame chronology. It translates these operations to the EoR frame/target/resolve interfaces; it does not emit or replay Xenos PM4.
- Do not emulate Xbox EDRAM as a physical GPU backend. Preserve only the guest-visible CPU ABI and resource/tiling/resolve semantics that the original title requires. The XEX runtime's 32-bit guest virtual memory and physical-address aliases are CPU/kernel address semantics; they are not themselves an EDRAM renderer and must not be confused with PM4 execution.
- Keep a single conventional PC executable identity already owned by the NativePC project. Do not rename the application after the upstream XEXRecomp implementation or expose internal build target names to players.

### CPU/ISA policy

- No AVX or AVX2 minimum is permitted for the executable. Use an x86-64-v2/SSE4.2+POPCNT baseline for the host only if it matches the existing Windows support policy; do not add `-march=x86-64-v3`, `/arch:AVX2`, or an unconditional AVX requirement.
- XEX-generated code is compiled on the player's machine during the first-start compile flow, as in the current XEXRecomp/Saints Row/FCIP design. `-march=native` there is local to that machine and may use its available ISA; do not ship a CI-generated `-march=native` PPC DLL to arbitrary CPUs. If a future release uses prebuilt guest DLLs, build a portable baseline variant and add optional runtime-dispatched optimized variants; never distribute a runner-specific binary.
- The Saints Row and FCIP references are architectural examples, not sources to transplant wholesale. Both retain their own `<Game>.exe`, `settings.toml`, `assets/` and game-owned renderer/audio/input code; both use an x86-64-v2 host preset and first-start guest compilation. Hulk keeps its own established NativePC asset/save and EoR interfaces instead of copying those folder contracts.

### Proven ABI incompatibility and first adapter

- ReXGlue's `PPCContext` is a named-register structure with per-register wrappers; XEXRecomp's structure uses `r[32]`, `f[32]`, `v[128]`, `cr[8]`, scalar FPSCR/XER fields and different runtime members. They are not layout-compatible. No cast, pointer alias or direct `PPCContext&` substitution is allowed.
- New `native_port/src/eor_xex_guest_context_view.h` provides an explicit snapshot/commit projection for exactly the GPR/FPR/LR fields currently read by the EoR guest-observation sources. It preserves unexposed registers, has explicit Refresh/Commit boundaries and uses a separate host FP-control accessor rather than treating XEX guest FPSCR as the host MXCSR.
- `ci/eor_xex_guest_context_view_test.cpp` tests register mapping, low-word GPR writes, FPR/LR mapping, untouched-register preservation, host FP-control access and refresh. It is added to the `HULK_NATIVE_CORE_ONLY` CTest suite. The test source was compiled locally with Clang 17 using `-std=c++20 -Wall -Wextra -Werror` and passed.
- This adapter is a foundation only. It is not yet used by `eor_xdk_hook_bridge.cpp`, it does not yet wrap nested `PPCFunc` calls, and it is not evidence that live XEX guest Draw calls reach EoR Vulkan.

### Superseded packaging detour and build guard

- The prebuilt-only upstream package detour from commits `2b844dc7bb02fa30b3a9d8156d6e980afec1f52f`, `d3cd9fc09338c78d99db3fb518bddc75818e65c0`, and `4289fbd631e597eae8ecf903f0f456c9ca323687` was reverted by `be71a0b938f78b3ce3e187ec172e84741d161958`. Do not use its `Hulk-NativePC-Standalone-Candidate` archive as the project build or release.
- The old upstream-style `HulkXexNative.exe` bootstrap archive is likewise only a recompiler research candidate. A successful upstream host/game-code build and isolated EoR test do not certify an integrated NativePC game.
- The existing single Actions workflow is now manual-dispatch only (commit `5907d7125fbec62f4210bc5e18508e5cc050d38d`) so ordinary source commits do not publish or hand out another misleading isolated candidate while the actual EoR/XEX integration remains open.
- Do not reopen a retail package/upload step until the built executable is the existing NativePC application linked to direct XEX guest execution, native asset discovery/save services and the EoR-only graphics path; then require startup, menu, authentic full-frame, audio, Havok, saves and in-game functional acceptance. The #437 GPU fixture result remains valid but limited.


### Static XEX guest-code linkage — 2026-12-11

- The pinned XEXRecomp Windows dispatcher normally loads generated PPC code from a separate DLL. The SDK's generated translation tables are already declared as link-time C symbols (PPCFuncMappings, PPCImports, PPCCodeBase, PPCCodeEnd, PPCEntryPoint, PPCBodies, PPCExactCallees, PPCSymbols, and PPCLayout).
- Added xexrecomp_port/tools/patch_sdk_static_dispatch.py and its regression test. It adds Windows dispatch::LoadBuiltin() beside the upstream DLL loader. Static mode binds those symbols directly, validates 4-byte-aligned nonempty code bounds and an in-range aligned entry point, and validates XDK layout keys when the generated image declares them. The upstream loader is retained for research tools.
- The patch's exact source anchors were checked against pinned SDK f1893f38e089cff4c3e60e44d6e0c8a8f0a0066e: each anchor occurs exactly once. Fixture tests passed for patch application, idempotency, preservation of the development DLL loader and rejection of unknown source anchors.
- The XEXRecomp research CMake configure now executes the fixture regression and then applies the patch to the fetched pinned SDK before including its CMake targets. The next manual Windows research build will therefore compile the actual modified dispatcher source; that compile has not yet been run.
- The architectural target is a single existing Hulk host plus an internal guest-runtime module containing statically linked generated PPC code. This avoids shipping a second game-code DLL or an end-user compiler folder. The module boundary is required because ReXGlue and XEXRecomp both currently declare global PPCContext, PPCFunc and PPCFuncMapping; their headers and generated tables cannot safely be co-included or directly linked into the same C++ namespace/symbol space.
- This is not yet wired into native_port/CMakeLists.txt or the existing incredible_hulk.exe. The runtime module's selected CPU/kernel/XAM/XEX sources, C ABI to the host, boot call using assets_locator.cpp, native save service and custom USA 6534 D3D HLE still need implementation. Do not package or call this a usable game runtime.


### XEX guest memory and direct EoR host-call ABI — 2026-12-11

- The pinned XEXRecomp `runtime/kernel/memory.h/.cpp` reserves a 4-GB guest VA map, with physical aliases at `0xA0000000`, `0xC0000000`, and `0xE0000000`. Its `MapWindowEnd` mapping places the 4-KB high alias one host page (0x1000) beyond the guest offset and wraps the final page, exactly matching `eor_guest_memory_range.h::PlanGuestMemoryRange`. Therefore the existing EoR guarded reader can consume the XEX runtime's `mem::Base()` pointer; do not copy/repack the guest address space.
- Added `native_port/src/xex_guest_runtime_api.h` with a versioned C ABI snapshot (`HulkXexPpcRegistersV1`, `HulkXexGuestCallV1`, nested-guest-call function pointer and `HulkXexHostServicesV1`). This is a transport contract only; it contains no ReX or XEX C++ runtime types.
- Added `native_port/src/eor_xex_host_bridge.cpp` to the existing `incredible_hulk` Windows host when the current EoR XDK bridge is enabled. Its `HulkNativeBuildXexHostServicesV1` registers a source-call callback. The callback validates ABI version, struct size, guest base and 4-GB map size; creates a temporary ReX named-register context through `XexPpcContextView`; then routes only the source-authenticated USA D3D entrypoints (DrawVertices, DrawIndexedVertices, DrawVerticesUP, SetRenderTarget, SetDepthStencilSurface, ClearF, Resolve, Begin/EndTiling, Swap) into the existing `CaptureOriginalSourceCall` / `FinishOriginalPresent` path. A rejected/unknown entrypoint is not silently treated as a successful capture.
- Added `ci/eor_xex_guest_runtime_api_test.cpp` to the `HULK_NATIVE_CORE_ONLY` CTest suite. It checks the stable C ABI layout, register-view mapping and writeback, nested-call token contract, and the exact physical-alias split/address translation against the existing guarded EoR memory range helper.
- The bridge callback does not submit GPU work; the existing EoR native frame executor remains the only Vulkan presenter. This avoids duplicate rendering and PM4 replay.
- **Not yet integrated:** no XEXRecomp HLE wrapper currently calls this callback; no custom 6534 CPU-side D3D state owner has yet replaced the effects of the original XDK setters; queries/fences and nested guest-call use by the EoR PC menu still need their adapters. As of this checkpoint, there is no evidence that an authentic XEX guest Present reaches a Vulkan frame. The new CTest source has been added but has not yet run in Windows CI.


### Corrected XEX-to-EoR context boundary and NativePC folder contract — 2026-12-11

- Commits `36287e6cab8a4709076062fe9ba45e644ff2c641` and `ecc5e05765ac1eca43a13f066efa78e9c30053f4` are on `main`. The first removed `MakeReXContext` from `eor_xex_host_bridge.cpp`; the XEX callback now enters `CaptureOriginalXexSourceCall` with `HulkXexPpcRegistersV1`. The second qualified the view as `guest::XexPpcContextView` in the existing `hulk::eor::xdk` namespace. Generic draw/command capture templates are shared by the old ReX wrappers and the new XEX snapshot route.
- This is an ABI cleanup only. The C ABI still has no caller inside the pinned XEXRecomp USA 6534 HLE, and no evidence shows an authentic XEX Present reaching the EoR frame executor. It does not replace the current ReXGlue CPU/kernel/XAM runtime or the XDK D3D state owner. No Windows compile or runtime test was available for these two commits.
- The package layout contract is the existing NativePC application: `incredible_hulk.exe`, `incredible_hulk.toml` and only explicitly required DLLs in the root; the user's original complete game installation in `game/\`, with the SHA-pinned USA `default.xex` verified after staging. There is no `HulkXexNative.exe`, separate game launcher, ImGui host, or compiler directory in that folder.
- `assets_locator.cpp` already searches `<exe-dir>/game`; this package staging change makes the output match that established discovery rule instead of creating a new runtime path. Private game data remains outside the public source tree. The flat ZIP inventory used by the private EoR-bank appender is a separate intermediate and must not be treated as the final user's portable folder.
- Still open: compile and run the direct callback; call it from the exact USA 6534 HLE wrappers; replace CPU-side device state ownership, query/fence and nested-call handling; link the selected XEX guest CPU/kernel/XAM module into this one NativePC process; remove ReXGlue/Xenos runtime dependencies only after the replacement is complete; validate one authentic gameplay frame, native menus/input, audio, Havok, saves, TU1 fixes and the visual baseline. Do not publish a release until those gates pass.


### Direct XEX capture-mode ownership — 2026-12-11

- Added `native_port/src/eor_xex_runtime_mode.h`: the direct XEX host-service registration owns atomic source-capture and Native EoR replay flags. The existing ReX CVar checks remain only as the compatibility fallback when the direct mode is inactive.
- `HulkNativeBuildXexHostServicesV1` only constructs the ABI table. Direct mode is enabled by the first structurally valid XEX source callback, after runtime installation; `HulkNativeDisableXexHostServicesV1` resets host-side direct mode during shutdown or failed startup.
- The XEX capture path no longer reads ReX CVar state for its primary capture/replay gates or optional source-mesh, pass-ledger and signal-witness diagnostics. The latter remain disabled in direct mode rather than silently depending on old diagnostic state.
- Added `ci/eor_xex_runtime_mode_test.cpp` and registered it in `HULK_NATIVE_CORE_ONLY`; the test was compiled and executed locally with `g++ -std=c++20 -Wall -Wextra -Werror` and passed.
- This is a control-plane decoupling step, not yet the guest-runtime integration: no XEXRecomp HLE currently installs the table or calls the callback, and the old ReX guest execution/hook path remains in the normal NativePC build. Do not remove its runtime dependency or claim a direct-XEX gameplay frame until the source-method hooks, 6534 device-state model, query/fence semantics and sole Present path are connected and validated.


### NativePC Windows Actions target restored — 2026-12-11

- Restored `native_port` as the default manually selectable target in the single `.github/workflows/hulk-free-windows.yml` workflow. The workflow remains manual-only; ordinary source pushes do not launch a long Windows build.
- The `native_port` job calls the established `native_port/BUILD_WINDOWS.ps1 -GameRoot native_port/game -EorNative` entrypoint and verifies the existing `incredible_hulk.exe` output under `native_port/out/HULK_NATIVE_PC_TEST`. It authenticates the USA XEX and private EoR shader banks; the existing build script retains its EoR Vulkan readback gate.
- The isolated `xbox_nativepc` choice remains available for XEXRecomp runtime research, but is no longer the default and is explicitly labelled as not being the established NativePC application. The original-PC ASI target is retained.
- The compiled NativePC folder is uploaded only to the verified private `AD010/hulk-cloud` release. No public Actions artifact or public game release is generated. CI stages only `default.xex` in `game/\`; the complete original USA game-data contents must be supplied in that folder before running the game.
- This restores the familiar compile path, not the final Xbox detachment: `BUILD_WINDOWS.ps1 -EorNative` still builds the transitional ReXGlue/XDK guest runtime alongside EoR Vulkan. It is a real NativePC application build and regression gate, not gameplay certification or the final standalone retail runtime.


## 2026-12-11 — NativePC workflow restoration, CI failure and correction

- `23779f5f455429079e77309880e3675e2a2bd23c` restored `native_port` as the default `workflow_dispatch` target in the existing single workflow. It did not replace the transitional ReXGlue/XDK runtime with XEXRecomp.
- Actions run `48869134736` (source `23779f5`) failed at `Checkout exact public source revision`, before Python tests, toolchain setup, private input download, CMake or C++ compilation. The runner log contains `fatal: invalid refspec '+refs/heads/\\23779f5...`; five expressions in the `native_port` job had a literal backslash before `${{ ... }}`. This is a YAML/Actions interpolation defect, not a compiler, renderer or guest-runtime failure.
- Corrected the five expressions in `.github/workflows/hulk-free-windows.yml` in commit `57beac5834085e4fe4479ec372dc85aa353a41c2`. Added `test_native_port_actions_expressions_are_not_escaped` to `ci/test_hulk_native_port_workflow.py` in commits `acc0fab8c5c8d644b95a2ba2a2e0a1e334f70f5d` and `c2bf63f5a048227e4797fcc940acad1126cabd5d`. The workflow remains `workflow_dispatch` only; no push trigger or second workflow was added.
- Manual Actions run [#48872924906](https://github.com/AD010/Hulk-NativePC-Source/actions/runs/48872924906) was started on source commit `a254686035c621f3343b371892c7d9ed7e645008` after the workflow-expression correction. Its `native_port` job passed checkout, source/entrypoint validation, private EoR-bank authentication and USA XEX SHA verification; the Windows `BUILD_WINDOWS.ps1` step was still in progress when this checkpoint was updated. This run does not include the later EndVertices bridge commits `a77cc7f` and `9814ef1`, so it cannot validate those C++/test changes. Do not claim final success until the job and private package stages complete.
- The earlier direct XEXRecomp run `48820935942` on `be71a0b938f78b3ce3e187ec172e84741d161958` did pass the scanner, PPC recompiler, USA code generation, Windows host, generated game-code DLL and runtime packaging phases. Its independent EoR Vulkan build and authenticated Lavapipe pixel fixtures also passed. The XEX executable did not link the EoR Draw/Present path; this is two separately validated build components, not the unified game or gameplay certification.
- The authoritative migration boundary remains unchanged: keep `native_port/incredible_hulk` and the original EoR Vulkan renderer as the only product; treat `xexrecomp_port/` as source-side integration code (pinned SDK patcher, USA 6534 HLE semantics, codegen and ABI tests), not a second game or a player-facing compiler directory. `native_port/src/xex_guest_runtime_api.h` and `eor_xex_host_bridge.cpp` provide a versioned host contract, but no pinned XEXRecomp USA 6534 HLE wrapper yet installs and calls it. The CPU-side D3D device state owner, query/fence semantics, nested guest-call use, XEX CPU/kernel/XAM module linkage and authentic XEX Present → EoR Vulkan frame remain open.


## 2026-12-11 — historical NativePC release baseline and branch reconciliation

- The last independently confirmed successful established NativePC Windows Release before the workflow simplification is Actions run [#48562308669](https://github.com/AD010/Hulk-NativePC-Source/actions/runs/48562308669), source commit `edd2616bf399140dab0199098393d2f1eafadada`. Its Windows job completed the native core, EoR C++ regressions, private shader/projection-bank validation, independent Vulkan EoR build/readback, package inventory checks and private ZIP upload.
- The private package was `Hulk-NativePC-Vulkan-PresentFix-edd2616bf399.zip`, SHA-256 `45A002FFCA56D7420CFAEB7C28BBD283EF8E766EC0924AE1A2D042C9E6C92192`. This is a historical compile/package baseline only: the optional owner-only cloud visual/gameplay stage was skipped. The run did not certify an authentic full gameplay frame, menu/input, sound, Havok or save behavior.
- Current `main` is 96 commits ahead of that baseline. The current `native_port/BUILD_WINDOWS.ps1` still configures the transition through ReXGlue/XDK (`HULK_WITH_NATIVE_X=ON`, `HULK_EOR_ONLY=ON`, `REXGLUE_USE_VULKAN=ON`) and explicitly stages `rexruntime.dll` and `rexgpu-xenos.dll` unless embedded synchronization is selected. The current job still produces the existing `incredible_hulk.exe`; it has not switched the player-facing product to `HulkXexNative.exe`. The package's `game/` folder in this CI path contains the authenticated `default.xex` only, not the user's complete original game installation.
- Branch reconciliation was read-only. The Xenos cube-gamma correction and its 256-code regression are already identical on current `main`; do not cherry-pick them again. The settings recovery and scroll-projection branches contain older versions of code that is now present in the current Settings retry and startup authorization paths. The watchdog/fence, GPU completion queue and Resolve branches are also older than the current source files; current main contains more evolved implementations, so wholesale or file-level replacement would risk regression.
- `migration/6534-occlusion-record` is the one remaining source candidate with distinct USA 6534 material: command-ring layout, CPU-side type-9 occlusion-record reduction, and original PPC `EndTiling`/`MakeSpace` wrappers plus a CPU-fence watchdog guard. It is 58 commits ahead but 85 behind current `main`, and its current CMake/QA option model predates the main runtime-candidate build. No Actions runs were returned for that branch. Treat it as a porting reference only; rebase its individual semantic changes onto the current pinned SDK patch chain, add the corresponding gates to the current `HULK_XEX_BUILD_RUNTIME`/certification split, then compile/test before accepting. The occlusion record helper alone is CPU reduction, not a complete GPU query/readback implementation.
- The XEX-to-EoR host callback is still only a versioned ABI contract plus host-side source-capture implementation. A source search and direct inspection found no pinned USA 6534 HLE callsite installing `HulkNativeBuildXexHostServicesV1` or invoking `DispatchSourceCall`. Do not enable both the upstream XEXRecomp GPU HLE and EoR capture for the same draw; integration must establish EoR as the sole renderer and supply the missing CPU-side USA D3D state/query/fence owner first.
- Current Actions #48869134736 failed before checkout because the five interpolations were escaped; commits `57beac5`, `acc0fab`, and `c2bf63f` fixed the source and added a regression. The subsequent manual run #48872924906 uses the corrected workflow but is pinned to `a254686`, not the latest `main`. A rerun of #48869134736 would still use its original broken workflow revision.


### XEX EndVertices source-capture route — 2026-12-11

- The C ABI already names USA `D3DDevice_EndVertices` at `0x8288D8F8`, and the native draw-capture model already has `Kind::EndVertices` with special EFont/guest-stack provenance handling. The direct XEX host switch previously omitted this function, so a valid callback for that address was rejected as unhandled.
- Added the exact switch mapping to `CapturePpcDrawWithContext(Kind::EndVertices, ...)` and a regression in `ci/test_hulk_xex_context_bridge.py`. This does not add a new draw kind or alter the ReX capture path.
- **Still not connected to the guest callsite:** `xexrecomp_port/config/game.toml` does not yet name/verify the `EndVertices` function, and the pinned USA 6534 HLE does not yet invoke `DispatchSourceCall` for it. Do not count this callback mapping as dynamic-geometry runtime integration or gameplay acceptance.


### EndVertices host dispatch mapping — 2026-12-11

- Commits `a77cc7febfed5c22dbbf8b975def5086a3284eb8` and `9814ef19be9e0f86d983a83bb14a0caf9e9f4c26` add the missing `HULK_XEX_D3DDEVICE_END_VERTICES` case to `CaptureOriginalXexSourceCall`, dispatching through the existing `Kind::EndVertices` draw capture, plus Python and C++ address regressions.
- The mapping is host-side only. `xexrecomp_port/config/game.toml` and `profile/6534/signatures.toml` still do not name/verify `D3DDevice_EndVertices`, and `patch_sdk_6534.py` contains no `DispatchSourceCall` invocation. No guest HLE currently calls this new case.
- CMake compiles `eor_xex_host_bridge.cpp` into the existing NativePC executable, but it does not load/link an XEX runtime module or call `HulkXexRuntimeInstallHostServicesV1`. The C ABI remains one-way source capture, not a full return-value/output-memory HLE contract. Query/GetData and guest fence semantics need a separate bidirectional ABI and CPU-side device-state owner.
- These commits were source-checked through GitHub file retrieval; no C++/Python test execution or Windows build of them is yet confirmed. The in-progress run #48872924906 predates these commits.

### NativePC private ZIP release pipeline restored — 2026-12-11

- Restored the pre-December-11 two-archive release flow in the existing single `.github/workflows/hulk-free-windows.yml` `native_port` job. First it creates and verifies the flat runtime-only `artifacts/Hulk-NativePC-Vulkan.zip` with `ci/test_verify_hulk_release.py` and `ci/verify_hulk_release.py`; then it creates the SHA-versioned `Hulk-NativePC-Vulkan-PresentFix-<12-char-commit>.zip`.
- Reinstated the historical private input preparation: verify/recover the six pinned USA EoR banks, fetch the immutable owner-only PC UI transport and authenticate `HEORPCU1.bin`. The workflow uses the existing private `AD010/hulk-cloud` release and does not add proprietary inputs to the public repository.
- Extended `ci/stage_hulk_private_eor_pack.py` so the final archive contains the runtime files, all six fingerprint-pinned EoR banks, authenticated PC UI bank, the portable `game/` directory and `build_manifest.json` with exact source commit/tree and SHA-256 for every payload. Final verification checks the complete inventory, paths, manifest, bank fingerprints and pinned USA `game/default.xex` SHA.
- The versioned ZIP is re-verified immediately before upload. Upload is restricted to the verified private `hulk-cloud` release. If an asset with the same versioned name already exists, the job fails rather than overwriting it; no public Actions artifact or public game release is created.
- Added synthetic ZIP tests for the portable game folder, provenance, bank/UI fingerprints, USA XEX identity, and workflow-stage protection. These tests are run in the NativePC preflight before C++ compilation.
- Scope limitation: the current CI input step stages the authenticated USA `default.xex` into `native_port/game`; it does not download the owner's complete installed game-data folder. Therefore the rebuilt private ZIP will contain the `game/` layout and SHA-pinned XEX, but not all original ARC/movie/save data unless those files are already supplied to the build input. This is a compiled development candidate, not a fully populated retail game installation and not gameplay certification.
- Commits: `041b497b8261fdb1532116cd3b6cc5be4102df21` (portable final archive), `13af2b2bcc92065ce624c4881f4bfe370e56481b` (archive tests), `f2e6774af727a4d28f96876484b8d62591a8c993` (workflow restoration), `88f71cb602266de5227fa2427880ff7bff6a5f7c` (workflow regression guard), `a2df684cc2c5` (preflight ZIP tests), `6c90d5a85c5e` (test section boundary), `ce4fb0602d6f` (Windows path safety).
- The new workflow definition has not yet been executed by Actions. Run `48872924906` was dispatched on the earlier `a254686` source revision before this packaging restoration and is not evidence for the restored stages. A new manual `workflow_dispatch` of `main`, selecting `target=native_port`, is required to validate the updated workflow on Windows.

### USA 6534 HLE-to-EoR source dispatch — 2026-12-11

- Added source-anchored DispatchSourceCall routes to the pinned USA 6534 D3DDevice_DrawVertices (0x8288DF30), DrawIndexedVertices (0x8288E318), DrawVerticesUP (0x8288D908), ClearF (0x82888C40) and Resolve (0x828897F8) HLE handlers. These are the calls for which the existing NativePC host has matching EoR source-capture handlers.
- The HLE continues through the original XEX renderer only when host services are not installed or the host explicitly returns UNHANDLED. OK means the EoR source call accepted the command and the XEX GPU operation is skipped. An invalid/exceptional status after dispatch is fail-closed through gpu::NoRenderer(); it is not silently submitted to a second backend.
- The pinned SDK patch remains hash/anchor checked and idempotent. Added test_patch_sdk_6534_eor_dispatch.py and made it a configure-time regression gate.
- Scope is deliberately limited: D3DDevice_Swap is not rerouted yet because FlushVertices/CPU-fence ordering must be separated from its XEX Present side effect; EndVertices still has no verified USA 6534 signature in game.toml/signatures.toml; BeginTiling/EndTiling, render-target setters and query/GetData still need their CPU-state and completion adapters. The host-service install call and XEX runtime linkage into incredible_hulk.exe are still absent. This change therefore connects real HLE callsites to the existing callback, but does not yet provide a bootable integrated runtime or a proven EoR Present frame.
- Source and test changes are committed on the existing main; no second executable, workflow, or project directory was added. No Windows build or game QA is claimed by this source-only commit.


### HLE wrapper ABI correction — 2026-12-11

- The upstream HLE_FUNC macro passes PPCContext and Args to its static handler, not the PPC_FUNC wrapper's base parameter. The source bridge now obtains the guest base through mem::Base(), as required by the HLE ABI.
- Fixed the EoR-dispatch patcher's normalization entry: an accidental recursive call was removed from unpatch_eor_dispatch and placed in patch(source), so a previously patched SDK is normalized before the exact pinned-source hash check.
- Corrected newline escaping in the generated HLE source strings. Added a regression assertion for the guest-base accessor. This is a source correction; tests and Windows compilation have not yet been executed in this session.


### USA 6534 HLE validation ordering — 2026-12-11

- Moved each EoR dispatch immediately before the XEX GPU side effect, after the pinned HLE's existing index allocation/range checks, UP vertex range checks, ClearF rectangle read and Resolve argument preparation. Invalid guest ranges therefore retain their prior rejection path instead of being forwarded to the host callback first.
- Added cache normalization for the previous entry-injected bridge form so an already configured SDK tree can be safely re-patched into the post-validation form.
- Added test assertions for this ordering. These tests are registered but remain unexecuted until the NativePC/XEX CMake configure is run.


### Pinned SDK patch idempotency gate — 2026-12-11

- The HLE-dispatch regression now receives the fetched USA SDK path from CMake, reads the actual runtime/xdk/d3d9.cpp after patch_sdk_6534.py, and requires the complete patch function to reproduce the file byte-for-byte. It also verifies that every admitted handler is present exactly once.
- This is a configure-time safety gate on the real pinned source, in addition to the isolated synthetic anchor/status/range-order tests. It has been wired into CMake but has not been run on a Windows runner in this session.


### Windows Actions run closure — 2026-12-11

- Manual run [#48872924906](https://github.com/AD010/Hulk-NativePC-Source/actions/runs/48872924906), pinned to the older source SHA `a254686035c621f3343b371892c7d9ed7e645008`, has now completed with conclusion `cancelled`. Its NativePC job passed checkout, toolchain verification, source/entrypoint validation, private EoR-bank authentication and USA XEX SHA validation; the Windows application build step itself was cancelled. Packaging and private delivery were skipped and no artifacts were produced.
- This run provides no build evidence for commits after `a254686`, including the USA 6534 HLE-to-EoR source-dispatch changes. The current manual-only workflow has not been run against the current `main` head `627977d3d6e27062bff594ba6105f2f2b53718bf`. Do not infer a successful Windows build from the completed preflight steps.

 
### EndVertices PPC call-site capture — source-corrected, 2026-12-11

- The exact USA mapped image `mapped.bin` was re-hashed as SHA-256 `aeb9ff9e6a16f5867b69c0cb626aa8e56d9bd96f820ddd34ab5b25f6faadde29`. Its `.pdata` has no entry for `D3DDevice_EndVertices` at `0x8288D8F8`. That address is a three-instruction guest helper (`lwz r11,0x3484(r3); stw r11,0x30(r3); blr`), not a PDATA function; it must not be added to `game.toml [symbols]` or `signatures.toml`.
- Two original PPC functions call this helper: `0x82676340` inside PDATA function `0x82676328` (16 instructions), and `0x82676514` inside PDATA function `0x82676508` (9 instructions). The first instruction after each call is `0x82676344` / `0x82676518`. CodeGen executes a default (before-instruction) hook at that next instruction only after the guest helper has returned. This preserves the original helper's end-pointer write before capture.
- Added two `[[hook]]` call-site records in `xexrecomp_port/config/game.toml`, both calling `HulkCaptureEndVertices`. The exact register set is `r1, r3-r10, r27, r28, r31, lr`, which the existing `CapturePpcDrawWithContext(Kind::EndVertices)` path reads. The recompiler's hook emitter spills/reloads those registers around the callback; no PPC register local is guessed or reconstructed.
- Added the hook host function in the existing `src/game/tu1_hooks.cpp`. It dispatches the already existing `HULK_XEX_D3DDEVICE_END_VERTICES` bridge ID. When capture is disabled it returns and leaves the guest path untouched; any error after activation is fail-closed. The existing NativePC host switch already maps that ID to `Kind::EndVertices`.
- Added `test_hulk_endvertices_capture_hooks.py` to the XEX CMake configure checks. It asserts the two exact callsites, register spill list, no fake PDATA symbol, and linkage to the existing capture path. The mapped image and original helper disassembly were verified locally; this new codegen hook has not yet been run through Windows Clang/codegen or in gameplay.

### Offline toolchain, real binary analysis and EndVertices callsite correction — 2026-12-11

- Restored the user's offline environment at `/mnt/data/Hulk-Offline-Toolchain`. Original handoff archive SHA-256: `b8d0aaef9a1ebba28db42671282bc3573357640a7a9a571939818c6896b5d24c`. The 16 installation archives were recovered separately to `/mnt/data/toolchain-inputs`; every archive passed the handoff SHA256SUMS. See [HULK_OFFLINE_TOOLCHAIN_HANDOFF_2026-12-11.md](HULK_OFFLINE_TOOLCHAIN_HANDOFF_2026-12-11.md) for exact versions, restore commands, local artifact paths and remaining limitations.
- Verified the original PC EXE, pinned USA XEX and extracted mapped PPC image by SHA-256; no game binary or private asset was committed. Targeted Ghidra decompilation was performed against the actual PC and USA XEX images, with the PPC analysis using `PowerPC:BE:64:64-32addr`. Two unresolved P-code warnings in Resolve/BeginTiling remain explicitly documented.
- Reproduced all 20 existing USA 6534 PDATA function signatures (start, length and relocation-masked FNV-1a) against the exact mapped image: 20/20.
- Corrected the EndVertices integration: `0x8288D8F8` is a three-instruction helper with no .pdata entry, not a normal exported HLE function. The exact two BL sites are `0x82676340` and `0x82676514`; the safe capture hook positions are the following instructions `0x82676344` and `0x82676518`. The two codegen hooks and host callback are now committed with the precise register spill list. Do not add a fictitious EndVertices row to `[symbols]` or `signatures.toml`.
- Added `xexrecomp_port/tools/verify_endvertices_call_sites.py`, an offline verifier for the pinned mapped image which checks its SHA, PE layout, .pdata ownership, three helper instructions and exactly two callsites. It completed with `PASS` on the local private mapped image.
- The EndVertices hook regression executed locally against a reconstructed fixture and passed 4/4 assertions. It has also been registered in the XEX CMake configure path; the complete CMake/Windows codegen build has not been run. The current Windows Actions run remains cancelled on the older revision; no Windows build claim is made here.


### Final handoff state after verifier correction — 2026-12-11

- Current main is `32bdc1a5315f56ab2809a682e4440ba73d986d05`. The `verify_endvertices_call_sites.py` escape-sequence correction is included in this SHA. Its local working-copy implementation has already returned PASS on the pinned mapped image; CMake/Windows builds remain outstanding.
- The durable offline-toolchain and binary-analysis handoff is `native_port/docs/HULK_OFFLINE_TOOLCHAIN_HANDOFF_2026-12-11.md`. It records the 16 verified installers, tool versions, exact original binary hashes, Ghidra output locations and the remaining compiler/runtime limits. Do not re-extract or re-run the earlier research from scratch.


### USA 6534 render-target setter observation hooks — 2026-12-11

- D3DDevice_SetRenderTarget (0x8287F2C0, PDATA length 0xD9) and D3DDevice_SetDepthStencilSurface (0x8287F628, PDATA length 0xB6) are already present in the USA game.toml and signatures.toml; both signatures were included in the prior 20/20 mapped-image verification.
- NativePC already records and replays these commands through CapturePpcCommandWithContext, CommandKind::SetRenderTarget / SetDepthStencilSurface, CanReplayOriginalXdkCommand and ReplayOriginalXdkCommand. The source timeline and Diligent backend validate their guest device, slot and surface identities.
- Added post-execution wrappers to the existing pinned USA 6534 SDK patcher. Each wrapper snapshots entry PPCContext, calls the exact GUEST_ORIG implementation unchanged, then dispatches the saved register tuple to the existing EoR source-capture bridge. No CPU-side setter body, guest device state or original return register is replaced.
- The wrapper is built only when the corresponding generated SUB_ symbol exists. It treats CAPTURE_DISABLED as the legacy pass-through state and fails closed on an unexpected active-bridge error. The EoR command is therefore chronological before the next guest instruction while the original setter executes fully.
- Extended the existing patcher regression to verify original-body-before-dispatch ordering for both setters. This source patch is committed but has not yet been run through a complete Windows XEX runtime/codegen build or gameplay.


### Parallel main-branch reconciliation — 2026-12-11

- Before the render-target setter commit, main had advanced from the prior handoff SHA 23cf024 to f8f82bd through two commits by AD010. Those commits modified only the private release workflow and its regression tests plus the pinned XEX digest test; they did not touch the USA 6534 patcher, its HLE regression, or the integration checkpoint.
- The setter hook was committed directly on top of f8f82bd, preserving those newer release-delivery changes. No unrelated workflow or QA changes were reverted.
- Tightened the setter regression so it rejects writing the returned guest r3 back from the saved snapshot, and the pinned-SDK test now requires the new wrappers exactly once and the original anchor absent. Current validation remains source-level until the Windows XEX runtime build runs.


### EndVertices pending-buffer ownership and direct Swap route — 2026-12-11

- A source audit of the pinned SDK showed the remaining duplicate-render path: `BeginVertices` / `BeginIndexedVertices` allocate `g_pending[device]`; the later `FlushVertices` copies that data and calls `RunRecorded(Backend(), p.draw,...)`, sending it to the XEX backend. Capturing `EndVertices` alone did not remove that pending copy.
- The existing EndVertices callback now calls `HulkXexConsumePendingVerticesV1(device, captured_by_eor=1)` only after the EoR callback has returned OK. The pinned SDK helper erases the pending allocation and updates `g_pending_count`; it returns OK only when the guest EndVertices helper advanced the ring pointer and the draw was not part of a command-buffer recording. An unfinished or command-buffer pending draw is erased and rejected, never forwarded to the XEX backend.
- The direct Swap route is changed from the XEX host HLE Present to a wrapper around the exact recompiled USA `GUEST_ORIG(D3DDevice_Swap)`. It preserves the guest flip/interrupt/fence/device-state path and app focus/splash/pacing hooks. Before requesting the EoR Swap/Present event it requires that no uncaptured XEX pending dynamic draw remains. Direct mode never calls `Backend()->Present`; the legacy path retains that call only when host services have not been installed.
- Source-level regression assertions verify capture-before-pending-consume, original guest Swap-before-EoR Present, and absence of XEX Present in the direct branch. These additions are integrated into the existing pinned SDK patch/test pipeline; a Windows codegen/runtime build and an authentic game frame are still required before the route is called runtime-verified.


### Pinned SDK source-anchor regression correction — 2026-12-11

- Corrected the configure-time assertions for marker strings that are intentionally retained inside their replacement blocks. The setter, pending-buffer and namespace-export anchors each remain once inside the new patched text; only the original Swap HLE block is completely replaced and therefore must be absent.
- This keeps the patcher's normalization path testable: the complete replacement is converted back to its original anchor before the pinned source hash check, then applied once.


### Main-branch continuation checkpoint — 2026-12-12

This section supersedes the older 2026-12-11 handoff state above. It is an additive continuation record; do not re-run extraction, binary hashing, PDATA signature work, EndVertices call-site analysis or the prior GPU investigations unless a new failure requires it.

- Pre-checkpoint main HEAD: `aaa137de92303fbc9daf693f937738e2c4323410`. The source changes below are already on `main`; this checkpoint update itself advances the branch by one documentation commit.
- Two Windows Actions failures on 2026-12-12 must be kept separate:
  - NativePC EoR build #48962046033, source head `2a6a00a626b120828c7f1bddea9da65b122e493e`, failed while compiling `native_port/src/eor_diligent_backend_timeline.cpp`. A malformed diagnostic lambda closed `if(diagnostic_command)` before its `snprintf`, leaving an unmatched `else` and causing cascading parser/undeclared-identifier diagnostics. This was fixed on main by `eac6444da9bbe05816936c3a203c070031e7f455` ("Fix malformed diagnostic branch in original timeline validator"). The current file compiles structurally at source level, with the format call inside the matching branch. No Windows rerun on the fixed source has yet been recorded.
  - Isolated XEXRecomp candidate #48962063168, same source head, failed in `xexrecomp_port/tools/test_shader_sdk.py` while compiling `methods.inc`. The shader fixture extracted patched `D3DDevice_DrawVerticesUP`, including the live EoR dispatch wrapper, then compiled it using a mock `HLE_FUNC` signature that has neither `PPCContext` nor the bridge ABI (`DispatchSourceCall`, `mem::Base`, `HULK_XEX_BRIDGE_*`, `gpu::NoRenderer`). This was a test-fixture/ABI-boundary mismatch, not evidence that the production dispatcher symbols are missing from the runtime. Fixed on main by `aaa137de92303fbc9daf693f937738e2c4323410`: the shader-only fixture now calls `unpatch_eor_dispatch()` before extracting the base shader/UP HLE bodies. The real EoR dispatch wrapper remains in the patched SDK and is separately source-checked by `test_patch_sdk_6534_eor_dispatch.py`. This correction has not yet been run in Windows Actions.
- The earlier XEX configure failure from #48958730751 (`eor_runtime_pixel_image.h` unmatched parenthesis) is already corrected by `1caac4f64642b73e29209f25deadc777407c284d`; do not reapply that fix.
- The older #48556855670 Vulkan readback failure was a marker-parser false negative: Diligent prints dimension-qualified relayout markers for `16x16`, `17x16`, `16x17`, `17x19`, and `15x13`. Regression coverage was added to `ci/test_hulk_rectlist_gpu_preflight.py` in `5272af394399ac8149f306a63620f1730562cd0f`, with fixture escape corrections in `92cac5d9805c9bab887e16caf7e61d677f9e2400` and `3974be9b061ceee41b1174765dc518dbbc04070c`. The test is wired into the existing NativePC Windows workflow; its execution on the new head remains pending.
- The Windows workflow `.github/workflows/hulk-free-windows.yml` is `workflow_dispatch` only. Its `native_port` choice builds the production EoR application; `xbox_nativepc` builds an isolated XEXRecomp research candidate. A push does not automatically run these Windows jobs. Do not describe the above main-branch corrections as Windows-verified until a new run completes against the current HEAD.

#### Renderer and guest runtime boundary — current verified status

- The production `native_port` app uses Diligent/Vulkan host images and GPU fences, and its EoR path is the intended sole presenter. However, `EorNativeFrameExecutor` still receives `const xdk::Frame&`; XDK command chronology, SetRenderTarget, Clear, Resolve and Present semantics have not yet been replaced by a neutral native frame-graph input contract. Native Vulkan images are not physical Xenos EDRAM, but source attachment ownership/resolve planning still models XDK semantics.
- `eor_native_guest_signal_service.h` contains guest completion-word, conditional write, WAIT_REG_MEM wait/poll and interrupt-delivery primitives. It is not yet installed or used by the active `eor_xdk_hook_bridge.cpp`. Host Vulkan fences are not substitutes for guest writeback, XDK fence retirement, guest CPU wait or IRQ delivery.
- `native_port/CMakeLists.txt` still calls `rexglue_setup_target(incredible_hulk GPU_PLUGINS xenos)` in the normal production configuration. The embedded guest-sync configuration still invokes ReXGlue and links `rexgpu-xenos`. `HULK_NATIVE_EOR_VULKAN_ONLY` is a renderer/test-only build path and is not a complete retail game runtime. The current release package contract still includes ReX runtime/Xenos binaries and `game/default.xex`; there is no standalone product release yet.
- `xexrecomp_port` remains a separate research/runtime-candidate tree. The HLE patcher has source-level routes for Draw, Clear, Resolve, render-target observation and the original guest Swap, but the generated direct XEX guest runtime is not yet statically installed into the production `incredible_hulk.exe` host. The C ABI bridge exists; the complete XEX runtime -> installed host-services -> native renderer connection does not.
- Native save-path/format/transaction code, XAudio2/FM0D audio integration, and Havok loading/scheduling code exist in source. Their full retail gameplay paths have not all been verified end-to-end (real save/reload, full in-game audio event coverage, Havok object/solver/collision behavior and timing). Do not mark them finished merely because their modules compile.

#### Required completion order — preserve one production path

1. Run the existing `native_port` Windows workflow against the current main HEAD and resolve only failures reproduced by that run. Separately run `xbox_nativepc` after the shader fixture correction; do not merge its generated runtime by copying isolated test outputs.
2. Integrate the pinned USA 6534 generated guest runtime into the existing NativePC host as one statically linked runtime. Use the existing PPC context adapter/C ABI; do not reinterpret-cast the XEX PPC context as a ReX context and do not add a parallel launcher or second product executable.
3. Install host services before guest entry and connect actual guest HLE callsites. Cover the full imports/kernel/XAM/memory/device lifecycle before declaring the ReX guest runtime removable.
4. Replace ReX-owned guest signal delivery with one native sync service. Preserve exact guest completion-word writeback, endian handling, conditional write, WAIT_REG_MEM ordering, fence retirement and interrupt mask delivery. Retain source-authenticated packet/guest-address validation and native-GPU completion ordering. Do not delete IRQ/WAIT handlers before this path is active.
5. Introduce a neutral native frame-graph contract between guest HLE and the Vulkan executor. Translate XDK target/clear/resolve/tiling/present commands into this contract at the HLE boundary; keep logical EDRAM ownership, aliasing, surface epochs and resolve proofs as guest compatibility data, not as a physical host EDRAM allocation.
6. Only after runtime and command/synchronization parity tests pass, remove `GPU_PLUGINS xenos`, embedded `rexgpu-xenos`, ReXGlue and runtime DLL dependencies from the production target. Add release-contents/import/dependency audits proving that the retail archive contains one `incredible_hulk.exe`, PC resources/saves and no XEX/ReX/Xenos loader/runtime payload.
7. Gate completion on authentic in-game tests: boot/title/menu, representative world frames and post-processing, save/reload, audio playback/streaming, Havok physics/collision at variable frame rate, Alt+Tab/window recreation, and long-run stability. Only then mark the port standalone/retail-ready.

No PM4/XDK guest semantics, EDRAM compatibility state, guest IRQ or CPU wait path may be removed as a cosmetic cleanup. Keep this checkpoint current whenever a Windows run adds new compiler or runtime evidence.


### NativePC Windows preflight compile fixes — 2026-12-12

- Run #48967776941 (SHA 4320d2de78635a74b63e6dececd41770ad98b9e4) failed in mandatory source/preflight before game compilation. Clang's GCC-compatible cpuid.h defined function-like __cpuid; Windows UCRT intrin.h later declared __cpuid(int[4], int), and the leaked macro expanded the declaration into an invalid five-argument invocation. The unused __cpuid macro is now undefined immediately after including cpuid.h; __get_cpuid_max and __cpuid_count remain available.
- The same translation unit failed because CaptureRuntimePixelImage evaluated !read for every template argument. Capturing lambdas have no bool conversion. The template now checks owner separately and tests null only for callable types with an explicit bool conversion; null function pointers remain rejected.
- Added Windows intrin.h include-order / macro-leak assertions and a null function-pointer regression beside the existing lambda tests. Added a workflow regression ensuring the compile test remains in mandatory preflight.
- The code change is committed below; no post-fix Windows Actions run exists yet, so it is not called a green build.
- Previous full NativePC run #48962046033 reached eor_diligent_backend_timeline.cpp and reported 19 redacted compile errors plus one source-unavailable diagnostic. Its private diagnostic ZIP exists in hulk-cloud (Hulk-NativePC-Diagnostics-2a6a00a626b1-48962046033.zip, SHA-256 bb46a05cc9473aff322eca2deafea70e34ff3c88aad6e0cd92fbed2352ddd82c), but the available connector exposes only metadata, not ZIP bytes. No speculative source edit has been applied for those 19 errors.


### Generic texture-reader warning refinement — 2026-12-12

- The reader validation introduced for the Windows lambda error is restricted to raw pointers via std::is_pointer_v. This still rejects null function pointers while never attempting bool conversion on either capturing or noncapturing lambdas (which can otherwise trigger -Waddress under GCC -Werror).
- A standalone Clang and GCC C++23 smoke test compiled and ran with -Wall -Wextra -Werror using a capturing lambda, a noncapturing lambda, a null function pointer and __cpuid_count after undefining the conflicting __cpuid macro. The exact Windows clang-cl integration test remains the CI gate.


### Cross-run build failure classification — 2026-12-12

- Run #48958730751 (source SHA 53c4e5ac1a63dd22db42be3237b114153f63eeaa) failed with three redacted diagnostics attributed to eor_runtime_pixel_image.h and one source-unavailable diagnostic. This is the same runtime-texture header area corrected in this change set; no second independent cause is visible in the public job log.
- Run #48967776941 is the later reproduction with compiler locations. Its two independent causes are the leaked CPUID macro and the invalid bool-check of a capturing lambda. Both have source fixes and dedicated compile-time/regression coverage.
- The XEX shader fixture failure in #48962063168 is already fixed on current main: test_shader_sdk.py normalizes the SDK's injected HLE dispatcher wrapper via unpatch_eor_dispatch before compiling isolated methods.inc fixtures. The wrapper is separately covered by its dedicated dispatch regression.
- The old XEX SHA verifier failure in #48880160489 / #48884123715 is already fixed on current main: test_verify_xex_sha256.py now verifies every configured runtime pin equals the authenticated USA SHA, rather than requiring exactly one occurrence. Current workflow contains six identical runtime pins.
- A previous NativePC compile of eor_diligent_backend_timeline.cpp in #48962046033 remains a separate unresolved source-build failure: public logs expose a count of 19 compiler errors but redact the actual diagnostics. Do not conflate that with the two now-corrected preflight errors. The associated private ZIP's bytes are not downloadable through the available connector in this session.


### Guest bridge lifecycle and sync regression update — 2026-12-12

- Main HEAD before this update: `2925403491ed97feeeac2b59a8489c49e282a8aa`. This entry is appended to the existing integration checkpoint; it does not replace or duplicate prior XEX extraction, PPC decompilation, PDATA signature or shader/material analyses.
- XEX host-service callback lifetime is hardened in `271b22b874530e475a65f649f2285aca6e2cbe83`: installation, replacement and disable now share one mutex/CV-protected callback+host_user pair and an active-call lease. Disable/replacement close admission and wait for all active callbacks to leave before the old host pointer can be retired. `xexrecomp_port/tests/eor_guest_bridge_state_test.cpp` now covers invalid ABI, concurrent disable, concurrent replacement and callback completion. The test is linked to `Threads::Threads` in the existing XEX candidate CMake.
- Direct EoR source-capture mode no longer remains globally enabled after an unhandled/failed call. `0301e81d1e22283d430c245259f738749d9a0a7f` adds transactional rollback; `cda756b5acd7ec4cb8e5df66345c3445e8da7356` applies it at the C ABI callback. A further race was found: concurrent capture calls could restore each other's global mode. `3037ddb30158ac188af7ccfe8b33d23904756a8a` serializes temporary mode changes and explicit SetMode with a recursive mutex; `f05f9c4dcc9f42dcdc82cb805f46495d710ccf7b` adds a two-thread rejection/success regression; `2925403491ed97feeeac2b59a8489c49e282a8aa` links the native CTest to Threads. The relevant concurrency harness compiled and ran locally with both Clang 17 and GCC under C++20, `-Wall -Wextra -Werror -pthread`. This is a source/unit validation, not a Windows Actions result.
- `ci/eor_native_guest_signal_service_test.cpp` covers helper semantics for endian writeback, register RMW order, register/memory transfer, all compare modes, WAIT polling and coherency barriers, conditional write, event/completion order, interrupt masks, packet bounds and related import decoders. It is registered in `native_port/CMakeLists.txt` and in the existing Windows source preflight. Commits: `6f0a1b60daed25b0fbe45ff0cec917e05c87c18b`, `112c5f821048ea1b5bb5ed7ce7a0323ae04862a0`, `d712f75f20fa8f78b9ea405dbd1418fe070ece33`, `1567c51f0e80395766991acbdbea3229d9d79176`. These tests validate pure helper semantics only; no production HLE callsite installs the service yet.
- The most recent public Windows run remains #48967776941 on older SHA `4320d2de78635a74b63e6dececd41770ad98b9e4`. It failed in preflight at `eor_runtime_pixel_image.h` before game build: CPUID macro collision and nullable-reader check on a capturing lambda. The corrections already present on current main are `541af603f0c6fde9eca565ab44ae1124cb41aeca` (undefine the GCC-compatible `__cpuid` macro before Windows intrinsic declarations; preserve `__get_cpuid_max`/`__cpuid_count`) and `88d1186d6339e773a50aafc941efd0e620820e97` (only compare against null for raw function-pointer reader types). The full test retains a capturing reader and null-function-pointer rejection. These fixes have not yet been run on Windows Actions at the current HEAD.
- The malformed diagnostic branch in `eor_diligent_backend_timeline.cpp` was corrected earlier by `eac6444da9bbe05816936c3a203c070031e7f455`. #489677 did not reach application compilation, so neither this fix nor the current shader fixture fix is yet independently Windows-verified. Do not say the NativePC release is green.
 
#### Exact production boundary — do not overstate the sync migration

- `HulkXexHostServicesV1` currently exposes a single source-call callback. `HulkNativeBuildXexHostServicesV1` creates this table, and the SDK has `HulkXexRuntimeInstallHostServicesV1`, but there is still no call in the generated game bootstrap that installs the table before the first guest instruction in the actual production NativePC host. The XEX candidate remains a separate executable/code-DLL research target; it has not been statically inserted into `incredible_hulk.exe`.
- `eor_native_guest_signal_service.h` is a typed, provider-free helper layer; its new tests do not turn it into a PM4/guest-ring service. No installed production route yet owns EVENT_WRITE/INTERRUPT/WAIT_REG_MEM writeback and CPU wakeups for the XEX guest runtime.
- The existing NativeX hook generator contains optional source-verified hooks for USA fence issue/pending/recovery. They are admitted only with unique generated PPC bodies and recovery coverage; these are not yet translated into the XEXRecomp runtime hook table. `TryNativeEorFenceIssue` remains opt-in experimental legacy-packet construction. `EorNativeFrameExecutor::CompletedSourceWriteback` returns authenticated metadata only; the active observer logs completion and does not write guest RAM.
- `NativeSegmentSyncGeneration::TryDeliverPhysicalWriteback` is a usable lower-level one-shot delivery primitive, but has no production caller. It must not be enabled until the XEX guest physical-memory writable lease excludes the original writer, the exact `82885958` issue and recovery paths are migrated, and a real flushed Vulkan completion is linked to the exact guest ticket. Host fence completion alone must never fabricate a guest interrupt.
- The executor still receives `const xdk::Frame&`; neutral frame-graph input, static guest-runtime install/bootstrap, ReX-free Win32 app lifecycle, and one-exe release are still open. `GPU_PLUGINS xenos`, ReXGlue and the release's ReX/Xenos binary/XEX inventory have deliberately not been removed. Save, audio and Havok source modules remain subject to full gameplay verification.

Next action after this checkpoint: rerun the existing `native_port` and `xbox_nativepc` Windows workflow choices against the latest main revision through the repository's manual Actions workflow. Do not treat pushes or local unit tests as substitutes for those builds, and do not remove the original guest fence/IRQ path before the host-service and physical-writeback callsites pass on the authenticated USA title.


### Static USA PPC guest target — 2026-12-12 (single-EXE candidate; not NativePort integration)

- This append records the work through main HEAD `bd09b0253eb1f0ac72bd6b48c4d69edfefbb537d`. It does not replace earlier XEX extraction/decompilation, shader/material inventories, renderer analysis or the production-boundary notes above.
- The XEXRecomp path previously linked `HulkXexNative.exe` plus a separately generated `HulkXexNative.dll`; `PrepareGameCode` built or loaded that sidecar on first start. The pinned upstream source was verified at `TGP482/Xbox360XEXRecomp@f1893f38e089cff4c3e60e44d6e0c8a8f0a0066e`.
- The existing `xexrecomp_port/tools/patch_sdk_static_dispatch.py` now patches the pinned SDK's `runtime/cpu/dispatch.h`, `runtime/cpu/dispatch.cpp`, `runtime/cpu/ppc_ops.h`, `runtime/app/game_code.cpp` and `cmake/XexRecomp.cmake`. For `HULK_XEX_STATIC_BUILTIN`, the DLL loader is compiled out, `dispatch::LoadBuiltin()` binds the linked `PPCFuncMappings/PPCImports/PPCBodies/PPCExactCallees/PPCSymbols/PPCCodeBase/PPCCodeEnd/PPCEntryPoint` plus optional `PPCLayout`, and `PrepareGameCode` verifies the supplied XEX SHA-1 against the generated image identity before accepting that guest image.
- The pinned `add_xex_image` rule now compiles the generated PPC translation units into the host EXE using the upstream freestanding PPC flags and the portable `x86-64-v2` baseline. The separate `*_code` DLL target, generated `code.lib`, host import-library exports, `delayimp`, and DLL delay-load option are removed from this target. The one-executable static path is explicitly selected by `HULK_XEX_STATIC_BUILTIN`; the non-static source branch remains available for upstream tooling and is not used by this target.
- Startup ordering was source-checked against the pinned SDK: `wWinMain` calls `PrepareGameCode` before `kernel::Boot`; `PrepareGameCode` binds the static tables; inside `Boot`, the runtime loads/copies the XEX image and calls `InitKernelData` before `dispatch::Init`. This is the expected ordering for table binding; it does not prove that all guest imports or title behavior are valid.
- The existing `xbox_nativepc` manual workflow now builds only `HulkXexNative` for this path and rejects the former sidecar DLL/import library and ReX/Xenos runtime DLLs. The package allowlist now contains the EXE and required runtime dependencies only; it refuses packaging if any forbidden sidecars are present. It no longer packages clang, lld, xex_recomp, compiler headers, generated source, user XEX, or game archives. The README explicitly describes this as a candidate and records the remaining parity limitations.
- Source-level validation performed in this session: exact anchor counts and replacement outcomes were checked against the pinned upstream files; the resulting CMake/source transformation was checked for static dispatcher, XEX fingerprint gate, generated PPC sources in the EXE, freestanding flags, and absence of the sidecar DLL target, import library and delay-load path. The runtime-package allowlist logic/test was exercised locally and passed. This is not a Windows compile/link test.
- There are currently no GitHub Actions runs returned for this exact HEAD under either `push` or `workflow_dispatch`. No Windows CMake/Ninja/Clang build, PE dependency audit, application start, or gameplay test has yet verified these changes. The available GitHub tool connection in this session exposes run/job inspection and rerun operations, but no manual workflow-dispatch action; do not imply the run was started.
- This is only the `xexrecomp_port` single-executable candidate. It has NOT been integrated into `native_port` / `incredible_hulk.exe`, and it does NOT call or contain the production EoR Vulkan renderer as a verified gameplay path. The main `native_port` still uses ReX/ReXGlue and Xenos integration. Do not remove or rename the main target or claim a retail-ready standalone NativePC on the strength of this candidate.
- Unchanged blockers: production startup installation of `HulkXexHostServicesV1`; production guest WAIT/IRQ/physical-RAM writeback; writable guest-memory lease plus source issue/recovery hooks and real flushed Vulkan fence delivery; neutral frame-graph input replacing `const xdk::Frame&`; removal/replacement of the ReX host lifecycle; original PC menu/input; actual save, audio and Havok gameplay paths; full in-game collision, rendering, frame pacing, resolution/DPI/Alt-Tab verification. The lower-level guest signal tests and segment-writeback helper tests do not certify those production routes.
- Next exact work item: run the existing `native_port` and `xbox_nativepc` Windows workflows against this main SHA once manual dispatch is available; fix compile/link failures from the actual logs; then close the integration boundary between the static PPC host and the original EoR frame/sync runtime. Do not redo XEX extraction or the prior inventories, and do not enable guest writeback/IRQ without the original writer exclusion, exact issue/recovery path and confirmed GPU fence.


### Static-target build guard follow-up — 2026-12-12

- Follow-up main HEAD: `b3b5ca81a61fce0ba718d7900e733fdb276c471e`. This supersedes the previous static-candidate section's HEAD for the current source state; all earlier source-analysis history remains intact.
- Corrected a workflow command typo before a Windows run: the static host build now calls `build_phase.py --phase host`, which is one of the parser's declared phase values. It no longer requests the unsupported `static-host` phase.
- Added a pre-package PE dependency audit to the `xbox_nativepc` path using the existing `ci/audit_hulk_runtime_imports.py` with `--strict`. The step also checks the actual import report for `HulkXexNative.dll`, `HulkXexNative_code.dll`, `rexruntime.dll`, `rexgpu-xenos.dll` and Xenia executable imports. This checks the linked binaries, not just the file inventory.
- Expanded `test_package_runtime.py` so each former guest DLL, code DLL, import library, ReX runtime DLL and Xenos plugin DLL is individually rejected by the packaging function.
- Exact current-HEAD GitHub Actions lookup returned no `push` or `workflow_dispatch` run. The workflow changes, PE import audit and static PPC link still have no Windows compile result. Do not treat the source patch simulation or package logic tests as a successful compile, PE audit or game launch.
- The action after this note remains a real Windows run of the existing `xbox_nativepc` candidate plus `native_port`; fix only diagnostics surfaced by those runs. After the candidate compiles, its first runtime validation must confirm image binding, import binding and safe early boot before attempting EoR Vulkan/synchronization integration.


### Packaged PE audit correction — 2026-12-12

- Current main HEAD at this checkpoint update: `2098e98bf0b604495469749eda6b1afc4e5c9d77`.
- The initial import-audit placement was corrected: auditing the whole CMake build root would also inspect recompiler/scanner tools that are not shipped. The final workflow runs `xexrecomp_port/tools/audit_static_runtime_package.py` only after the allowlisted runtime ZIP has been created. It extracts the exact EXE/DLL package members to a temporary directory, reuses `ci/audit_hulk_runtime_imports.py`, and rejects unresolved non-system imports plus explicit ReX/Xenos/Xenia/guest-sidecar imports. This does not assert that guest synchronization is integrated.
- Added `test_audit_static_runtime_package.py` to preflight. Its report-validation tests accept bundled dependencies and the Vulkan driver loader, reject unresolved imports, and reject the forbidden module families. The Windows Imaging Component import `windowscodecs.dll` is now classified as a Windows OS component in the shared PE auditor, with a regression assertion; this is used by the XEXRecomp host's Windows Imaging Component linkage.
- The workflow's host phase uses the declared `build_phase.py --phase host` value. The package tests independently reject `HulkXexNative.dll`, `HulkXexNative_code.dll`, `HulkXexNative.lib`, `rexruntime.dll` and `rexgpu-xenos.dll`.
- No Actions run is associated with this exact HEAD under either `push` or `workflow_dispatch`. Therefore none of the new Windows compile, link, packaging, or import-audit steps has actually run yet. The only confirmed tests are source-level anchor/transformation checks and local synthetic logic validation; no playable build exists from this work.
- Continue from this HEAD. Keep the candidate clearly isolated from the unfinished `native_port` EoR runtime. Never make the package pass by weakening the PE import audit or by adding old ReX/Xenos runtime DLLs.


### Static USA guest integrity and patcher idempotency follow-up — 2026-12-12

- Current main HEAD before this checkpoint append: `3a89c13b83ece265ff54cbe8c7a6349d498c2fb4`.
- The static dispatcher now binds both the guest code range (`PPCCodeBase/PPCCodeEnd`) and the complete loaded XEX image range (`PPCImageBase/PPCImageEnd`), in addition to `PPCEntryPoint`. The development DLL loader reads and validates the same image exports. The static path rejects misaligned/empty code ranges, code outside the image, and an entry outside the code range.
- `runtime/kernel/boot.cpp` now compares the parsed user-supplied XEX image base and exact memory extent against the image compiled into the EXE **before** `memcpy`, kernel import setup, or guest thread startup. It also rejects empty/overflowed image extents. This closes the prior gap where a same-entrypoint image with a different loaded extent could have been admitted.
- Static `runtime/app/game_code.cpp` now compiles out the DLL-only `hook_exports.h` linker export directives. The actual TU1 and EndVertices hook implementations remain compiled into the same executable and are still referenced by generated PPC declarations.
- The patcher fails closed on partially applied dispatcher, boot, game-code, or CMake states. It validates the pinned upstream anchors and now has a second configure-time regression invocation against the actual SDK checkout after applying the patch. That test snapshots the six modified SDK files, reapplies the patch, and verifies byte-for-byte idempotency plus the required static image and no-DLL conditions. The ordinary workflow preflight still runs the fixture-only regression first.
- The synthetic patch test was corrected to use real dictionary path keys, to include the upstream `hook_exports.h` anchor, and to verify the static DLL export guard. The patcher's newline matcher and dispatcher-accessor insertion were also corrected after source inspection. These are source fixes; the Python unit suite has not been executed in this session.
- Manual source validation against the pinned upstream revision `TGP482/Xbox360XEXRecomp@f1893f38e089cff4c3e60e44d6e0c8a8f0a0066e` found each expected anchor exactly once across `dispatch.cpp`, `dispatch.h`, `ppc_ops.h`, `game_code.cpp`, `boot.cpp` and `XexRecomp.cmake`. A transformation simulation confirmed the intended postconditions: static PPC sources in the EXE; image-range binding before boot; no game-code DLL target, `code.lib`, `delayimp`, or delay-load path; and DLL export directives excluded from the static path. This is not a real CMake configure, Windows compile/link, PE audit, or game launch.
- Latest SHA `3a89c13b...` has no `workflow_dispatch` run returned by the GitHub Actions connection. The workflow intentionally remains manual-only while the direct XEX guest runtime is not integrated into the EoR NativePC application. Do not make automatic push builds or claim a Windows green build based on these source checks.
- The decisive integration blocker is unchanged and source-confirmed: the XEX runtime has `HulkXexRuntimeInstallHostServicesV1` and its safe callback-lease implementation, and its D3D HLE wrappers call the host only when the service is enabled. No startup code in the static XEX executable yet constructs/installs the host-services table. The only current host callback implementation is in the ReX-dependent NativePort EoR bridge. Its `CaptureOriginalXexSourceCall` path captures source Draw/command/Present evidence; it is not itself a completed Vulkan replay and is not linked into the static XEX host.
- The large existing `native_port/src/eor_xdk_hook_bridge.cpp` is not a drop-in portable module: it still includes ReX CVar/logging/runtime/memory APIs, ReX PPC context and hook declarations, original PC menu/VM integration and settings adapters. Do not link it into the static target by adding arbitrary ReX DLLs, reinterpreting PPCContext layouts, or installing a no-op callback. The actual work needed is a reviewed no-ReX host adapter and a source-verified capture/replay path using the XEX guest-call token, then the real EoR Vulkan owner and genuine fence/guest-sync delivery.
- Remaining production blockers: install and lifetime-manage HostServices before the first guest instruction; adapt the native Win32 window/message loop to the existing `NativeEorStartupServices`; decouple the EoR capture/replay core from ReX and legacy PPCContext dependencies; submit a complete authentic EoR frame to `EorNativeFrameExecutor`; replace `const xdk::Frame&` with a neutral source contract; and migrate real guest WAIT/IRQ/physical writeback with exact USA issue/recovery paths and a writable-memory exclusion lease. Original PC menu/input, saves, audio, Havok, collisions, fullscreen/DPI/Alt-Tab and sustained gameplay remain runtime acceptance gates.
- Continue from this exact HEAD without repeating the USA XEX extraction, original shader/effect inventory, or prior source tables. The next code task is the no-ReX host/capture adapter boundary, not another static-link patch and not an unverified callback install.


### Windows Actions failure root cause and source fix — 2026-12-12

- Windows run `48979432159` (run #452, head `9ef4fcd1d198a7cbc3c758ffccedd6d084fb91e4`) failed in the pre-build `Validate NativePC source and build entrypoint` step, before private inputs, main CMake configure/build, link, package, or release steps. Run `48974969017` (#451) failed at the same step and the same source location.
- The compiler diagnostics are deterministic source errors in `native_port/src/eor_runtime_pixel_image.h:388-389`: the function template declares `template<class ReadPhysical>` but the nullable-reader branch incorrectly used `std::is_pointer_v<Read>`. `Read` is not declared. This makes the `if constexpr` condition ill-formed; the compiler then also reports an invalid lambda-vs-`nullptr` comparison at the following line.
- Fixed on main in commit `d51ad25df2a8737821303a458c8a7b2a80d50a2a`: the compile-time trait now checks `std::is_pointer_v<ReadPhysical>`. This keeps the null check limited to actual function-pointer callbacks; capturing lambdas remain valid callable objects. Existing `ci/eor_runtime_pixel_image_test.cpp` already exercises both sides: a capturing lambda for physical reads and a typed null function pointer returning `InvalidInput`.
- Important attribution: this is the exact cause of both most recent NativePC job failures; it is not evidence of a Vulkan driver, machine memory, or GPU problem. Since the failing step precedes the application build, those runs tell us nothing about whether the full app compiles or links.
- Validation boundary: the source patch is committed, but no fresh Windows run exists for `d51ad25d...` yet. Do not call the build green until the same Windows preflight is re-run on that SHA. The GitHub connection available here can inspect and rerun existing Actions jobs but cannot create a new `workflow_dispatch` run; retrying #452 would rebuild its old immutable SHA and cannot validate this fix.


### Actions failure analysis and preflight fixes — 2026-12-12

- Latest source HEAD before this note: `71d4de4bf9e7a297941108f52c3438bde5f924aa`.
- Recent failed runs were NOT all the same build problem:
  - NativePC #452 (`48979432159`, SHA `9ef4fcd1...`) and #451 (`48974969017`, SHA `db48208a...`) stopped in the preflight compile, at `eor_runtime_pixel_image.h`: `Read` was an undeclared template parameter and the resulting branch attempted a lambda/null comparison. Fixed by `d51ad25d...`: trait checks `ReadPhysical`. These runs never reached NativePC CMake/build/link.
  - NativePC #450 (`48967776941`, SHA `4320d2de...`) failed in the same early preflight on a leaked `__cpuid` macro from Clang's `cpuid.h` and an invalid `!read` on a capturing lambda. The CPUID macro undef and callback-type handling landed afterward; #451/#452 exposed the next typo in that same callback branch.
  - NativePC #447 (`48958730751`, SHA `53c4e5ac...`) was an earlier parse failure in `eor_runtime_pixel_image.h:86` (three expected-close-paren diagnostics). This was a distinct syntax regression, fixed later; it was not a machine or GPU failure.
  - NativePC #448 (`48962046033`, SHA `2a6a00a...`) reached the application compile and failed with a malformed `if/else` diagnostic lambda in `eor_diligent_backend_timeline.cpp`. Commit `eac6444d...` fixed the misplaced brace. The 19 public error count was a parser cascade from this single syntax defect.
  - XEXRecomp #449 (`48962063168`, SHA `2a6a00a...`) failed during CMake configure in `test_shader_sdk.py`: the SDK fixture compiler received the live HLE `DispatchSourceCall(ctx, mem::Base())` bridge guard, although the fixture intentionally lacks the installed runtime/guest types. Fixed on main by changing `unpatch_eor_dispatch()` to remove only the exact known guard from each of the five original HLE functions instead of requiring a byte-identical whole HLE body; added a regression where unrelated body code changes but the guard is still removed. The configure gate now runs `test_patch_sdk_6534_eor_dispatch.py` once immediately after the SDK patcher and before `test_shader_sdk.py`. Commits: `e0c50319...`, `4138f420...`, `7099b619...`, `47c1b3b6...`, `6253c4ef...`, `71d4de4b...`.
  - XEXRecomp #446 (`48884123715`, SHA `6a4c3b0...`) failed a unit-test assertion that expected exactly one USA XEX digest in the workflow, while the same digest was correctly pinned in two runtime jobs. This was a test assumption, not a bad XEX hash. Commit `5dface67...` changed the assertion to require every occurrence to equal the one authenticated digest; #449 subsequently passed that preflight step.
  - NativePC #445 (`48880160489`, SHA `6a4c3b0...`) passed compilation and packaging but failed delivery: GitHub's `uploads.github.com` returned HTTP 500 when uploading the ZIP to the private release. That is a release-service transport failure, not a compiler/linker failure. NativePC #444 (`48875854912`, SHA `e5c18791...`) completed successfully before these later source changes.
- Source checks performed for the current #449 fix: the unpatch helper was simulated against five synthetic HLE functions containing their exact guards plus unrelated body edits; all five guards were removed while the independent edits remained. The new test is committed and the CMake order/count is checked. This does NOT replace running the full Python test suite against the actual Windows-fetched SDK or a new Windows workflow.
- Latest known Actions list has no run for `71d4de4b...`; the newest recorded Windows runs are still #452/#451 against older SHAs. The current callback fix and HLE-unpatch fix are committed but **not yet Windows-verified**. Do not rerun #452 as proof: its immutable SHA predates both corrections. The GitHub connection available to this session has no workflow-dispatch creation capability.
- Root-cause summary: there were multiple genuine source regressions in the preflight and renderer diagnostics, one SDK-fixture normalization bug, one over-strict digest test, and one HTTP 500 upload failure. They are independent. Do not describe them as one hardware/driver issue or treat the old #444 success as proof that newer revisions compile.


### Windows Actions #453/#454 — native prefix FIFO test stack overflow and correction — 2026-12-12

- Runs `48982379411` (#453) and `48983478781` (#454) both built immutable source SHA `4b8c240a5fd1f81103847e49fc3d6c09ebb0b292` and failed in workflow step `Validate NativePC source and build entrypoint`, after the PWL/FP16 and BC3 runtime texture regression executables had passed. The exact failing command was execution of `ci/eor_native_prefix_queue_test.cpp` after Clang compilation had succeeded; PowerShell reported `Native source-prefix/checkpoint FIFO regression failed`. No CMake application configure, NativePC link, Vulkan build, package, or retail test was reached.
- Root cause: `TestCapturedPrefixWorstCase()` instantiated two large queues as automatic locals:
  - `NativePrefixQueue<...,2048,65536,8192>` for the 1,536-entry worst-case FIFO;
  - `NativePrefixQueue<...,128,65536,8192>` for the old-capacity overflow fixture.
  Each entry contains checkpoint metadata and a 15-element checkpoint-tail array. Together, these stack-resident queue arrays exceed the default Windows test-thread stack reserve. The executable therefore terminates while entering/running the worst-case fixture; this is not a GPU driver error or NativePC renderer compile error.
- Correction is already present on current `main`:
  - `6c5f1c50c9232c7f7fef61a3d5663f6088f7a9fa`: move both large test-only queues to `std::make_unique` heap storage; keep FIFO capacity and test assertions unchanged.
  - `00802d3abb703ec740b609f1c62c2817687f0f39`: fix all member accesses to use the owning `unique_ptr` after that relocation.
- Re-read current `ci/eor_native_prefix_queue_test.cpp` at blob `b9a59b577bdef1b2e1413e4a4c4dfb704eb5e424`: both large queues are heap-allocated and every access in the worst-case fixture uses `->`. The 4-slot/32-slot property-test queues remain small automatic locals. Current main HEAD is `00802d3abb703ec740b609f1c62c2817687f0f39`.
- Verification boundary: no workflow run is recorded for HEAD `00802d3...` yet. #453/#454 cannot validate it because they checked out `4b8c240a...` before the two fixes. Thus the stack-allocation defect is corrected in source, but the Windows regression rerun is still unverified. Do not claim the full NativePC build is green based on this.

### Windows Actions #489 — NativePC build/package passed; sccache restore argument order fixed — 2026-12-13

- Run `49157516083` (#489) completed with conclusion `success` on exact `main` SHA `9286b46b6a83ba7726a8b7aff42583d7a3225b9f`. All Windows toolchain, source preflight, authenticated USA XEX/private bank inputs, NativePC application build and Vulkan pixel-readback gate, runtime ZIP verification, versioned private game ZIP inventory, and private release delivery steps completed successfully.
- The private versioned package is `Hulk-NativePC-Vulkan-PresentFix-9286b46b6a83.zip`, SHA-256 `f4cb8804447f0f606645d19dd66356aa10a5cabf66e59089f48e1c44a1e6e8f4`. The release upload was downloaded again by the workflow and its bytes matched the locally verified ZIP. The package contains the application root, `game/` tree, six authenticated USA EoR banks, original PC UI bank, and a verified file-hash manifest.
- This is a successful build and private package, **not yet the final standalone retail port**. The verified runtime inventory still includes `rexruntime.dll` and `rexgpu-xenos.dll`, and the packaged `game/` tree is built from the authenticated USA `default.xex` input. No claim is made that the complete XEX guest runtime, Xbox-specific execution or system services have already been removed.
- The log exposed a real cache transport bug masked by `continue-on-error: true`: `private_compiler_cache.py restore` takes destination directory first and archive second, but the workflow passed the ZIP first. Python therefore treated the existing ZIP file as the destination and rejected it with `ValueError: restore requires a new directory`. The codegen cache did restore its seven authenticated generated files; the sccache object cache did **not** restore, and cache persistence skipped because its environment state was never initialized. The successful application build must not be attributed to a restored sccache cache.
- This checkpoint update changes only the workflow argument order and adds a regression asserting the exact invocation and rejecting the inverted order. The remaining XEX/ReX execution migration, live gameplay/render correctness, and sustained performance are still open acceptance gates.
