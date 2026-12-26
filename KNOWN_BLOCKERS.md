# Superseding NativePC status — 2026-12-26

The active NativePC build workflow has been cut over. It no longer stages `default.xex`, invokes XEXRecomp, embeds/runs a PPC guest, or creates an executable/package. The former `ci/build_hulk_nativepc_direct.ps1` is permanently fail-closed (`param()` plus unconditional `throw` before build functions); its guest bypass switch was removed. PR #11 was merged as `a11b43457a9a3ba344ff64192d33e6cdaad71eeb`; PR CI run [#1227](https://github.com/AD010/Hulk-NativePC-Source/actions/runs/51935642613) passed, as did post-merge main run [#1228](https://github.com/AD010/Hulk-NativePC-Source/actions/runs/51936100329). Current FMA/host revalidation run [#1236](https://github.com/AD010/Hulk-NativePC-Source/actions/runs/51937083867) is in progress at this snapshot.

This change closes the old workflow's **XEX input/build route**, not the actual game port. The `native_port/recompiler/` tree and guest/PPC analyses remain in the repository as historical reverse-engineering material only. They are not part of the active host-validation CMake graph. Do not mistake retained research files for a supported product runtime.

## Active hard blockers

- **No standalone game executable:** the zero-Xbox CMake branch creates static Win32/Vulkan and PC-package GPU libraries plus regression executables only. It intentionally has no `incredible_hulk.exe` target or WinMain/game-loop integration.
- **No independent game CPU runtime:** original gameplay/engine logic has not yet been recovered and integrated as a complete Win64 implementation. The existing native CPU services are bounded subsystems, not the title's full engine.
- **No PC-native scene/frame pipeline:** the separate original EoR renderer graph still contains guest/XDK Draw/Present source capture and Xenos-era renderer logic. It is deliberately excluded from the current PC-GPU-only graph, but the replacement PC scene producer and full frame path are not complete.
- **Assets are not fully integrated:** offline model/texture exporters and synthetic HPK/DDS regressions compile and pass. The current validation run does not authenticate/export every retail asset, instantiate the package loader in a game loop, or prove full model/material/animation/world/UI coverage.
- **Havok remains partial:** native heap/provider/thread-memory/job-queue/motion-accumulator components and tests exist. The full USA 14-task worker loop, job producers/consumers, hkpWorld/islands/entities, collision/broadphase/constraints, solver, real worker TLS and destruction lifecycle are not integrated as gameplay physics.
- **Gameplay integration remains open:** native input/camera/menu/settings, animation, audio, save/reload and display/focus are not verified in a playable native game.
- **No gameplay acceptance:** no current zero-Xbox game PE has been built, dependency-audited, launched or tested to a first authentic frame or sustained gameplay.

## Source-derived Havok continuation — CP348–CP355

Private research head: `AD010/hulk-cloud/main` `2d11b8eeac884569d56a4cb99973e9a5f373621a`.

- CP348: tag-5 handler decrements the work counter; it does not consume record offsets +0x24/+0x28. Never revive the withdrawn CP346/347 field-copy candidate.
- CP349: two tag-11 producers populate +0x24/+0x26 but leave +0x28 untouched; provenance of +0x28 remains unresolved.
- CP350: JobPop uses mutable input/remainder (PPC r5) and current executable chunk (PPC r6); return 1 requeues the mutated input record.
- CP352: USA worker selector maps 14 direct task bodies plus one shared fallback. These are dispatch targets, not translated worker implementations.
- CP353: nested 128-byte motion-record transform helper and 10-way motion-type table are mapped, but its task-body arithmetic remained incomplete at that checkpoint.
- CP354: six direct callers of `0x8252CD00` are byte-verified. Four pass `r6=0xD0`; two pre-adjust the source pointer by `0xD0` and pass `r6=0`. The selector-1 job route is only one call form. Current `ExecuteBuildAccumulatorJob` must not be misused as a universal adapter for every caller.
- CP355: byte-verified VMX arithmetic shows a rounded `vmulfp128` followed by fused `vmaddfp` for swept-center interpolation, and one rounded multiply followed by two fused `vmaddfp` operations for angular-velocity basis transform. Public C++ uses explicit `std::fma` and exact cancellation tests. This proves those two helper sequences, not the complete Havok runtime.



Private `AD010/hulk-cloud` research on 2026-12-26 advances the previous CP334–CP340 notes:

- CP348 corrects tag-5 semantics: decrement work counter by exactly one; offsets +0x24/+0x28 are not consumed by the tag-5 handler. Do not revive the withdrawn CP346/347 field-copy candidate.
- CP349 leaves tag-11 record+0x28 provenance unresolved; both known tag-11 producers leave it untouched. Do not guess its value.
- CP350 confirms JobPop uses mutable `job_in` as r5 and current executable chunk `job_out` as r6; return 1 requeues the mutated input/remainder. The public queue's `PushFront(candidate)` correction is consistent with this.
- CP352 identifies the 14 direct worker task targets plus a shared fallback; it does not reconstruct all 14 task bodies.
- CP353 maps the nested 128-byte record transform helper and its USA motion-type dispatch; VMX arithmetic and native task-body integration remain unfinished.

All guest addresses in these notes are evidence from the pinned USA mapped image, not Win64 function pointers. Do not pass them into host callbacks or cast 32-bit guest pointers to native pointers.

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
