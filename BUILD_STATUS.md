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
