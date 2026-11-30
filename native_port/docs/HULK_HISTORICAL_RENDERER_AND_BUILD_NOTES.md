# Historical renderer and build notes — 8–13 November 2026

Historical record, not current implementation instructions. The earlier D3D11-first proposal is superseded by the current independent EoR Vulkan contract in [CLAUDE.md](../../CLAUDE.md) and the [current reference](NATIVE_PORT_REFERENCE_2026-11-25.md). NativeX D127/D135/D140 notes describe transitional compatibility only. Preserve the concrete failure evidence, tests, and negative results; do not repeat these migrations solely because they are documented. No source code or build steps change in this consolidation.

The seven original files are retained in Git history at c8c918fa901b2606755723b40ef8f2611b0a739f. Their text is preserved below with headings nested for navigation.

---

## Build failure diagnosis — 8 November 2026

Original file: [`HULK_WINDOWS_RUN_42484697484_COMPILE_FAILURE.md`](https://github.com/AD010/Hulk-NativePC-Source/blob/c8c918fa901b2606755723b40ef8f2611b0a739f/native_port/docs/HULK_WINDOWS_RUN_42484697484_COMPILE_FAILURE.md).

Private file: Hulk-PrivateRunner-Diagnostics.zip (received from user).
Source: hulk-compiler-private.log from GitHub Actions run #42484697484,
commit e04cb056bd01. Last 1159-object C++ link pass stopped at
[1148/1159] compiling native_port/src/launcher/game_window.cpp.

Exact clang++ diagnostic at source line 62:
- LoadCursorW(nullptr, IDC_ARROW): `no matching function`.
- IDC_ARROW in non-UNICODE Windows SDK build is LPSTR char*,
  but explicit LoadCursorW expects LPCWSTR const wchar_t*.
- Other identical native code uses LoadCursorA(nullptr, IDC_ARROW);
  change this call to LoadCursorA, preserving the project's ANSI
  cursor convention, with no effect on guest Vulkan drawing.

No other C++ fatal error appears in this private compile log. The
CMake probe lines (pthreads, iconv etc) and NGX warnings are NOT this
failure; the single fatal C++ error was LoadCursorW mismatch. 1153 of
1159 tasks progressed before Ninja stopped; compiler diagnostics
explicitly identify this as the blocking issue.

ci/test_hulk_win32_cursor_compile.py now enforces source invariants
and, on real Windows runner, invokes clang++ -fsyntax-only over the
WinAPI LoadCursorA fixture *before* costly SDK and guest C++ compilation.
The full build must still succeed to confirm this repair.
No copyrighted XEX/XEXP, native scene textures or shaders uploaded.


---

## Hulk NativePC graphics architecture decision — 2026-11-09

Original file: [`HULK_D3D11_PRIMARY_RENDERER_DECISION_2026-11-09.md`](https://github.com/AD010/Hulk-NativePC-Source/blob/c8c918fa901b2606755723b40ef8f2611b0a739f/native_port/docs/HULK_D3D11_PRIMARY_RENDERER_DECISION_2026-11-09.md).

### Decision

Target a **native Direct3D 11 renderer at D3D feature level 11_0** as the preferred future graphics backend for The Incredible Hulk (2008) Xbox 360 recompilation. Preserve the existing Vulkan/NativeXRenderer code and all user-provided XEX/assets while the replacement is implemented and validated. The long-term deliverable is an ordinary x64 Windows game, not an exposed ReXGlue/Xenia user interface.

This is a direction/architecture decision, **not an implemented D3D11 backend** or proof of a working scene.

### Scope and boundaries

- Target D3D11 hardware with **feature level 11_0**; no engineering requirement to support the GeForce 9800 GT or DX10 FL10_0.
- Do not impose AVX/AVX2 unnecessarily on the x64 guest runtime. Audit generated PPC code, ReXGlue, codecs and dependencies separately; SSE2 as a *proposed* baseline, subject to test.
- Do not switch to Direct3D 12 or write a Direct3D 9 backend as part of this migration.
- D3D11 is a Windows graphics API, not a guarantee of frame fidelity, universal GPU compatibility, low system requirements, or improved performance. Vulkan is also native: the goal is a more complete high-level rendering path.
- One existing public source-only `main`; one existing workflow. Do not create extra CI workflows, branches, private game payloads in public Git or new automation.
- The private `hulk-cloud` game input and source-only releases remain separated.
- The current deployment has one `incredible_hulk.toml` with CVar dependencies. A future **single user-facing Hulk.ini** may replace it only with an explicit boot-time migration/validation and read-write bridge; never rename TOML and assume the runtime understands INI.
- D3D11 code should be written for Hulk (Edge of Reality), not copy GPL-3.0-licensed implementation of The Darkness into this MIT repository without appropriate relicensing/compliance.

### Relevant engineering models

**The Darkness Recomp (Xbox 360)** uses game engine geometry, authored shaders and finalized engine state with a D3D11 backend rather than reinterpreting GPU command packets; its current D3D11 device creation requests `D3D_FEATURE_LEVEL_11_0`. Its MSAA modes allocate genuine multisample color/depth surfaces and explicitly resolve; these are architectural examples, not drop-in code.

**Splinter Cell: Double Agent XBE Recomp (original Xbox)** translates its game's D3D8 calls into a backend interface, currently implemented as D3D12. The separation of render calls from backend implementation is a reusable *design*, but its D3D8/XBE engine details and code are not Hulk/Xbox 360 compatible.

Source references: `portingpete/The-Darkness-Recomp/RENDERING.md`; `renderer/d3d11/world_renderer.cpp`; `renderer/d3d11/display_context_d3d11.cpp`; `TGP482/SCDA-XBERecomp/src/gpu/backend.h`; `src/xdk/d3d8.cpp`.

### Proposed phased implementation

1. **Establish known input and evidence:** preserve current USA XEX pin, XDK 2.0.6534 profile, asset validation, TU1 audit, current Vulkan captures and known GREEN/quarter-frame references. Repair current CI regressions first; build success is not visual validation.
2. **Native scene extraction:** identify genuine Edge of Reality draw/material/geometry/texture and submission structures and verify them with read-only hooks. Capture vertex/index buffers, transforms, texture bindings, render passes and final composite *before* lower-level PM4 packaging where possible; do not invent missing engine structs.
3. **Host-API-independent render commands:** define versioned typed data for RenderTarget/Depth, Clear, Draw, Copy/Resolve, Present, texture upload, pipeline state and synchronization, with surface identities stable across guest 640x360/4x MSAA and 1280x720/1x views.
4. **Minimal Direct3D11 backend:** create D3D11 FL11_0 device/swapchain and a verified scene target, vertex/index upload, shader pipeline, color/depth ownership, visibility, 4x native MSAA with correct Resolve, and final composed 16:10 screen placement (2560x1600 -> 2560x1440 centered with correct HUD). Start with real controlled passes instead of a giant renderer rewrite.
5. **Validate frame by frame:** compare target size and ownership, draw count and geometry, texture contents, depth/stencil and pixel history with native Vulkan evidence and console/Xenia references. A green 3/4 image, offscreen scene, quarter-sized image, incorrect alpha, missing geometry or missing shader must fail acceptance.
6. **Introduce optional D3D11 selection** only after D3D11 reaches reproducible playable 3D scenes. Vulkan remains a comparison/fallback during development; never switch the distributed default prematurely.
7. **Deliver official-style UX:** original game's own Settings/Video/Controls/Audio/Language/Exit paths, true Win32 mouse/keyboard and icon prompts; one user-facing `Hulk.ini` saved safely, valid value ranges and restart/apply semantics. Diagnostic console is not the end-user menu.

### Acceptance gates

- Windows x64, FL11_0-compliant hardware, no mandatory AVX/AVX2 after validated toolchain and dependencies.
- Full native 3D game scene with correct geometry/materials/lighting/water, RT/depth aliasing and scene composite, no green/black frames or quarter-frame.
- Independent graphical resolution and anti-alias controls (Off/2x/4x where supported), functional Resolve, no destructive guest-register tricks.
- Correct mouse camera, controller-free KB/M, 16:10/high-DPI and robust alt-tab/restart.
- Real native game menus and persistence. Title Update behavior and Russian text handled as separately verified tasks.

Do **not** assume a backend switch by itself fixes missing PM4 draw bindings or pixel coverage; the prerequisite is reliable source data and render-pass reconstruction.


---

## Hulk GPU log153: failure localization and D3D11 bridge gate

Original file: [`HULK_GPU_LOG153_D3D11_BRIDGE_2026-11-09.md`](https://github.com/AD010/Hulk-NativePC-Source/blob/c8c918fa901b2606755723b40ef8f2611b0a739f/native_port/docs/HULK_GPU_LOG153_D3D11_BRIDGE_2026-11-09.md).

Source evidence: user screenshots of the main menu and playable city plus `incredible_hulk_153.log` on 2026-11-09. These show **Vulkan present functioning** (2560×1440 composited into a 2560×1600 swap chain with 80px vertical borders), while render pass content and textures remain invalid.

Evidence (approximately 77 seconds of runtime):
- `[HULK/PM4-GUARD] skipped 210000 unbound indirect draws` at the last logged threshold.
- `[HULK/PM4-SURFACE] skipped ambiguous ... total=100000` and fallback `recovered ... total=100000`. Fallback means *best-effort reuse* of a late XDK object; it does not demonstrate packet-time GPU identity.
- 4× guest 640×360 color/depth views share host 2560×1440 target with a 1280×720 guest view, but `[HULK/SCENE-RESOLVE]` additionally documents intermediate 1280×720 host targets. Correct final Present sizing does not validate intermediate scene passes.
- Repeated invalid 1D texture dimensions above 4 million, unsupported primitive types 0/48/49, and zero-index DMA reads establish invalid or unsupported GPU state while replaying the scene.
- The renderer's frame 1800 log says about 1552 draw calls, ~1502 submitted, 49 without targets, 28 resolves. Many submitted Draw do not establish correct pixels.
- The new screenshot shows geometry drawn across more than a single left quarter, yet large green cut-outs remain; stretching Present or widening output scissor cannot restore missing passes.
- `[HULK/PM4-REGISTER-ONLY]` does not occur in this log; it appears to be from the #27 known-good release, **not** proof that #31's PM4-first patch executed.
- A failed UKENGLISH/INDEX.IND file lookup is a **separate** localization/resource issue; SDL joystick-disabled warning is unrelated to GPU pixels.

### Engineering decision

Do not describe the rendering as fixed until full frame GPU verification. Do not add more guessed RT/Resolve/scissor compensation from screenshot coordinates. The current NativeXRenderer/PM4 route remains the *reference implementation* only.

For D3D11 (FL11_0) modeled on the architecture of The Darkness, find authenticated Edge of Reality functions **above** PM4 and XDK Draw/Resolve/Present. The source-only `ci/hulk_engine_render_callgraph.py` runs against the validated USA XEX's ReXGlue-generated PPC comments and exports a graph of direct call ancestors to the **PRIVATE** build area. This is a discovery tool only: it cannot infer virtual calls, material layouts, guest ABI, or draw ordering by itself. Candidate functions must then be verified with read-only runtime tracing, vertex/index buffer + material extraction, and RenderDoc Pixel History.

Do not transplant The Darkness's GPL rendering/runtime wholesale into Hulk's MIT repository or pretend that changing the DirectX API solves missing guest render passes.


---

## NativeXRenderer D127–D135 migration gate — November 9, 2026

Original file: [`NATIVEX_D127_D135_MIGRATION_2026-11-09.md`](https://github.com/AD010/Hulk-NativePC-Source/blob/c8c918fa901b2606755723b40ef8f2611b0a739f/native_port/docs/NATIVEX_D127_D135_MIGRATION_2026-11-09.md).

This is **not yet an upgrade of the shipped Hulk renderer**. The current, user-tested production Hulk NativeXRenderer revision is `bf965e952c98e050753e91d08f32685a9f754b12`; upstream now has `919371b5bdae0c9c4c7120ca321f5a4d72b7e78e` (17 commits ahead). The user requests combining upstream progress with every existing Hulk patch rather than indefinitely staying pinned.

### Evidence from the upstream diff

- D127: explicit small screen-fraction 1× targets, box-filter scale-down. This touches `src/renderer.cpp`, `src/targets.*`, `src/blit.*`. **HIGH CONFLICT** with Hulk's custom aliasing of 640×360 4× and 1280×720 1× views, custom resolve path and physical target storage.
- D128: shader-system constants hold render scale, including pixel position of offscreen targets. Changes `src/draw.cpp`, `src/shaders.*`, `src/spirv_patch.*` and pipeline translation. Potentially useful for visual correctness but requires old patches' order and shader compilation verification.
- D129–D133: pipeline lists, resource signatures, graphics pipeline libraries, pipeline storage format and fast startup. These are performance features, **not proof** of fixing persistent black/green polygons. Hulk explicitly disables persistent pipeline storage after NVIDIA driver crash and should not turn it on without testing.
- D134: viewport max dynamically constrained by GPU's Vulkan limit. The user's NVIDIA max 32768 generally did not hit the AMD 16384 issue, so not a likely primary flicker fix.
- D135: GPU command queue scheduling/waits. Could reduce CPU scheduling overhead; cannot fix invalid PM4 attachments or unsupported primitive semantics by itself.
- Upstream bumped NativeXRenderer public API version from 0.6 to 0.7: build/link integration must be retested after source patches pass.

### Actual migration mechanism

The 22 source-only `ci/patch_native_x_hulk_*.py` scripts now honor an explicit `HULK_NATIVEX_SOURCE_SHA` when launched by the integration verifier; by default they still enforce the original pinned SHA. The verifier can run `--candidate`, checking out the REAL candidate commit, then applying **all 43 production ordered tests + patches** to it, stopping at the first concrete failing file/anchor. It never substitutes an old SHA with newer files, publishes no game bytes, and leaves the shipping Windows build pinned until all source and compiled integration gates pass.

The existing Windows GitHub Actions workflow probes the candidate as a separately labeled **non-blocking source-only step**, then builds Hulk using the original known revision. A successful source-only result is necessary but insufficient: new upstream CMake changes, DiligentCore patches, public API version, shader signature and real game rendering must still be tested.

### Switch criteria

1. `python ci/test_native_x_patch_chain.py --candidate` completes all 43 steps; fix each failed local anchor with a tested old/new revision-aware transform.
2. Adapt the **actual** `native_port/BUILD_WINDOWS.ps1` checkout SHA, NativeX CMake/DiligentCore dependencies and all interface version requirements and pass clean Windows compile and ZIP verifier.
3. Run independent Hulk 3D menu, city and HUD checks on the user's RTX 5070Ti, preserving 16:10 2560×1600 DPI175%, looking for flicker, stale target reuse, polygons, black holes, MSAA alias conflicts, driver crashes, shadow/light correctness and full scene composition. Keep known-good ZIP for rollback.
4. Only then promote candidate as production; do not claim that upstream updates alone cure the recorded scene artifacts.

No new workflows, branches or game payloads are needed.


---

## Production NativeXRenderer upgrade D127–D135 — source gate successful

Original file: [`NATIVEX_D127_D135_PRODUCTION_BUILD_2026-11-09.md`](https://github.com/AD010/Hulk-NativePC-Source/blob/c8c918fa901b2606755723b40ef8f2611b0a739f/native_port/docs/NATIVEX_D127_D135_PRODUCTION_BUILD_2026-11-09.md).

As of the NativeX #35 GitHub Actions job, **all 43** ordered Hulk source patch/test steps ran successfully on the REAL `919371b5bdae0c9c4c7120ca321f5a4d72b7e78e` checkout using `ci/test_native_x_patch_chain.py --candidate`. That establishes source transform compatibility, **not a successful compile or game rendering**.

This commit makes `native_port/BUILD_WINDOWS.ps1` checkout the same new SHA, sets `HULK_NATIVEX_SOURCE_SHA` to the actual checkout SHA for each independently fail-closed Python patch, and turns the new-SHA source preflight into a **blocking** Windows Actions step. The old pinned-SHA source check remains available as a regression test. No second workflow, branch, or redistributable proprietary assets.

For stability triage the new optional Vulkan features start conservative:
- `native_x_renderer_dynamic_rendering = false` retains the prior render-pass approach, avoiding an unvalidated D130 change on this NVIDIA driver.
- `native_x_renderer_pipeline_library = "off"` disables D132 graphics pipeline libraries initially; earlier crash was inside `nvgpucomp64.dll`, so do not add driver compiler variants until engine stability is tested.
- Persistent `native_x_renderer_pipeline_storage = false` remains to avoid historical NVIDIA cached-pipeline exception.
- Shader scale constants (D128), command queue wait fix (D135), upstream target/resolve improvements and the upstream public API 0.7 stay compiled in as available. Hulk's special MSAA sample-grid alias and GPU PM4/surface patches remain enabled.
- `Profile::unscaled_screen_fractions` defaults **false** for this title until its conflict with 640x360/4x and 1280x720/1x shared surface ownership is tested; D127 implementation is present but not blindly applied.

Gate for promotion: this new upstream must now **compile** under the existing Windows runner, pass source-free ZIP verification, and display a correct main menu, 3D geometry, depth, resolve, alpha, flicker-free city; then survive repeated sessions / Alt+Tab without crash. Versioned ZIP goes only to the PRIVATE release and previous successful ZIPs are preserved. If compile fails inspect PRIVATE compiler diagnostics; don't switch XEX region, overwrite private assets, or declare a finished port.

Crash collection patch in main is source only: see `native_port/docs/HULK_WINDOWS_CRASH_REPORT_MINIDUMP_2026-11-09.md`. It produces a small local-only minidump on an unhandled exception, not an automatic crash fix.


---

## Log 190: repeatable native driver compiler crash

Original file: [`HULK_LOG190_COMPILER_CRASH_2026-11-12.md`](https://github.com/AD010/Hulk-NativePC-Source/blob/c8c918fa901b2606755723b40ef8f2611b0a739f/native_port/docs/HULK_LOG190_COMPILER_CRASH_2026-11-12.md).

Status: diagnosis incomplete; no crash fix or image-parity claim.
Source baseline: 6374736 (current main inspected on 2026-11-12).

### Evidence

The supplied log 190 has 3,736 lines. Its associated minidump confirms
exception 0xC0000005 at 0x00007FFC1ACBFA65 on thread 18292, reading 0x10.
The address belongs to nvgpucomp64.dll (module base 0x00007FFC1AB00000).
The earlier crash-report(2).txt associated with log 189 has the same fault
address, read address and executable stack offsets, on a different thread.
This supports a repeated failure path, not a diagnosis of its cause.

The executable's minidump module record contains no CodeView symbol record.
No matching PDB/symbol asset was found in the private release asset inventory.
Do not assign function names to the executable offsets without the matching
binary/debug symbols. The driver name alone does not distinguish malformed
shader input, API misuse, a lifetime bug, or a driver defect.

Log 190 enables D132 graphics pipeline libraries. At frame 1200 it reports
131 linked pipelines and 117 whole-pipeline replacements. NativeX's upstream
Diligent patch 0011 schedules whole-pipeline optimization on a separate worker.
The crashing thread has **zero log entries** in log 190. The existing wrapper
BEGIN/END entries occur on the submission thread and therefore cannot identify
which real driver call crashed. Entries even continue after the exception time
while the crash handler writes the dump. The final submitted pipeline is NOT
proven responsible.

The SPIR-V structural check reports no failures. This checks instruction lengths,
not full SPIR-V semantics or Vulkan pipeline validity. Log 190's only error-level
entry is SDL's disabled joystick subsystem; this is not the observed crash stack.

### Source correction

The existing compiler guard now calls the asynchronous wrapper outcome
RETURN/object_created, not END/ok. It installs an additional patch through the
existing NativeX Diligent patch-series loader. This logs BEGIN and END immediately
around the actual vkCreateGraphicsPipelines call, on its executing worker, with
pipeline name, flags, stage count and the returned VkResult. It covers library
parts, linking and deferred whole-pipeline creation. The existing native logger
adds the thread ID used to correlate the exception report.

No draw, shader, effect or library path is disabled. No exceptions are swallowed,
no fake successful pipeline is returned, and the original Vulkan error handling
remains in place. These changes fix misleading diagnostics; they do not establish
that the graphics or driver crash has been repaired. Driver-internal asynchronous
failures and buffered logs can still limit attribution.

### Verification and remaining gate

Five local regression tests passed, including applying/reversing the generated
patch and preserving the real driver call/error path. The generated patch also
passed git apply --check against the actual pinned Diligent source
074060cfd1db73064d7a18cf40df86af6531520c.

Windows compilation/Actions and GPU execution were not performed. The user's
Actions restriction remains in effect. A shader-specific correction still needs
the actual failing pipeline and valid input/lifetime evidence; guessing that the
last shader in the file caused the failure would repeat the previous error.


---

## Hulk NativePC — NativeXRenderer D140 migration audit

Original file: [`NATIVEX_D140_MIGRATION_2026-11-13.md`](https://github.com/AD010/Hulk-NativePC-Source/blob/c8c918fa901b2606755723b40ef8f2611b0a739f/native_port/docs/NATIVEX_D140_MIGRATION_2026-11-13.md).
Date: 2026-11-13 (UTC). Branch: `ci/native-x-d140-migration`. **Not a release**.

### Verified revisions
- Existing release: Hulk NativePC source built against NativeXRenderer `919371b5bdae0c9c4c7120ca321f5a4d72b7e78e` (D135).
- Latest upstream checked: `fa19ea85fec5c7f7f8a2df82d6c4a86548817b52` (D140, 2026-11-11), six commits ahead.
- Working `main` and its sole manually triggered Windows Release workflow are deliberately unchanged.

### Upstream features being integrated
1. D136: pipelines lists from compressed game shader archives and changed vertex shader exports. Requires an **actual Hulk .arc/index shader reader** before it accelerates Hulk; merely upgrading the library does not populate a list.
2. D137: greater precision in alpha resolve for `2_10_10_10_FLOAT` targets; verify against Hulk's physical surface/Resolve aliases.
3. D138: sample-rate alpha-to-coverage dither for 1x targets, which changes blending semantics; requires visual regression coverage.
4. D139: texture, render target and pipeline memoization, fewer clock reads, and load-address shader memo. This supersedes the Hulk's selected D139 fast path; never install duplicate memo.
5. D140: lean setters, fenceless draw queue and shadow comparisons. High risk for Hulk's PM4 gap state, nested commands, replay/fences, Present and inline copied vertex/index bytes.

### Migration isolation / automated checks
- The candidate runner `python ci/test_native_x_patch_chain.py --d140` fetches and checks the exact D140 commit, runs the complete production-ordered patch list against it, and fails closed on the first mismatched C++ source anchor.
- Hulk source unit tests that import a known D135-only module run with the old revision **in their own subprocess**; the actual candidate transform is separately challenged with D140 C++.
- A candidate-specific adaptation retains upstream D139 lazy clock reads with Hulk's frame-shared 200 ms shader/pipeline wait.
- A candidate-specific D139 adapter recognizes and reuses the upstream-owned shader memo, requiring full byte comparison and reset instead of injecting a second 256-entry cache.
- No new repositories, no new persistent workflows, no private game assets or Release action are used for this audit.

### CI history and current blocker
- Source-only CI #96 (2026-11-13) verified public source and passed the first eight NativeX source transformations through `patch_native_x_hulk_frame_path_probe.py`.
- It stopped before MSAA patching because `test_patch_native_x_hulk_msaa_grid.py` imported a legacy pin-limited module under the D140 SHA. This is test-loader incompatibility, not proof of a MSAA rendering failure.
- Candidate test-runner updated to load old-regression tests under their original pin while checking actual transformations on D140.
- **No full candidate NativeX compile or Hulk gameplay validation yet.**

### Second automated audit

After the first audit exposed a legacy module import-time pin, the
D140 probe now isolates old unit-test imports and subjects each patch's
actual C++ transformation to the latest D140 source separately. Only
a source-only GitHub runner is used; no Xbox game input is fetched.

### Third automated audit: real shared image ownership collision

D140 source-only run #97 passed thirteen early post-patch stages (through
MSAA, reverse alias, depth/stencil). The first genuine source collision is
`ci/patch_native_x_hulk_shared_storage.py`'s old RenderTargets::Get
lookup anchor. Upstream D139 introduced a four-entry recent-target cache.
The candidate adaptation synchronizes `HostTarget::written` on both the
recent-cache and the map-hit paths and remembers a newly shared guest view.
Its D140 string anchor was verified unique against upstream `targets.cpp`;
the new regression checks both alias paths and idempotence.

### Fourth automated audit

Run #98 reached the new D140 shared target regression but its source-only
unit assertion incorrectly prohibited returning a cached target at all.
It now requires the shared-write epoch synchronization to happen BEFORE
returning from the D139 cache, retaining the optimization without stale
Hulk EDRAM alias state. The actual upstream C++ anchor was verified unique.

### Fifth automated audit: minimized pending-frame compatibility

Source-only #99 reached `patch_native_x_hulk_minimized_pending_swap.py`
after passing all earlier PM4 register, shader prescan and Resolve fixes.
NativeX D140 adds the `check_time` argument to PresentPending and calls it
from command processing more often. The candidate now gates only the
three branches that actually call ShowPendingFrame: before the pacing
statistics, not before each queue poll. The original D135 path remains
unchanged and both paths have regression tests.

### Sixth automated audit: source preflight dual-version regression

#100 passed D140's pending swap code path and advanced to the Hulk
frame-shared scene wait test. Its legacy assertion expected a single
D135-style Python import, while the candidate preflight now imports both
D135 and D140 exact wait snippets. Updated the test to verify both
variants, without removing either C++ source marker or timeout assertion.

### Seventh source-only audit: PS provenance and D139 address-cache reset

#101 applied the source patches through scene wait, driver compilation,
incomplete Draw and PS origin. It stopped in the PS recent-load reset anchor:
D139 inserted the original `loaded_at_ = {};` between `programs_ = {};`
and `record_.Clear();`. The migrated patch now accepts that layout and
resets both the upstream shader-address memo and the Hulk pixel-program
provenance counters, without inserting a second address cache.

### Eighth source-only audit: distinct upstream and Hulk shader caches

#102 passed the D140 Present, scene wait and PS recent-load patches.
It exposed a false-positive in the *new* D139 idempotence check:
the substring `loaded_at_ = {};` also appears inside Hulk's
`hulk_loaded_at_ = {};`. The D140 detection now checks the exact
standalone C++ statement, and the regression checks both real variants.
No shader bytes or GPU commands are changed by this correction.

### Ninth source-only audit: D139 PM4 scanner structure

#103 completed the D140-aware XDK pixel-program provenance and confirmed
upstream D139 memoization is not duplicated. It stopped at the read-only
first-failure scanner's old sentinel `bool FetchSlotDirty(`, which upstream
D139 replaced with `BitReverse/DirtySlots`. The candidate instrumentation
now recognizes either exact reviewed top-level function sentinel and
otherwise fails closed; a separate source-only regression covers D140.

### Windows candidate integration — source compilation gate

- NativeX checkout now uses exact D140 `fa19ea85fec5c7f7f8a2df82d6c4a86548817b52` in the **candidate branch** `BUILD_WINDOWS.ps1`, not a spoofed D135 HEAD.
- All 45 Hulk patch scripts and 41 patch unit tests use `ci/native_x_d140_dispatch.py`; every patch still checks its real D140 source anchors and revision, and old test fixtures run in their originally supported environment.
- The public D140 audit uses the **same** patch dispatcher as Windows, with an additional source-only parity test verifying all 86 builder steps and strict revision validation.
- Stable `main`, sole manual Release workflow, and prior ZIP #95 are not replaced. Windows compile, render verification and frame-rate-sensitive physics still require independent gates.

### Windows D140 candidate compilation

Following successful source-only GitHub Actions #105 on the exact D140 patch
dispatcher, the original *single* workflow has been temporarily reused on this
branch for a Windows x64 compilation. The stable `main` workflow and #95 ZIP
remain intact. Candidate build source will check the real upstream SHA and
all 45 patch transformations plus all 41 unit test steps again; only the
private runner can access the verified USA XEX. A successful compile does
not establish corrected 60+ FPS physics or absence of game visual artifacts.

### Mandatory acceptance gates before upgrading main
- Complete sequence of production-ordered Hulk patches applies on latest upstream with every regression test passing.
- NativeX C++ compiles on Windows x64 Release without turning off the source checks.
- Preserves real Present/fence/Alt+Tab, command boundary, guest memory and shader/texture ownership and native 2560x1600 presentation.
- Recheck GPU verifier VS/PS program state, fetch constants, Resolve aliasing and HUD/pause rendering against matching real frames, not aggregate counters alone.
- High-FPS selection must not be represented as physics decoupling, and the EU Title Update water fix must not be represented as compatible with USA XEX.

