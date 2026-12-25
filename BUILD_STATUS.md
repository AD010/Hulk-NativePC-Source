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
