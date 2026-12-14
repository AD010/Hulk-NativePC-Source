# Hulk NativePC — Windows source tree

This directory contains the native Windows x64 build integration for the
Xbox 360 USA version of The Incredible Hulk (2008). It is a **source-only**
tree: proprietary Xbox game data is not stored in this public repository.
The port is derived from the TekRantGaming community project. Preserve the
MIT copyright notices in the repository root and this directory.

## Canonical build and delivery

- **Single GitHub Actions workflow:** `.github/workflows/hulk-free-windows.yml`
  (relative to the repository root). It runs on filtered pushes to `main`
  affecting NativePC build/renderer/packaging paths and also supports manual
  dispatch. Unrelated XEXRecomp and PC 2008 ASI changes do not trigger the
  NativePC job. Windows x64 Release only.
- **Build on Windows:** `BUILD_WINDOWS.cmd -GameRoot "X:\path\to\owned\game" -EorNative -Avx2`
  from this directory. Visual Studio C++/LLVM, CMake/CTest (3.25+), Ninja,
  Git and Python 3.11+ are required. The authenticated USA XEX is a temporary
  PPC code-generation input; it is removed from the staged game data before
  packaging. The final game tree is identified by the pinned USA global
  `INDEX.IND`, and rejects XEX/XBE/ISO/XISO payloads. EoR-only Vulkan does
  not link or ship `rexgpu-xenos.dll`; `rexruntime.dll` remains temporarily
  for translated guest CPU execution, not graphics. A successful build or
  ZIP audit does not prove correct live game pixels.
- **Private outputs:** CI consumes owner-only inputs from `AD010/hulk-cloud`.
  Tested-for-packaging, versioned ZIP assets are delivered back to its
  private release; this public repository contains no game executable.
  Previous versioned ZIP releases are retained.

## Current status and engineering references

Use [Actions](https://github.com/AD010/Hulk-NativePC-Source/actions) for the
actual current Windows build result. The EoR-only application path owns
presentation through the native Win32/Vulkan host and excludes the Xenos GPU
plugin from its link and release inventory. The guest CPU side still uses the
transitional ReX runtime; the complete ReX-free XEXRecomp migration is not yet
certified. Original game pixels, the full render-target/depth/stencil/resolve
path, menu, PC input, display/DPI, physics, audio and saves still require live
integration and gameplay verification. Do not infer those results from a
successful compile or package audit.

Start with these documents:

- [Engineering contract](../CLAUDE.md) — mandatory acceptance gates and owner instructions.
- [Native-port reference](docs/NATIVE_PORT_REFERENCE_2026-11-25.md) — verified technical decisions.
- [Shared integration checkpoint](docs/HULK_SHARED_INTEGRATION_CHECKPOINT.md) — dated subsystem evidence; always check actual HEAD.
- [Research and linear execution](docs/HULK_RESEARCH_CROSS_PLATFORM_2026-11-30.md) — verified donor findings and sequential acceptance gates.
- [Chronological evidence](docs/HULK_CHRONOLOGICAL_EVIDENCE_AND_REGRESSION_LEDGER.md) and [historical renderer/build notes](docs/HULK_HISTORICAL_RENDERER_AND_BUILD_NOTES.md) — historical diagnoses, not current build instructions.

The European Title Update is not directly compatible with the pinned USA
XEX; never replace a full original game archive with a TU differential.

## Original EoR shader compilation to Vulkan (source-only 2026-11-15)

Sonic Unleashed Recompiled uses XenosRecomp to produce HLSL and DXC to
compile native shaders, rather than replaying every Xenos PM4 draw at runtime.
Hulk now has two complementary source-only utilities:

1. `ci/hulk_shader_effect_bank.py` reads the owner's original **Xbox 360**
   ShaderEffects index/archive outside the public repository. Invoke with
   `--xbox-index`, `--xbox-effects`, `--private-dir` and `--extract-xenos`.
   Its private `manifest.json` records verified original shader containers,
   stage and SHA-256.
2. `ci/hulk_xenos_to_spirv.py` consumes that **private** manifest, verifies
   every source container digest, calls an **adapted** XenosRecomp for each
   source, then DXC (`vs_6_0`/`ps_6_0`) and `spirv-val`. It accepts
   `--manifest`, `--output`, `--xenosrecomp`, `--dxc`,
   `--spirv-val`, `--shader-common`. An atomic `HEORSPV1` binary is written
   only if **all** shaders pass; it can be read by the existing
   `eor_spirv_bank.cpp` with the exact original SHA identities.
   Run `python ci/test_hulk_xenos_to_spirv.py` for source-only tests.

**No original shader, decoded source, raw binary or SPIR-V output is
committed to GitHub.** The converter is not silently installed into the one
Windows Release workflow and will not produce a new game ZIP by itself.
XenosRecomp is not fully generic: for Hulk, vertex fetch, interpolator
semantics, texture LOD, binding layouts, render-target formats and the
material/draw ABI must be verified against the actual game's EoR engine.
Successful offline DXC/SPIR-V validation is **not** proof of correct gameplay
pixels, native PM4-free rendering, a complete converter or DLSS support.

Official ReXGlue **v0.11.0** was published on 2026-11-14. The current
Hulk build still depends on the separately pinned
`ElGuslml/rexglue-sdk` recomp branch for PPC guest runtime and
NativeXRenderer, SHA-pinned to `4348a344`, with three reviewed ReXGlue v0.11
PPC codegen correctness backports. Details in
`docs/HULK_REXGLUE_0_11_UPSTREAM_SYNC_2026_11_20.md`.
The official release is not an ABI-compatible drop-in
replacement. The eventual independent EoR Windows runtime must replace
those guest-runtime dependencies deliberately, subsystem by subsystem,
while preserving original FMOD/Havok/save ownership and data.


### Native Hulk registered gradients (verified Xbox ShaderEffects)

The 5,194-container original bank scan isolated exactly **two** pixel
shader programs, from **one EoR effect**, with actual
`SetTextureGradientsHorz` / `SetTextureGradientsVert` and subsequent
2D `useRegGradients` texture sampling.

`ci/patch_xenosrecomp_hulk_gradients.py` (apply AFTER the strict fetch
and computed LOD patches) preserves shader-local gradients and emits
`Texture2D.SampleGrad` instead of silently dropping gradient state.
Unexpected vertex, predicated, stale, explicit-LOD or non-2D cases fail.
The offline `HEORSPV1` compiler now requires BOTH the strict LOD and
registered-gradient Hulk adapter markers before accepting shader output.
This is original shader source adaptation, not verified Vulkan PSO binding;
the 24 dynamic-flow shaders, all EoR material descriptors, game-time
shader injections and GPU command routing still require source/runtime work.

## Historical continuation (2026-11-20)

Continuation was rebased on `274cc34` (original ShaderEffects / Xenia Edge
dump crosswalk), not the historical #108/D140 revision. The USA port remains
separate from `pc2008_mod`. Shader dump matches identify candidate source
programs; they do not establish the complete live material/Draw ownership.

- Fixed the live XDK geometry snapshot budget: repeated unchanged VB/IB
  bytes share an immutable snapshot within one Present instead of charging
  the 64 MiB budget again on every Draw. Every observation still reads the
  guest bytes; changed contents at the same object/address get a separate
  version. A failed read never returns an old version. The budget counts
  new versions, and exhausted budgets reject new data rather than recycling
  storage still referenced by previous Draws. Capture/reset/Record now share
  the collector mutex. This reduces retained copies, not the necessary
  per-Draw guest read bandwidth, and is not a measured GPU FPS improvement.
- Restored the missing XDK capture include in the AOT bridge header. Fixed
  conflicting local names and the missing pixel texture declaration/binder
  in the synthetic geometry test. Production shader-resource checks remain
  strict. The existing Windows AOT test now links its sampler and SPIR-V
  resource implementations; no workflow or configuration copy was added.
- Updated stale source-contract checks to follow the exception-safe RTV
  detach helper, actual worker snapshot name, and GPU-attempt flag forwarded
  to the real BeginScene boundary. They no longer demand a premature flag
  that would suppress the visible fallback on a clean source rejection.

Local validation: XDK capture C++ tests exercise 4096 references, in-place
buffer mutation, budget exhaustion, failed reads and old-frame lifetime.
The same test passes AddressSanitizer/UBSan with leak detection disabled
because LeakSanitizer cannot run under this host's ptrace environment.
Geometry and AOT tests also compile and pass with the source lists from the
existing workflow. All 35 EoR link checks, 9 dispatcher checks and 5 shader
dump crosswalk tests pass. These are host checks, not a Windows EXE or live
Vulkan frame validation. The AOT fixtures now supply the required original
command timeline for positive captured-Draw cases; missing timelines still
fail before BeginScene rather than being permitted just to pass a test.

Outstanding: the actual game must still produce complete per-Draw
model/surface/shader/sampler/state ownership for the independent renderer.
No color-flash, HUD, mip/LOD, physics, TU1 water or full release claim follows
from these source changes. No Actions release was launched in this step.

## Cleanup and quality gate (2026-11-17)

- Removed all eight failed-run `.hulk-release-one-shot-20261117*` trigger
  files from `main`; the only Actions workflow remains manual-only.
- The Windows builder now uses `Invoke-HulkNativeXCheckedPatch`
  for 42 atomic test-then-patch units, plus 6 special steps. One
  `reviewed_patch_plan` parser shared by CI/preflight expands them into
  the same 43 regression tests and 47 reviewed NativeX transformations.
  Interleaved shader/target ABI checks remain in place.
- The three Xenia Edge SDK fixes were consolidated from six independent
  Python files into `ci/patch_sdk_hulk_xenia_edge.py` with one
  `ci/test_patch_sdk_hulk_xenia_edge.py` (nine unchanged cases).
  The adapter is invoked in the same separate index, mip and shader stages.
  Source-level function bodies were compared against their originals;
  these refactors are **not** a verified Windows build or frame test.
- Separate `ci/patch_native_x_hulk_*.py` modules and
  `ci/test_patch_native_x_hulk_*.py` fixtures still exist on purpose: they
  enforce distinct upstream source anchors and isolate regressions. They are
  *not* 90 individual game builds. Do not merge unrelated GPU state hooks into
  one massive file or delete a module until all imports, the dispatcher,
  regression checks and pinned-source compatibility have been migrated.
- Historical build failures and linker diagnostics retained below this heading
  are regression evidence, not a statement about the current HEAD. Check the
  exact commit and conclusion in Actions before describing a build as passed.
  A successful Windows compile/package still does not establish correct game
  pixels; live gameplay and RenderDoc validation remain required.

### Optional native FMOD Ex host playback check

The optional `hulk_fmod_ex_probe` target uses a locally supplied matching legacy Windows x64 SDK and DLL pair. See `docs/FMOD_USA_START_AND_SPATIAL_ABI_2026-11-28.md` for invocation and limitations. It is not part of the normal game build or package, and does not change the current audio route.

### Native host archive layout

The native graphics, streamed model and audio loaders share a portable archive location resolver. A self-contained original-source archive set under `Data` (or `Assets`) is now considered before legacy `DATA/XENON` layouts. Localized index/project subdirectories can share their own parent archives; detached root indices retain legacy discovery. The existing pinned USA index and archive readers remain in force. The native FMOD loader requires both the project and wave archive before adopting a source. Runtime discovery uses the pinned USA `INDEX.IND`; the final `game/` payload excludes `default.xex`, other XEX/XBE files and Xbox disc images. The USA XEX is used only as a checked build-time PPC code-generation input and is removed before packaging. This does not yet remove the transitional guest CPU runtime (`rexruntime.dll`) or complete the XEXRecomp migration. The existing native save root remains under Documents/SEGA/The Incredible Hulk/NativePC/SavedGames, with retail HULK.sav separate. Portable layout tests passed on GCC and Clang; Windows integration is not compiled or exercised.
