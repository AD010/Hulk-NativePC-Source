# Current status — 2026-12-26, post zero-Xbox workflow cutover

This section supersedes older statements below about the active NativePC build path. The older audit entries remain as historical evidence for the former guest-backed candidate.

## Public source and CI

- Public `main` last checked: `51d6550fa3be1e9b0bf1d478133b47da06384327` (2026-12-26 10:50 UTC); zero-XEX cutover merge `a11b43457a9a3ba344ff64192d33e6cdaad71eeb` (PR #11).
- Private reverse-engineering repository `AD010/hulk-cloud` latest observed head: `2d11b8eeac884569d56a4cb99973e9a5f373621a` (2026-12-26 10:49 UTC; CP355).
- Active NativePC workflow no longer downloads, stages, hashes, embeds, recompiles or executes `default.xex`. It does not invoke `ci/build_hulk_nativepc_direct.ps1`, construct an XEXRecomp guest, create a game executable, package a runtime ZIP or publish a NativePC release. The former builder is also permanently fail-closed: `param()` only, unconditional `throw` before any build function, and no `-AllowTransitionalXexGuest` or XEX input parameters.
- Original PC2008 ASI remains in a separate manual-dispatch-only workflow job.
- PR CI run #1227 / Actions run [51935642613](https://github.com/AD010/Hulk-NativePC-Source/actions/runs/51935642613) completed successfully on the merged PR head. It passed the no-XEX policy test; configured the offline HPK exporter graph and the isolated Win32/Vulkan PC-GPU graph; compiled model/texture exporters, HPK/DDS package tests, the Win32 Vulkan host library, NativePC package GPU library and eight native Havok CPU regression executables; then passed CTest.
- The post-merge main-branch run #1228 / [51936100329](https://github.com/AD010/Hulk-NativePC-Source/actions/runs/51936100329) completed successfully on merge commit `a11b43457a9a3ba344ff64192d33e6cdaad71eeb`.
- Windows run #1236 / [51937083867](https://github.com/AD010/Hulk-NativePC-Source/actions/runs/51937083867) completed successfully on code head `51d6550fa3be1e9b0bf1d478133b47da06384327`: zero-XEX policy passed; offline exporters and HPK/DDS package tests configured/built; Win32/Vulkan host and NativePC GPU libraries built; all eight native Havok tests passed, including both exact-bit VMADD cancellation tests.
- Run #1232 / [51936721618](https://github.com/AD010/Hulk-NativePC-Source/actions/runs/51936721618) had 7/8 Havok tests pass; the sole motion-accumulator test failed because the test fixture matrix used the wrong axes. The matrix was corrected before the successful #1236 run. The implementation itself was checked against CP355 binary evidence.
- Follow-up source-comment-only runs #1237 / [51937614110](https://github.com/AD010/Hulk-NativePC-Source/actions/runs/51937614110) and #1238 / [51937652834](https://github.com/AD010/Hulk-NativePC-Source/actions/runs/51937652834) revalidate the corrected source/header comments; #1236 already validated the exact arithmetic implementation.

## What that build proves — and does not prove

CMake mode `HULK_NATIVE_EOR_VULKAN_ONLY=ON` + `HULK_NATIVE_EOR_PC_GPU_ONLY=ON` now builds only:
- `hulk_eor_win32_vulkan_host`: the existing native Win32/Vulkan device, swapchain and presentation library;
- `hulk_eor_native_pc_gpu`: the converted-PC-package resource/GPU upload and residency library;
- eight native Havok heap/backend/packfile/scheduler/provider/thread-memory/motion-accumulator/job-queue regression executables.

The PC-GPU-only branch returns before constructing the original EoR XDK Draw/Present capture and legacy Xenos-renderer source graph. The separate `HULK_NATIVE_RESOURCE_EXPORT_ONLY=ON` build compiles the offline USA-source model/texture exporters and the HPK/DDS package regression targets. Those tools are build-time converters only; they are not linked into or packaged with the PC runtime.

**This is not a playable game build.** The host-only graph creates no `incredible_hulk.exe`, performs no actual source asset extraction/conversion in the current CI job, does not instantiate the PC package loader in a game loop, and does not prove a real Vulkan scene frame. No full gameplay test was run.

## Updated CPU/Havok evidence

Private checkpoints CP348–CP355 supersede the CP334–CP340 and CP353-only snapshots described in older sections:

- CP348 resolves the Havok scheduler callback slots and corrects the tag-5 path: tag 5 decrements the work counter by one and does not consume record offsets +0x24/+0x28. The former CP347 tag-5 field-copy candidate must not be integrated.
- CP349 confirms the two recovered tag-11 builders populate +0x24/+0x26 but do not write +0x28; the latter field's producer/provenance remains unresolved.
- CP350 verifies the inline tag-5 path and the state+0x48 descriptor lineage for tag 6. It also confirms the JobPop split/requeue contract: mutable input/remainder in r5, executable chunk in r6, return 1 requeues the mutated input record.
- CP352 maps the USA 15-way worker selector: 14 direct task-body targets plus a shared fallback/no per-type executor. This is a dispatch map, not 14 completed native jobs.
- CP353 maps the nested motion-record transform helper at `0x8252CD00`, its 10-entry USA motion-type dispatch and six direct callers.
- CP354 byte-verifies those six direct callers and their PData ranges/hashes. Four callers pass `r6=0xD0`; two callers have already advanced the source pointer by `0xD0` and pass `r6=0`. The selector-1 job is only one of six forms. `ExecuteBuildAccumulatorJob` is not a universal adapter for all six; do not add `0xD0` indiscriminately or infer unverified owner-object layouts.
- CP355 pins the USA mapped-image/PData hashes and proves the VMX instruction words/register fields for two fused-rounding sites: `0x8252CEFC` `vmulfp128` followed by `0x8252CF00` `vmaddfp` for swept-center interpolation, and `0x8252CF24` `vmulfp128`, `0x8252CF28`/`0x8252CF2C` `vmaddfp` for angular velocity. Public native code uses one rounded product plus explicit `std::fma` in each sequence, with cancellation-sensitive exact-bit tests. This is static PPC→host arithmetic parity for these two helper paths only, not full Havok numerical or gameplay parity.

The public code contains the generic native job queue and an isolated native BUILD_ACCUMULATORS helper with source-matched USA motion-type values. Neither is integrated into a native hkpWorld, full worker/pool, solver, collision/destruction step or gameplay loop. The queue, heap, TLS/thread-memory and accumulator regressions are bounded components, not evidence of a complete Havok runtime.

## Remaining product blockers

1. Implement a real non-ReX Win64 application entry point and game lifecycle; do not restore the PPC guest to obtain an EXE.
2. Recover and implement the gameplay/engine CPU logic on x64, including all required task bodies and transitive helpers.
3. Replace the XDK Draw/Present capture model with a PC-native scene/frame producer that consumes normalized model, texture, material, animation, world and UI packages through the Vulkan host.
4. Integrate the package loader and actually convert/authenticate the required source assets; a successful exporter build is not a conversion run.
5. Complete Havok world/island/entity/motion/solver/worker/TLS/job lifecycle and destruction/collision integration.
6. Integrate PC input/camera, menu/settings, animation, audio, save/load and display/focus behavior with the native game loop.
7. Produce and audit the real x64 game PE and dependency/module closure; prove no embedded PPC image, XEXRecomp/ReX runtime, XDK/XAM/XboxKrnl, Xenos/PM4/EDRAM renderer, Xbox archive runtime or stray proprietary input.
8. Launch the exact executable with authentic converted assets and verify first scene frame, gameplay, physics, sound, save/reload and sustained stability.

Do not pass `-AllowTransitionalXexGuest`, restore `default.xex` staging, or label the host-validation output a game release. The old `native_port/recompiler/` material remains only as retained reverse-engineering/migration evidence; it is excluded from the active NativePC workflow and must not enter the final product.

---

# Follow-up architecture audit — 2026-12-25

This section adds the deeper host-only and Havok integration findings from the Dec-25 continuation. It supersedes no verified source evidence above; it narrows the remaining native-runtime boundary.

## Existing host-only CMake mode is not a game executable

- `HULK_NATIVE_EOR_VULKAN_ONLY=ON` in `native_port/CMakeLists.txt` configures DiligentCore, builds the Win32 Vulkan host, native resource/GPU libraries and regression executables, then returns before the normal game target. It does not create `incredible_hulk.exe`.
- The normal product entry point remains `native_port/src/main.cpp`, which only expands `REX_DEFINE_APP(incredible_hulk, IncredibleHulkApp::Create)`. `IncredibleHulkApp` still derives from `rex::ReXApp` and includes `PPCImageConfig`. Removing the guest therefore requires a new source-level native application entry point and lifecycle, not just changing CMake flags.
- `StartNativeEorHost` in `eor_win32_startup.cpp` requires `CompiledSourceCall(0x82880778)`, `CompiledSourceCall(0x82888C40)` and `CompiledSourceCall(0x8288E318)` to identify guest Present/Clear/Draw calls before it can establish the existing EoR frame path. This is a guest-driven source-capture/replay architecture, not an independent Win64 game loop.
- The current EoR production resource/GPU source sets still compile `eor_xdk_draw_capture.cpp` and `eor_xenos_texture_mips.cpp`. These are further XDK/Xenos-era renderer dependencies to retire or replace in a genuinely zero-Xbox source graph. No claim is made that simply removing those files would preserve a live scene; the guest Draw producer and full scene/timeline owner must be replaced first.

## Havok reverse-engineering and current native implementation boundary

Private CP334–CP340 were re-read against the same pinned mapped USA image (SHA-256 `aeb9ff9e6a16f5867b69c0cb626aa8e56d9bd96f820ddd34ab5b25f6faadde29`). Do not redo this extraction or reinterpret the older Havok 5.1 mirror over the embedded USA data.

- CP334: separate 15-entry `JobPopFunc` helper table and 13-entry `FinishJobFunc` helper table; these are not the CPU worker task switch.
- CP335: worker loop `0x82530990`, 15 subtype slots, 14 direct CPU task targets; subtype 2 has no direct executor in this switch.
- CP336: worker context uses hkThreadMemory row 10 (256-byte class), with exact setup and observed writes through context +0xC4; public native thread-memory row/TLS helpers do not yet constitute a complete worker loop and context constructor.
- CP337/338: `BUILD_ACCUMULATORS` has an isolated native C++ helper in `eor_havok_motion_accumulator.cpp`, with USA MotionType values 0–9 and sentinel 10 correctly represented. Its test covers current host helper behavior. The isolated helper is not connected to a complete native `hkpWorld`, entity/motion object graph, solver or simulation step; full VMX numeric differential remains open.
- CP339: USA `stepDeltaTime`, begin-step, worker wrapper, queue capacity/add, finish-step and world finalization chain is mapped. No equivalent full Win64 simulation-step orchestration is integrated.
- CP340: 14 task-body extents/hashes and the common 128-byte queue completion/continuation path are verified. Exact task payload layouts and all task-specific callees/side effects are not complete, and none of the 14 worker bodies is integrated as a complete native dispatcher.
- The current `NativeHavokJobQueue` supplies generic rings, worker selectors and callback slots. It is not a completed source-equivalent implementation of the CP334 tables plus CP335 task dispatch and CP340 completion semantics.

Therefore, the exact current state is: some source-verified Havok memory/queue primitives and one isolated accumulator job helper exist; the full USA worker/pool/world/solver step does not. Do not report all 14 jobs as ported, and do not convert any PC2008 graph/resource metric such as 458/818 into NativePC Havok completion.

## Acceptance rule for the next product build

A successful compile of the existing host libraries is not an acceptable next game build. Before a product build can be called zero-Xbox and playable, the source must contain:
1. A non-ReX Win64 application entry point, game loop, lifecycle, input and save/config services.
2. Native scene/world producers and an independent frame/Draw/Present path; no guest PPC callbacks, `CompiledSourceCall`, XDK capture bridge, Xenos/EDRAM/PM4 renderer or Xbox runtime.
3. Runtime-only resource loading from the converted NativePC package family, without required USA IND/ARC/XMA/XDK providers. Offline conversion may consume authenticated original sources, but the installed game's runtime must not.
4. Integrated native animation, collision/destruction, gameplay, camera, UI/menu, audio and the complete Havok world/worker/solver flow.
5. A Windows x64 executable/package that passes the zero-Xbox binary/import/contents gates and is launched through full gameplay acceptance on Windows, including first real frame, physics, sound, save/reload, display/focus and sustained stability.

The Dec-25 CI #1193 result remains a fail-closed block of the transitional XEX builder. Do not pass `-AllowTransitionalXexGuest` or weaken the zero-Xbox gate to obtain a nominally green build. No product build or gameplay pass is claimed by this follow-up audit.
---

# Superseding NativePC audit — 2026-12-25

This section supersedes older build-status statements below wherever the source has advanced. It records the state verified against current `main`; it is a status correction, not a claim that a game build or gameplay test succeeded.

## Revisions and CI

- Public `main` at audit time: `9e3807d694fb843ad02c66150e8823575a79aea2`. The NativePC-relevant callback ABI correction is `69a8ada6e452e77a18e906b52f0a166628badbb8`; later `06f97f5...` and `9e3807d...` commits are separate `pc2008_mod` work and must not be counted as NativePC implementation.
- Private `AD010/hulk-cloud` `main`: `de3a7210a5d1d4c75a0b880ae96680f76355dc50`, containing CP340.
- Windows CI #1192 failed in `eor_native_havok_job_queue_test.cpp` because the test callback narrowed the raw PPC argument to `uint8_t`. Commit `69a8ada...` changes that callback argument to `uint32_t`; on #1193 the source-validation step passed.
- CI #1193 then stopped in the direct builder before a usable compiler diagnostic or package was produced. This is a deliberate policy gate, not a newly observed C++ compiler failure: `ci/build_hulk_nativepc_direct.ps1` throws unless `-AllowTransitionalXexGuest` is supplied, while the release workflow and regression test intentionally do not supply it. Do not add this switch merely to turn CI green: it would re-enable packaging the PPC/XEX guest that the zero-Xbox requirement forbids. No ZIP, release asset or game executable was produced by #1193.

## Corrected HPK integration status

The Dec-23 statement that HPK files were only conversion artifacts is now stale at the renderer-source level:

- `native_port/src/eor_xdk_hook_bridge.cpp` installs a NativePC package root and constructs production `AutomaticEorResources` from `models.hpk` and `textures.hpk`. Static world geometry is loaded through `NativePcPackageModelSource` / `NativeWorldStream`; texture residency is backed by `NativePcTexturePackage`. A missing/corrupt model package is not permitted to fall back to `MODELS.ARC` for that HPK-backed source stream.
- This does **not** complete the native port or remove the original asset dependency. Startup still resolves the pinned USA `INDEX.IND`; `assets_locator.cpp` still requires original `MODELS.ARC` and `TEXTURES.ARC`; the native FMOD source adapter still reads `FMODPROJ.ARC` and the indexed wave archive. The HPK path therefore coexists with the original archive-backed guest/source path.
- A second packaging inconsistency remains: `package_runtime.py` requires and audits `models.hpk` and `textures.hpk`, but the current `ci/build_hulk_nativepc_direct.ps1` does not invoke the native model/texture exporters or stage those package files into its build directory before packaging. The builder is currently fail-closed before reaching this stage; do not assume a ZIP can be produced merely by enabling the transitional switch.

## Why this is not yet the requested full-native Windows game

- `native_port/recompiler/CMakeLists.txt` still calls `add_xex_image(incredible_hulk default.xex ...)`, builds XEXRecomp/PPC translation, embeds the normalized USA guest image as a PE resource and links `HULK_XEX_RUNTIME` / XDK compatibility layers. A single EXE with no loose `.xex` file is not an Xbox-independent Win64 port.
- The EoR/Vulkan host and HPK decoders are real host-native components, but the game still enters through the translated guest and source-call bridge. A complete source-authenticated live Draw/material/texture/target timeline and first independent EoR Vulkan Present remain unproven. CI compilation and unit tests are not game execution.
- CP340 is a source-boundary map for 14 Havok worker handlers and their common completion protocol. It is not an integrated Win64 Havok world/solver or proof of variable-frame-rate gameplay physics. The PC2008 Retail Bridge `458/818` graph metric and its `818` resources are a separate workstream and must not be used as NativePC completion metrics.

## Required next implementation gates

1. Replace the PPC/XEX guest execution and XDK/XAM/kernel service graph with source-verified Win64 game logic. Do not weaken the zero-Xbox executable audit or enable the transitional guest builder.
2. Establish one coherent original-resource path: preserve the user's original USA ARC/IND data as source where required by the agreed format policy, but remove the current mixed requirement where HPK renderer resources and Xbox-specific archive services are both needed at runtime. Implement and test the native archive/index/audio/UI loaders before removing their source dependencies.
3. Make the build pipeline produce or retrieve authenticated model/texture packages deterministically, stage them explicitly, and prove the package inventory and PE audit on the actual final executable.
4. Integrate the complete Havok scheduler, worker semantics, world and solver from source evidence; then validate real gameplay physics, not just isolated allocation/queue tests.
5. Prove first real game Draw and EoR Vulkan Present, then test gameplay, menu/keyboard/mouse prompts, audio, saves/reload, display/focus/Alt+Tab and sustained stability on Windows.

No XEX extraction, asset extraction, or prior conversion was repeated for this audit.
---

# Superseding Windows build/package — 2026-12-23, Build #982

- Workflow: [51438610654 — Build #982](https://github.com/AD010/Hulk-NativePC-Source/actions/runs/51438610654).
- Exact source revision: `c0d261eb0fd8d88ef45050a68ee53cf02a779f25`.
- Result: completed successfully. MSVC/clang-cl x64 configure/build, direct XEXRecomp guest + EoR Vulkan host link, NativePC runtime package audit, package provenance verification and private-release round-trip verification all passed.
- Startup correction included: `XGetAVPack` now returns digital HDMI AVPACK value `8`, one of the exact values accepted by the USA title's early startup gate. The previous XAM SDK default `1` failed that gate and reached `XamLoaderTerminateTitle`. Source-level USA PPC control-flow evidence and the fail-closed patch regression are documented in private checkpoint CP322. This is a correction of the identified early-exit path, not proof of a successful game launch.
- PE deployment audit: no app-local unresolved non-system DLLs and no VC++ Redistributable dependency were reported. This is a DLL import/deployment check, not a gameplay/rendering test.
- Private ZIP: `Hulk-NativePC-Vulkan-PresentFix-c0d261eb0fd8.zip`, 90,004,321 bytes, asset ID `930535153`, SHA-256 `62c7ed6188ed52c6ed2a43ceb8591c01c8b8d10caf4ee0a8977f71921b4c6ccf`.
- The build downloaded the just-uploaded private release asset and compared it byte-for-byte to the locally verified ZIP. No public game release or Actions artifact was created.
- The workflow did **not** execute `incredible_hulk.exe`; there is no new evidence of guest Draw admission, first successful Vulkan Present, gameplay, Havok physics, native menu/input, audio, or save/reload.

## Architecture status — still not final

- The executable still embeds the authenticated USA PPC image as PE resource `HULK_PC_GUEST_IMAGE`; `hulk_builtin_guest_image.cpp` loads it from the EXE.
- The build still fetches the pinned `TGP482/Xbox360XEXRecomp` runtime, generates/dispatches PPC guest code, and retains Xbox kernel/XAM/XDK compatibility interfaces. There are no loose `default.xex` files in the runtime ZIP, but that does **not** make the executable Xbox-independent.
- The host has a standalone Win32/Vulkan window and native Windows packaging; it is still an XEXRecomp guest hosted by a Windows EoR Vulkan layer, not a complete native Win64 reconstruction of the original game logic.
- Do not remove or bypass the guest runtime until the USA game services and game logic used by the title have source-verified Win64 replacements and equivalent integration tests. In particular, the last owner-supplied startup log still reported 38 unresolved imports and ended before the first authentic draw/present; Build #982 did not collect a replacement runtime log.
- Final acceptance remains blocked on a real run of this exact package followed by the full game-path acceptance suite: authentic first frame/Present, scene correctness, gameplay input and PC prompts/menu, camera, correct Havok world/solver at variable frame rate, live audio, save/reload, focus/Alt+Tab, target resolution/HDR, sustained stability, and a binary/package audit proving no embedded Xbox image or runtime dependency.

# Build and packaging status

**Updated:** 2026-12-21, after review of the user-supplied startup log.

## Latest Windows build/package

- Workflow run: [50777161373 — Build #970](https://github.com/AD010/Hulk-NativePC-Source/actions/runs/50777161373).
- Result: completed successfully for the configured Windows compile/package job.
- Build source revision: `1113e2a49c8df9c94c24f71e43f4721c836601b6`. The eight commits between that revision and the previously inspected `098dafe...` main snapshot were documentation-only; no direct C++/CMake/workflow source changes were present in that comparison.
- The workflow authenticated the private USA XEX and EoR/PC UI banks, built the direct XEXRecomp guest with the EoR Vulkan host, checked the package/provenance and delivered the ZIP to the private release.
- **CI did not spawn `incredible_hulk.exe`.** The successful run proves compile/package only, not that the application starts or reaches a game frame.
- No downloadable Actions artifact URL is claimed. The artifact endpoint did not return a downloadable artifact; private release delivery is separate.

## Latest user-supplied executable startup log

The owner supplied `hulk.log`, whose header timestamp is `2026-12-21 12:32:06`. It has no executable SHA-256 or source revision, so it cannot be cryptographically tied to a particular Actions artifact. The log demonstrates that a manually run NativePC executable:

- initialized SDL 3.4.16, native keyboard/Raw Input, and the standalone EoR Vulkan Win32 host;
- resolved the matching USA `INDEX.IND` and opened the main USA ARC resource set;
- loaded the embedded USA guest image, booted title `0x534507F1` at `0x824C6158`, dispatched 244,696 functions and started the title plus two additional guest threads;
- reported 274 bound and **38 unresolved** `xam.xex`/`xboxkrnl.exe` function imports.

The log ends after the additional guest thread starts. It contains no original EoR Draw, first successful Vulkan Present, exception/exit code, crash reason, gameplay, or shutdown record. It shows a successful early startup path, not a completed game launch or proven crash cause.

The direct CMake target's import audit is currently report-only: it invokes `audit_usa_import_surface.py --json` without `--require-zero`. In the pinned XEXRecomp resolver, an unresolved import is bound to `MissingStub`; if guest code calls it, the resolver logs the caller LR and traps/aborts. Build #970 therefore did not prove that all guest imports were implemented, and its successful package must not be treated as such.

Detailed line-by-line interpretation and the 38 ordinal inventory are in [native_port/analysis/BUILD_LOG_2026-12-21.md](native_port/analysis/BUILD_LOG_2026-12-21.md).

## Import research already available

Private `AD010/hulk-cloud` checkpoints must be reused rather than re-extracting the XEX:

- CP271 (`research/2026-12-18/usa_xex_import_inventory_271/`) inventories 312 function thunks and 1,502 direct relative PPC `BL` callsites. It does not count indirect `bctrl`, function pointers, tail branches or data-driven dispatch.
- CP272 (`research/2026-12-18/host_import_coverage_gaps_272/STATIC_REVIEW.md`) identifies missing pinned-runtime HLE export registrations and documents the MissingStub `ppc_trap` behavior if one is reached.
- The intersection with the current log includes eight directly referenced missing XAM functions, with 11 direct callsites. These are not proof that one was invoked during this particular run.
- CP273 and CP282 contain separate caller/register ABI witnesses for related kernel/XAudio services; their exact module/ordinal boundaries must be preserved.

Ordinal names in the report are secondary Xenia crosswalk labels, not original Microsoft symbols. The USA module/ordinal and caller bytes are authoritative.

## Required gates

1. Resolve and verify the 38 missing import boundaries from the existing CP271/CP272 data, including indirect/function-pointer references; implement only complete USA-verified semantics. No empty stubs.
2. Capture the exact executable SHA-256 and complete process termination/exception record for the same run.
3. Prove first authentic guest Draw admission and a successful EoR Vulkan Present.
4. Validate the resulting scene and then menu/input/camera, display/focus, Havok, audio, saves and runtime dependency/package acceptance in gameplay.

A source test, PE/ZIP audit, compile, early process start or thread creation is not a first-frame/gameplay pass.

## Build discipline

- Keep the one existing Windows workflow; do not add parallel workflows or automatic expensive builds.
- Do not dispatch another Release/package job merely to reproduce the startup gap.
- Source/build/workflow edits require the documented source preflight on a supported local/runner environment (Python 3.12, Git, PowerShell 7 and clang++) and must preserve the one-branch `main` policy.


## Superseding Windows build — 2026-12-22, Build #974

- Workflow: [51113975501 — Build #974](https://github.com/AD010/Hulk-NativePC-Source/actions/runs/51113975501).
- Result: success. The Windows job completed the source/PowerShell validation, authenticated the private USA inputs, built the direct XEXRecomp guest plus EoR Vulkan host, verified the runtime ZIP and provenance, and uploaded the ZIP to the owner-private release.
- Exact built source revision: `7c106034282bc119165214c577b9e5742f248632` (`fix(nativepc): isolate FMOD hook from renderer override inventory`). That revision contains `native_port/recompiler/src/game/fmod_hooks.cpp` with the PPC call-through wrapper for USA EventSystem update `0x82841DB0`, and the source ownership test checks the capture/original-call/finish ordering.
- Current `main` at this update is `9cd278950a1862fe99359fbacd60a04220ed8fb9`. The GitHub compare from Build #974 to this HEAD reports only documentation changes; no C++/CMake/workflow source files differ. Thus the production source currently on `main` is the same source that built in #974.
- The job's success is Windows compile/package and source-gate evidence. It **did not launch** `incredible_hulk.exe` or record a first guest Draw/Present, gameplay, physics, save/reload or audio playback. The package was delivered to the private release; the Actions artifact endpoint returned no downloadable artifacts.

Build #974 supersedes #970 as the latest verified Windows build/package. It does not alter the known limitation that the executable still uses the embedded XEXRecomp PPC guest and XDK/XAM/kernel compatibility; it is not the final fully native, Xbox-independent game.

## Zero-Xbox architecture audit — 2026-12-23

The deeper packaging/source audit is recorded in [ZERO_XBOX_RUNTIME_EXIT_CRITERIA_2026-12-23.md](native_port/analysis/ZERO_XBOX_RUNTIME_EXIT_CRITERIA_2026-12-23.md). It confirms two additional important distinctions:

- The runtime ZIP omits the original Xbox DATA/ARC/IND files, but the production host still requires a separately installed USA `INDEX.IND` plus matching `MODELS.ARC`/`TEXTURES.ARC` and registers that archive root for the EoR path. Therefore the current build is still dependent on Xbox-format game data at runtime.
- The verified native `models.hpk`/`textures.hpk` outputs are not added by `package_runtime.py`, and the production startup source inspected here does not instantiate `NativePcGameDataCatalog`. Those packages remain conversion artifacts rather than a verified replacement for the original archive-backed live path.

The audit lists subsystem-level exit conditions and explicitly refuses an overall completion percentage. It does not claim an implementation change or gameplay acceptance.


## Zero-Xbox release policy added — 2026-12-23

The existing XEXRecomp executable is now classified explicitly as a **transitional research harness, not a game release**. Its README no longer describes it as NativePC product software.

New fail-closed gate:
- `native_port/recompiler/tools/zero_xbox_gate.py` rejects AMD64 PE files containing known guest/PPC/XEXRecomp/Xbox/XDK/Xenos/EDRAM/PM4 markers.
- Runtime packages must include validated `models.hpk` (`HULKMPK1` v1) and `textures.hpk` (`HULKTPK1` v1); both directory/payload extents are checked.
- Runtime ZIPs reject `.xex/.xbe/.iso/.xiso/.arc/.ind` and original `DATA/`, `assets/`, `xbox/`, and `xbox360/` trees.
- The same gate is run by the package builder, archive verifier, Windows CMake setup tests and the existing Windows workflow's Python regression stage.

This intentionally means the previous #982 archive is **not acceptable as the requested game**. The current transitional executable still contains the guest image and the production source still uses Xbox runtime/resource interfaces, so the new gate should reject it. The converted HPK packages have been validated in offline checkpoints, but are not yet staged into the production runtime path. No later clean NativePC release is claimed.

Relevant run before the latest gate commits: [#995](https://github.com/AD010/Hulk-NativePC-Source/actions/runs/51443677206), source revision `0c453fed5722306b80bda4f8bf33213edac5135f`. It was created while the final test and packaging edits were still being committed; re-check the newest run for the final gate revision rather than attributing its result to the current HEAD.
