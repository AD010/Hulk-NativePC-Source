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
