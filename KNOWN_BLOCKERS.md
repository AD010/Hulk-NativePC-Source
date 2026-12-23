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
