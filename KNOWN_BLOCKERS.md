# Current blocker snapshot — 2026-12-28 (main branch consolidation + original IND/ARC integration)

- Public `main` tip after the 2026-12-28 workflow/source-gate correction: `1682faacbf9bd1922fb818f07921a06708b5dd8a`. The original USA IND/ARC integration checkpoint remains `4569cf80038a709a27babd440ef9e9626e95e09c`; later commits align its validation workflow, source contracts and documentation.
- Commit `023e409f4279628404cb3445826dcab9141718ed` places the previous `main` and all 33 historical non-main branch tips in one ancestry graph. All branch histories remain recoverable from `main`; no branch-specific commit history was dropped.
- The original USA `INDEX.IND`/ARC runtime path from `nativepc-preserve-original-ind-arc` is now wired into the production EoR/Vulkan source graph. The live bridge verifies a coherent pinned-USA archive family and loads original model/texture resources directly. HPK/DDS is optional cache/export tooling, not the active runtime's required asset format.
- This integration is not yet validated by a new Windows build or game launch. It also does not remove the remaining XDK-captured Draw provenance from the active bridge, so it is not proof of a completed zero-Xbox game.

- The repository has one Windows workflow YAML, `.github/workflows/hulk-free-windows.yml`, with two manual targets: `native_host` (zero-guest Win64/Vulkan host/resource/CPU validation only; no game EXE or ZIP) and `pc2008_asi` (the separate original x86/D3D9 bridge). There is no push/PR build trigger or active XEXRecomp job.
- The former `ci/build_hulk_nativepc_direct.ps1` file was a fail-closed stub and has been removed. The older `native_port/BUILD_WINDOWS.ps1` remains guarded as a transitional PPC/ReXGlue research tool; it is not a standalone NativePC release builder.


## Still open — release blockers

1. No standalone NativePC `incredible_hulk.exe`, native `WinMain`, application lifecycle, message loop or shutdown target.
2. No complete x64 gameplay/engine CPU implementation. The native Havok task dispatcher still accepts only the implemented worker task cases; the complete worker/world/solver path is not integrated.
3. No independent PC-native world/scene-to-Draw producer. Current host is a Win32/Vulkan library, resource runtime is a composition root, and the current AOT Draw bridge still validates XDK-captured Draw provenance.
4. The newly exported HPK/AOT data packages have passed offline integrity tests, but have not been loaded by a final standalone game executable and have not produced a real gameplay scene.
5. No integrated hkpWorld/entity/island/solver/broadphase/collision/destruction lifecycle.
6. No fully integrated game UI/HUD, keyboard/mouse and camera controls, animation, audio, PC-native save/load.
7. No final standalone PE and dependency/content audit proving there is no embedded PPC/XEX guest image, XDK/XAM/XboxKrnl, Xenos/PM4/EDRAM or Xbox GPU/CPU runtime.
8. No authentic gameplay frame, end-to-end controls/physics/audio/save-reload test, or sustained Windows stability acceptance.

Do not label host CI, converted packages, or isolated CPU tests as a completed or playable native port.

---

# Current blocker snapshot — 2026-12-26 (CP356 tag13)

This section supersedes stale blocker wording below. Public `main`: `f789a60da4da81c99ae1d17d4853fe755c6f3445`. Windows run #1288 / [51958131670](https://github.com/AD010/Hulk-NativePC-Source/actions/runs/51958131670) passed on that exact HEAD: no-XEX policy, Windows host/package build, and 10/10 CTest.

## Closed or advanced

- Active NativePC CI remains separated from XEX/PPC guest execution; the retired XEX builder stays fail-closed.
- Host Win32/Vulkan and converted-package NativePC GPU libraries compile on Windows.
- AOT shader package partial-coverage gate has a live fixture; package tests pass. The private 5,194-module bank and metadata sidecars were independently validated.
- The USA source index and MODELS/TEXTURES/TEXSTREA archives are hash-pinned and all 16,679 indexed byte ranges are in bounds.
- CP356 FinishJobFunc subset now supports tags 1/2/3/5/7/12/13, with tag13 publishing tag14 through the native queue. Windows CTest 10/10 passed.

## Still open in FinishJobFunc

- Tag4: inline tag5 publication plus callback-r6-dependent choice of tag6/tag7; no guessed r6 default.
- Tag6: callback byte and associated state-owner semantics.
- Tags8/9: pointer/counter-gated continuation records.
- Tag10: linked-list cleanup/state mutation.
- Tag11: batch counter uses ceil(record+0x24 / 128), optional tag12 construction and a +0x28 discriminator/pointer whose source provenance is not fully proven.
- The 32-bit USA address map is only a checked bridge over explicitly registered host-owned byte spans; actual world/scheduler state object creation and lifetime are not integrated.
- 14 USA worker task bodies and their transitive helper graph are still not translated into a complete Win64 worker pipeline.

## Remaining product blockers

1. No standalone `incredible_hulk.exe`, native WinMain, lifecycle, message loop or shutdown path.
2. No complete x64 game CPU/engine implementation.
3. The Win32/Vulkan host remains a library; no independent PC-native scene/frame producer is connected to live game state.
4. Source archives are authenticated, but full USA asset export has not been executed and normalized runtime packages are not connected to the world renderer.
5. No integrated hkpWorld/entity/island/solver/broadphase/collision/destruction lifecycle.
6. No fully integrated original game UI/HUD, keyboard/mouse/camera, animation, audio, PC save/load.
7. No final standalone PE and dependency/module closure audit proving zero PPC/XEX/ReX/XDK/XAM/XboxKrnl/Xenos/PM4/EDRAM.
8. No first authentic gameplay frame or end-to-end gameplay/save/reload acceptance.

Do not label the current host/test build a release or an official-remaster-level product.

---

# Superseding NativePC status — 2026-12-26 (CP356 merged)

PR #12 is merged into public `main` as `e3cbab12d6e452564332d7dc8f8bdd99edcdc226`. Its Windows PR run #1261 / [51939869443](https://github.com/AD010/Hulk-NativePC-Source/actions/runs/51939869443) passed the Win64/Vulkan host build, converted-package GPU library, package integrity test and eight Havok CTests.

## NativePC no-XEX gate

- Active workflow contains no USA XEX download, staging, XEXRecomp invocation or guest execution.
- The former fail-closed `ci/build_hulk_nativepc_direct.ps1` stub has been removed. No standalone game-EXE builder currently exists; keep the remaining transitional `native_port/BUILD_WINDOWS.ps1` out of product CI.
- Original PC2008 ASI remains separate.
- No game EXE/runtime ZIP exists as a deliverable from this host-validation workflow.

## Native Havok progress

- CP355 VMX arithmetic translation and exact-bit tests are in public source. Windows run #1236 / [51937083867](https://github.com/AD010/Hulk-NativePC-Source/actions/runs/51937083867) passed all eight Havok CTests.
- CP356 FinishJobFunc code now handles tags 3, 5, 7 and 12 through explicit registered USA-address-to-host-span mapping. Tag3 produces tag4; tag7 produces tag8 at its source-verified terminal transition; tag5 decrements its mapped BE32 counter; tag12 is no-output.
- Unsupported tags are rejected with active-job count unchanged. This is deliberately safer than dispatching unknown states into incomplete code.

## Remaining Havok blockers

- Tag1/2 in-place tag4 rewrite and callback mutation ABI.
- Tag4's inline tag5 push and its primary tag6/tag7 selection.
- Tag6's r6 byte/state update.
- Tag8/9 continuation gates, tag10 cleanup, tag11 chunk counter and tag13 pointer/counter flow.
- Tag11 +0x28 source producer remains unresolved; do not guess.
- Host mappings do not yet represent all real state owner objects or their lifetime/ownership.
- All 14 CPU worker bodies and transitive helpers are not implemented as Win64.
- No integrated hkpWorld, solver, broadphase, collision, constraints, destruction, fixed-step worker/barrier or playable physics loop.

## Remaining product blockers

1. Standalone Win64 entry point, window/event loop, game lifecycle and shutdown.
2. Full recovered and implemented native gameplay/engine CPU logic.
3. PC-native scene/frame submission path independent of XDK Draw/Present capture; current Vulkan target is a host library, not a complete scene renderer.
4. Authenticate/export the full retail asset set, connect runtime package loader, resolve materials/animation/world/UI and prove actual texture residency in gameplay.
5. Integrate complete Havok state, workers and physics side effects.
6. Native keyboard/mouse controls, camera, menu/HUD/settings, animation, audio and PC save/load.
7. Audit actual standalone PE/module closure for no PPC/XEX/ReX/XDK/XAM/XboxKrnl/Xenos/PM4/EDRAM/archive runtime.
8. Launch authentic assets and verify first game scene, play, physics, audio, save/reload and sustained stability.

Do not report this project as an official-remaster-level finished PC game until those gates pass.

---

# Known blockers and unverified acceptance gates

**Snapshot:** 2026-12-21. This list is conservative. Re-check source, private checkpoints and current run evidence before modifying anything; do not assume every older blocker is still present unchanged.

## NativePC XEX recomp / EoR Vulkan

### USA guest import resolution — 2026-12-21 startup log

The supplied log reports 274 bound and 38 missing function imports (34 `xam.xex`, 4 `xboxkrnl.exe`). The exact ordinal list, secondary name crosswalk, boot timeline and unknowns are recorded in [BUILD_LOG_2026-12-21.md](native_port/analysis/BUILD_LOG_2026-12-21.md).

Private CP271/CP272 evidence already exists in `AD010/hulk-cloud`: CP271 measured 312 function thunks and 1,502 direct relative PPC `BL` callsites; CP272 identified missing SDK HLE registrations and the MissingStub trap behavior if a missing import is reached. Eight of the currently logged missing XAM imports have direct `BL` evidence (11 callsites total): `0x135`, `0x1D7`, `0x217`, `0x218`, `0x2C3`, `0x2CA`, `0x2F5`, `0x30A`. The four missing kernel ordinals are not listed in that direct-`BL` inventory, but CP271 excludes indirect calls, function pointers, tail branches and data-driven dispatch; they cannot be called unused.

The supplied log itself does **not** contain a `ppc_trap`, exception, process exit code or explicit crash reason. It ends after guest threads start and USA archives open. Therefore unresolved imports are a confirmed compatibility gap, but not a proven explanation for the next failure. The direct CMake import audit is report-only because it omits `--require-zero`; after the USA APIs are implemented correctly, this must become a fail-closed release gate. The pinned XEXRecomp resolver assigns a MissingStub that traps/aborts if called. Reuse the private CP271/CP272/CP273/CP282 checkpoints; do not re-extract the XEX or add no-op exports.
 

- A successful Windows build and source-free ZIP do not yet establish a complete authentic EoR in-game frame or a playable retail runtime.
- The complete Draw/material/shader/texture/depth/blend/resolve/Present path must be demonstrated with authentic game resources and a captured scene.
- Transitional guest/runtime dependencies and XDK service boundaries require source-level inventory and replacement/verification. Do not assume build success proves they are gone.
- Native Havok world/solver/root-thread TLS integration remains unverified in the December 21 provider research notes.
- PC-native menu, keyboard/mouse, display/Alt+Tab, audio, saves and final dependency/package acceptance must be tested as actual integrated game behavior, not inferred from source or tests.
- The earlier Vulkan `VK_ERROR_INCOMPATIBLE_DRIVER`, shader rejection, black-screen/partial-title and render-target issues are historical reports. Verify whether each reproduces on the exact current build before treating it as an active defect.


### Direct-path source audit additions (2026-12-21)

The exact call sites and evidence boundaries are in [DIRECT_RUNTIME_AUDIT_2026-12-21.md](native_port/analysis/DIRECT_RUNTIME_AUDIT_2026-12-21.md). Specifically:

- The planner's successful-Present target-content history has no runtime capture/reuse call sites in the direct EoR owner paths.
- Direct CMake links the FMOD/XMA compatibility adapter, but the FMOD update service is initialized only from a legacy setup path; direct-host activation/update hooks are not established.
- The root Havok provider is tested, but native world/solver/root-thread TLS are not installed as gameplay physics.
- PC Settings helpers/regressions are not connected to a live direct guest frame/input callback.
- Keyboard/Raw Input and PC prompt switching are connected. Mouse-to-camera is still Xbox right-stick emulation with hard-coded sensitivity, not a certified USA camera ABI.
- USA SDK save redirection is present, but a real current-build save/reload cycle has not been observed.

Do not treat these source findings as a proven cause of the most recent unlaunched EXE. The user-supplied log now confirms early manual startup and guest thread creation, but it still has no first-frame record, executable hash or process exit/exception. The later termination point remains untriaged.

## Original PC2008 bridge

- This is a separate Win32/x86/D3D9 product path. Offline resource cataloging, archive matching and candidate conversions do not equal a live asset replacement.
- Verify Xbox-derived model, texture, material, shader, Havok and effect integration in the actual PC executable without mixing incompatible formats or ABIs.
- Keep PC keyboard/mouse prompts and PC runtime behavior. Do not inject PPC/XDK layouts or raw Xenos shaders into the x86 process.
- The PC bridge resume and private archive inventory are authoritative for current per-resource progress; older counters are not current completion percentages.

## Decompilation and matching

- No defensible overall decompilation completion percentage is established here.
- Function-level evidence must be tied to USA addresses, exact image identity, ABI/data-flow and regression/integration tests.
- Static analysis and synthetic probes are not substitutes for game-runtime integration.

## Release acceptance

No final acceptance claim until the exact package is audited for runtime dependencies and proprietary inputs, then launched and validated in authentic gameplay across rendering, input/menu, display, physics, audio, saves and stability.


## Superseding verification — 2026-12-23, Build #982

The exact early AV-pack termination path identified in private CP322 is now patched in the pinned XAM SDK integration: NativePC's `XGetAVPack` returns `8` (digital HDMI), which is accepted by the USA startup gate. The previous SDK default `1` was rejected and led the title to call `XamLoaderTerminateTitle`. Build #982 successfully compiled and packaged this patch. This is a statically verified correction; the build workflow did not launch the executable, so a new user-run log is still required before calling the black-window exit fixed in practice.

The following are still active final-acceptance blockers, not historical defects presumed fixed:

- **Xbox independence:** the EXE still embeds the USA PPC image as `HULK_PC_GUEST_IMAGE`; `hulk_builtin_guest_image.cpp` loads it from the PE resource. CMake still fetches pinned `TGP482/Xbox360XEXRecomp`; runtime execution uses recompiled PPC guest code and XDK/XAM/kernel compatibility. The ZIP has no loose XEX, but the executable is not independent of Xbox execution/runtime architecture.
- **First authentic frame:** no current-revision launch evidence proves an original guest Draw, completed EoR render path, or successful Vulkan Present. Build #982 is compile/package-only.
- **Guest API coverage:** the last supplied startup log reported 38 unresolved XAM/kernel import slots. It did not prove that a particular slot was called or that one caused the termination. Reuse CP271/CP272/CP273/CP282; don't add no-op exports. Build #982 did not produce a new runtime import trace.
- **Gameplay integration:** native Havok world/solver/TLS/job integration, live original scene rendering, PC settings/menu and camera controls, complete guest-free audio, and a full Documents save/reload cycle remain unverified or incomplete.
- **Assets:** converted archive coverage and package-generation tests do not prove every model, material, effect, animation, collision resource and texture is correctly decoded and consumed by the live native renderer.

The latest verified Windows package and exact acceptance boundaries are recorded in [BUILD_STATUS.md](BUILD_STATUS.md), with run [Build #982](https://github.com/AD010/Hulk-NativePC-Source/actions/runs/51438610654). Do not mark the project complete or remove the current guest runtime until equivalent native Win64 implementations replace the guest services/logic and all runtime acceptance gates pass.
